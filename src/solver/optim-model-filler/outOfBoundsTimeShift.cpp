// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <algorithm>
#include <fmt/format.h>
#include <map>
#include <tuple>

#include <antares/exception/InvalidArgumentError.hpp>
#include <antares/expressions/nodes/ExpressionsNodes.h>
#include <antares/expressions/visitors/EvalVisitor.h>
#include <antares/expressions/visitors/PrintVisitor.h>
#include <antares/expressions/visitors/TimeSumUtils.h>
#include <antares/expressions/visitors/VariabilityVisitor.h>
#include <antares/solver/optim-model-filler/outOfBoundsTimeShift.h>
#include <antares/study/system-model/component.h>
#include <antares/study/system-model/connection.h>

namespace Antares::LinearProblem
{
namespace
{
// Results of one top-level check, by (node, component, time step). Nested time-sums would
// otherwise rescan their body for every index of their window (multiplicative cost).
using Memo = std::map<std::tuple<const Expressions::Nodes::Node*,
                                 const ModelerStudy::SystemModel::Component*,
                                 unsigned>,
                      bool>;

bool check(const Expressions::Nodes::Node* node,
           unsigned timeStep,
           const Api::FillContext& ctx,
           Expressions::Visitors::EvalVisitor& evalVisitor,
           Memo& memo);

bool containsTimeSum(const Expressions::Nodes::Node* node,
                     const ModelerStudy::SystemModel::Component& component)
{
    if (!node)
    {
        return false;
    }
    if (dynamic_cast<const Expressions::Nodes::TimeSumNode*>(node))
    {
        return true;
    }
    if (const auto* portFieldSumNode = dynamic_cast<const Expressions::Nodes::PortFieldSumNode*>(
          node))
    {
        if (!component.isPortConnected(portFieldSumNode->getPortName()))
        {
            return containsTimeSum(portFieldSumNode->noConnectionExpr(), component);
        }
        return std::ranges::any_of(
          component.componentConnectionsViaPort(portFieldSumNode->getPortName()),
          [&](const ModelerStudy::SystemModel::ConnectionEnd& connectionEnd)
          {
              const auto& peer = connectionEnd.component();
              const auto* peerExpression = peer.nodeAtPortField(connectionEnd.port().Id(),
                                                                portFieldSumNode->getFieldName());
              return containsTimeSum(peerExpression, peer);
          });
    }
    if (const auto* parent = dynamic_cast<const Expressions::Nodes::ParentNode*>(node))
    {
        return std::ranges::any_of(parent->getConstOperands(),
                                   [&](const auto* op) { return containsTimeSum(op, component); });
    }
    return false;
}

// Same criterion as ReadLinearExpressionVisitor, which returns a time-independent operand of
// expression[i] as is. A time-sum always yields one term per time step, even over a constant.
bool isTimeIndependent(const Expressions::Nodes::Node* node,
                       Expressions::Visitors::EvalVisitor& evalVisitor)
{
    if (containsTimeSum(node, evalVisitor.component()))
    {
        return false;
    }
    Expressions::Visitors::VariabilityVisitor variabilityVisitor(evalVisitor.optimEntityContainer(),
                                                                 evalVisitor.component());
    const auto variability = variabilityVisitor.dispatch(node);
    return variability != VariabilityType::VARYING_IN_TIME_ONLY
           && variability != VariabilityType::VARYING_IN_TIME_AND_SCENARIO;
}

bool checkUncached(const Expressions::Nodes::Node* node,
                   unsigned timeStep,
                   const Api::FillContext& ctx,
                   Expressions::Visitors::EvalVisitor& evalVisitor,
                   Memo& memo)
{
    if (const auto* timeShiftNode = dynamic_cast<const Expressions::Nodes::TimeShiftNode*>(node))
    {
        const auto timeShift = Expressions::Visitors::resolveTimeShift(timeShiftNode->right(),
                                                                       evalVisitor);
        const auto shiftedTimestep = static_cast<long long>(timeStep) + timeShift;
        if (shiftedTimestep < ctx.getLocalFirstTimeStep()
            || shiftedTimestep > ctx.getLocalLastTimeStep())
        {
            return true;
        }
        // Shifts compose: the shifted operand is evaluated at the shifted time step
        return check(timeShiftNode->left(),
                     static_cast<unsigned>(shiftedTimestep),
                     ctx,
                     evalVisitor,
                     memo)
               || check(timeShiftNode->right(), timeStep, ctx, evalVisitor, memo);
    }

    if (const auto* portFieldSumNode = dynamic_cast<const Expressions::Nodes::PortFieldSumNode*>(
          node))
    {
        // The fallback operand is only evaluated when the port is not connected
        if (!evalVisitor.component().isPortConnected(portFieldSumNode->getPortName()))
        {
            return check(portFieldSumNode->noConnectionExpr(), timeStep, ctx, evalVisitor, memo);
        }
        const auto& connectionEnds = evalVisitor.component().componentConnectionsViaPort(
          portFieldSumNode->getPortName());
        const bool peerOutOfBounds = std::ranges::any_of(
          connectionEnds,
          [&](const ModelerStudy::SystemModel::ConnectionEnd& connectionEnd)
          {
              const auto& peer = connectionEnd.component();
              auto peerVisitor = evalVisitor.forComponent(peer);
              const auto* peerExpression = peer.nodeAtPortField(connectionEnd.port().Id(),
                                                                portFieldSumNode->getFieldName());
              return check(peerExpression, timeStep, ctx, peerVisitor, memo);
          });
        // The generic operand loop below would also visit the (unused) fallback
        return peerOutOfBounds;
    }

    if (const auto* timeSumNode = dynamic_cast<const Expressions::Nodes::TimeSumNode*>(node))
    {
        // The window [from, to] is expressed in local indices, relative to the local time step
        // for "t + N" bounds. An empty window (from > to) adds no term.
        const auto localFirst = static_cast<long long>(ctx.getLocalFirstTimeStep());
        const auto localLast = static_cast<long long>(ctx.getLocalLastTimeStep());
        const auto localTimeStep = static_cast<unsigned>(static_cast<long long>(timeStep)
                                                         - localFirst);
        const auto blockSize = static_cast<int>(localLast - localFirst + 1);
        const long long from = Expressions::Visitors::resolveTimeSumBound(timeSumNode->from(),
                                                                          evalVisitor,
                                                                          localTimeStep,
                                                                          blockSize);
        const long long to = Expressions::Visitors::resolveTimeSumBound(timeSumNode->to(),
                                                                        evalVisitor,
                                                                        localTimeStep,
                                                                        blockSize);
        if (from > to)
        {
            return false;
        }
        if (from < 0 || to > localLast - localFirst)
        {
            return true;
        }
        // The window is inside the block (at most one step per time step of the block): the
        // summed expression is evaluated at each time step of the window.
        for (long long index = from; index <= to; ++index)
        {
            if (check(timeSumNode->expression(),
                      static_cast<unsigned>(localFirst + index),
                      ctx,
                      evalVisitor,
                      memo))
            {
                return true;
            }
        }
        return false;
    }

    if (const auto* timeIndexNode = dynamic_cast<const Expressions::Nodes::TimeIndexNode*>(node))
    {
        // A time-independent operand is returned as is: the index is neither checked nor used.
        if (isTimeIndependent(timeIndexNode->left(), evalVisitor))
        {
            return check(timeIndexNode->left(), timeStep, ctx, evalVisitor, memo)
                   || check(timeIndexNode->right(), timeStep, ctx, evalVisitor, memo);
        }
        // expression[i] is evaluated at the local index i, whatever the enclosing time step
        const auto index = static_cast<int>(
          evalVisitor.dispatch(timeIndexNode->right()).valueAsDouble());
        const auto selectedTimeStep = static_cast<long long>(ctx.getLocalFirstTimeStep()) + index;
        if (selectedTimeStep < static_cast<long long>(ctx.getLocalFirstTimeStep())
            || selectedTimeStep > static_cast<long long>(ctx.getLocalLastTimeStep()))
        {
            // An absolute index outside the block is an error, not a reason to drop the constraint
            Expressions::Visitors::PrintVisitor printVisitor;
            throw Error::InvalidArgumentError(
              fmt::format("TimeIndexNode: index {} is out of range in expression '{}'.",
                          index,
                          printVisitor.dispatch(timeIndexNode)));
        }
        return check(timeIndexNode->left(),
                     static_cast<unsigned>(selectedTimeStep),
                     ctx,
                     evalVisitor,
                     memo)
               || check(timeIndexNode->right(), timeStep, ctx, evalVisitor, memo);
    }

    if (const auto* parentNode = dynamic_cast<const Expressions::Nodes::ParentNode*>(node))
    {
        for (const auto* operand: parentNode->getConstOperands())
        {
            if (check(operand, timeStep, ctx, evalVisitor, memo))
            {
                return true;
            }
        }
    }

    return false;
}

bool check(const Expressions::Nodes::Node* node,
           unsigned timeStep,
           const Api::FillContext& ctx,
           Expressions::Visitors::EvalVisitor& evalVisitor,
           Memo& memo)
{
    if (!node)
    {
        return false;
    }
    const auto key = std::make_tuple(node, &evalVisitor.component(), timeStep);
    if (const auto it = memo.find(key); it != memo.end())
    {
        return it->second;
    }
    const bool result = checkUncached(node, timeStep, ctx, evalVisitor, memo);
    memo.emplace(key, result);
    return result;
}
} // namespace

bool hasOutOfBoundsTimeShift(const Expressions::Nodes::Node* node,
                             unsigned timeStep,
                             const Api::FillContext& ctx,
                             Expressions::Visitors::EvalVisitor& evalVisitor)
{
    Memo memo;
    return check(node, timeStep, ctx, evalVisitor, memo);
}
} // namespace Antares::LinearProblem
