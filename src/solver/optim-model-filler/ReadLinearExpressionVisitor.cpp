// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/optim-model-filler/ReadLinearExpressionVisitor.h"

#include <cmath>
#include <optional>

#include <antares/expressions/visitors/NodeVisitor.h>
#include <antares/expressions/visitors/TimeSumUtils.h>
#include <antares/expressions/visitors/VariabilityVisitor.h>
#include <antares/io/inputs/forbidden-nodes/ForbiddenNodes.h>
#include <antares/io/inputs/forbidden-nodes/ForbiddenNodesVisitor.h>
#include <antares/optimisation/linear-problem-api/ILinearProblemData.h>
#include <antares/solver/optim-model-filler/TimeDependentLinearExpression.h>
#include "antares/exception/InvalidArgumentError.hpp"
#include "antares/exception/LoadingError.hpp"
#include "antares/expressions/nodes/ExpressionsNodes.h"
#include "antares/expressions/visitors/HelpVisitNode.h"
#include "antares/expressions/visitors/PrintVisitor.h"
#include "antares/modeler-optimisation-container/OptimEntityContainer.h"
#include "antares/study/system-model/component.h"

/**
 * Read Linear Expression Visitor
 * Visits a Node and produces a Linear Expression (defined by an offset and non-zero
 * coefficients of variables)
 * Comparison Nodes are not allowed
 */
using namespace Antares::Expressions;
using namespace Antares::Optimization;
using namespace Antares::IO::Inputs;

namespace Antares::LinearProblem
{

ReadLinearExpressionVisitor::ReadLinearExpressionVisitor(
  const OptimEntityContainer& optimEntityContainer,
  const Api::FillContext& fillContext,
  const ModelerStudy::SystemModel::Component& component,
  const Api::ILinearProblemData* data,
  const ScenarioGroupRepository& scenarioGroupRepo):
    optimEntityContainer_(optimEntityContainer),
    component_(component),
    scenarioGroupRepo_(scenarioGroupRepo),
    scenario_(scenarioGroupRepo.scenario(component.getScenarioGroupId())),
    evalVisitor_(optimEntityContainer, fillContext, component, data, scenario_),
    evalContext_(&component, data, &scenario_),
    fillContext_(fillContext),
    data_(data),
    nbtimeSteps_(fillContext.getLocalNumberOfTimeSteps())
{
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visitMergeDuplicates(
  const Nodes::Node* node)
{
    auto expr = dispatch(node);
    expr.mergeDuplicateCoefficients();
    return expr;
}

std::string ReadLinearExpressionVisitor::name() const
{
    return "ReadLinearExpressionVisitor";
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::SumNode* node)
{
    const auto& operands = node->getOperands();
    TimeDependentLinearExpression ret(nbtimeSteps_);
    for (auto* operand: operands)
    {
        ret += dispatch(operand);
    }
    return ret;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::SubtractionNode* node)
{
    auto ret = dispatch(node->left());
    ret -= dispatch(node->right());
    return ret;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(
  const Nodes::MultiplicationNode* node)
{
    auto ret = dispatch(node->left());
    ret *= dispatch(node->right());
    return ret;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::DivisionNode* node)
{
    return dispatch(node->left()) / dispatch(node->right());
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::EqualNode*)
{
    throw Error::InvalidArgumentError("A linear expression can't contain comparison operators.");
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::LessThanOrEqualNode*)
{
    throw Error::InvalidArgumentError("A linear expression can't contain comparison operators.");
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(
  const Nodes::GreaterThanOrEqualNode*)
{
    throw Error::InvalidArgumentError("A linear expression can't contain comparison operators.");
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::NegationNode* node)
{
    auto ret = dispatch(node->child());
    return -ret;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::VariableNode* node)
{
    const auto variableStart = optimEntityContainer_.getVariableStartColumn(component_,
                                                                            node->Index());
    if (isTimeConstant(node->variability()))
    {
        return TimeDependentLinearExpression({{variableStart, 1.}}, 0.);
    }

    // At this point, VariableNode is time dependent (scenario not handled)
    TimeDependentLinearExpression linearExpr(nbtimeSteps_);
    auto variableIndex = variableStart;
    for (unsigned ts = 0; ts < nbtimeSteps_; ts++)
    {
        linearExpr[ts].addVariable(variableIndex, 1);
        ++variableIndex;
    }
    return linearExpr;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::ParameterNode* node)
{
    const auto systemParameter = evalContext_.getParameter(node->value());
    if (systemParameter.type == VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO)
    {
        double value = parameterValueToDouble(node->value(),
                                              evalContext_.getSystemParameterValue(node->value()));

        return TimeDependentLinearExpression({}, value);
    }
    if (systemParameter.type == VariabilityType::VARYING_IN_SCENARIO_ONLY)
    {
        double value = evalContext_.getParameterValue(node->value(), fillContext_.getYear(), 0);
        return TimeDependentLinearExpression({}, value);
    }
    // only dependent

    // assume global nb timeStep == nbtimeSteps
    const auto& parameters = evalContext_.getParameterValue(node->value(),
                                                            fillContext_.getYear(),
                                                            fillContext_.getGlobalFirstTimeStep(),
                                                            fillContext_.getGlobalLastTimeStep());

    return TimeDependentLinearExpression(parameters);
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::LiteralNode* node)
{
    return TimeDependentLinearExpression({}, node->value());
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::PortFieldNode* node)
{
    throw Error::InvalidArgumentError(fmt::format(
      "Port field '{}.{}' cannot be used directly in a linear expression. "
      "Use 'sum_connections({}.{})' to aggregate port field values from connected components.",
      node->getPortName(),
      node->getFieldName(),
      node->getPortName(),
      node->getFieldName()));
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(
  const Nodes::PortFieldSumNode* node)
{
    auto& portId = node->getPortName();
    auto& fieldId = node->getFieldName();

    if (const auto* noConnectionExpr = node->noConnectionExpr();
        noConnectionExpr && !component_.isPortConnected(portId))
    {
        return dispatch(noConnectionExpr);
    }

    if (const auto& areaConnection = component_.areaConnectionAtPort(portId);
        areaConnection && !fieldId.empty() && areaConnection->price == fieldId)
    {
        throw Error::InvalidArgumentError(fmt::format(
          "Field '{}' of port '{}' holds the dual value of a legacy area's balance equation "
          "and can only be used in extra-outputs, not in a linear expression.",
          fieldId,
          portId));
    }

    TimeDependentLinearExpression to_return(nbtimeSteps_);

    for (const auto& connexion_end: component_.componentConnectionsViaPort(portId))
    {
        const auto& component = connexion_end.component();
        const auto& port = connexion_end.port();

        ReadLinearExpressionVisitor visitor(optimEntityContainer_,
                                            fillContext_,
                                            component,
                                            data_,
                                            scenarioGroupRepo_);

        const Nodes::Node* node = component.nodeAtPortField(port.Id(), fieldId);
        to_return += visitor.dispatch(node);
    }

    return to_return;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::TimeShiftNode* node)
{
    checkForbiddenInTimeArgument(node->right(), node);

    auto expression = dispatch(node->left());
    const auto timeShift = Visitors::resolveTimeShift(node->right(), evalVisitor_);
    if (expression.isConstant())
    {
        return expression;
    }
    expression.rotate(timeShift);
    return expression;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::TimeIndexNode* node)
{
    checkForbiddenInTimeArgument(node->right(), node);

    auto expression = dispatch(node->left());
    Visitors::VariabilityVisitor variabilityVisitor(optimEntityContainer_, component_);
    const auto timeIndex = Antares::Expressions::Visitors::resolveTimeIndex(node->right(),
                                                                            evalVisitor_,
                                                                            variabilityVisitor);

    const auto indexableSize = expression.isConstant() ? nbtimeSteps_ : expression.size();
    if (timeIndex < 0 || static_cast<std::size_t>(timeIndex) >= indexableSize)
    {
        Expressions::Visitors::PrintVisitor visitor;
        throw Error::LoadingError(
          fmt::format("TimeIndexNode: index {} is out of range in expression '{}' ({} time steps)",
                      timeIndex,
                      visitor.dispatch(node),
                      indexableSize));
    }
    if (expression.isConstant())
    {
        return expression;
    }
    return TimeDependentLinearExpression(std::move(expression[timeIndex]));
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::TimeSumNode* node)
{
    auto expression = dispatch(node->expression());

    checkForbiddenInTimeArgument(node->from(), node);
    checkForbiddenInTimeArgument(node->to(), node);
    Visitors::VariabilityVisitor variabilityVisitor(optimEntityContainer_, component_);

    // Variability checks are independent of the local timestep (AST is immutable,
    // visitor doesn't use current timestep), so perform them once before the loop.
    Antares::Expressions::Visitors::checkTimeSumBoundVariability(node->from(), variabilityVisitor);
    Antares::Expressions::Visitors::checkTimeSumBoundVariability(node->to(), variabilityVisitor);

    // Block length as an int, to compare with the (signed) resolved bounds
    const auto nbSteps = static_cast<int>(nbtimeSteps_);

    if (expression.isConstant())
    {
        TimeDependentLinearExpression ret(nbtimeSteps_);
        for (unsigned localTimeStep = 0; localTimeStep < nbtimeSteps_; ++localTimeStep)
        {
            const auto from = Antares::Expressions::Visitors::resolveTimeSumBound(node->from(),
                                                                                  evalVisitor_,
                                                                                  localTimeStep,
                                                                                  nbSteps);
            const auto to = Antares::Expressions::Visitors::resolveTimeSumBound(node->to(),
                                                                                evalVisitor_,
                                                                                localTimeStep,
                                                                                nbSteps);
            if (from <= to)
            {
                // Constant expression: a single term, so there is nothing to cancel and it can
                // be scaled directly by the window length.
                auto term = expression[0];
                // Computed in 64 bits: to - from + 1 can exceed INT_MAX
                term *= static_cast<double>(static_cast<long long>(to) - from + 1);
                ret[localTimeStep] += term;
            }
        }
        return ret;
    }

    TimeDependentLinearExpression ret(nbtimeSteps_);
    const int size = static_cast<int>(nbtimeSteps_);

    // Sum of one full cycle of the block: independent of the time step, computed on first use.
    // Complete cycles are summed once and scaled afterwards, so that cancelling coefficients do
    // not turn into inf - inf = NaN.
    std::optional<LinearExpression> cycleSum;
    const auto getCycleSum = [&]() -> const LinearExpression&
    {
        if (!cycleSum)
        {
            cycleSum.emplace();
            for (int i = 0; i < size; ++i)
            {
                *cycleSum += expression[i];
            }
        }
        return *cycleSum;
    };

    for (unsigned localTimeStep = 0; localTimeStep < nbtimeSteps_; ++localTimeStep)
    {
        const auto from = Antares::Expressions::Visitors::resolveTimeSumBound(node->from(),
                                                                              evalVisitor_,
                                                                              localTimeStep,
                                                                              nbSteps);
        const auto to = Antares::Expressions::Visitors::resolveTimeSumBound(node->to(),
                                                                            evalVisitor_,
                                                                            localTimeStep,
                                                                            nbSteps);
        const auto window = Antares::Expressions::Visitors::splitTimeSumWindow(from, to, size);
        if (window.fullCycles > 0)
        {
            auto cycles = getCycleSum();
            cycles *= static_cast<double>(window.fullCycles);
            ret[localTimeStep] += cycles;
        }
        for (long long offset = 0; offset < window.remainder; ++offset)
        {
            ret[localTimeStep] += expression
              [Antares::Expressions::Visitors::wrapTimeSumIndex(window.first, offset, size)];
        }
    }
    return ret;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::TPlusNode* node)
{
    return TimeDependentLinearExpression(evalVisitor_.dispatch(node).valueAsDouble());
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::AllTimeSumNode* node)
{
    LinearExpression ret; // Constant expr
    auto expr = dispatch(node->child());
    if (expr.isConstant())
    {
        ret += expr[0];
        ret *= static_cast<double>(nbtimeSteps_);
        return TimeDependentLinearExpression(std::move(ret));
    }
    for (auto& s: expr)
    {
        ret += s;
    }
    return TimeDependentLinearExpression(std::move(ret));
}

TimeDependentLinearExpression visitReducedCost(const Nodes::FunctionNode*)
{
    throw Error::InvalidArgumentError(
      "A linear expression can't contain extra output operator reduced_cost.");
}

TimeDependentLinearExpression visitDual(const Nodes::FunctionNode*)
{
    throw Error::InvalidArgumentError(
      "A linear expression can't contain extra output operator dual.");
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visitPower(
  const Nodes::FunctionNode* node)
{
    auto to_return(dispatch(node->getOperands()[0]));
    auto exponentExpr = dispatch(node->getOperands()[1]);
    if (exponentExpr.size() != 1)
    {
        throw Error::InvalidArgumentError("exponent must be constant");
    }

    const auto& exponent = exponentExpr[0];
    for (auto& s: to_return)
    {
        s ^= exponent;
    }
    return to_return;
}

auto checkIsConstant = [](const std::string& op, const auto& expression)
{
    if (expression.hasCoefs())
    {
        std::string err_msg = op + " operator: its argument is not constant, but has to be.";
        throw std::invalid_argument(err_msg);
    }
};

auto checkExpressionIsConstantForFloor = [](const auto& expr) { checkIsConstant("floor", expr); };
auto checkExpressionIsConstantForCeil = [](const auto& expr) { checkIsConstant("ceil", expr); };
auto checkExpressionIsConstantForRound = [](const auto& expr) { checkIsConstant("round", expr); };
auto checkExpressionIsConstantForAbs = [](const auto& expr) { checkIsConstant("abs", expr); };

auto floorExpression = [](auto& expr) { expr.constant(std::floor(expr.constant())); };
auto ceilExpression = [](auto& expr) { expr.constant(std::ceil(expr.constant())); };
auto roundExpression = [](auto& expr) { expr.constant(std::round(expr.constant())); };
auto absExpression = [](auto& expr) { expr.constant(std::abs(expr.constant())); };

TimeDependentLinearExpression ReadLinearExpressionVisitor::visitFloor(
  const Nodes::FunctionNode* node)
{
    auto expressions = dispatch(node->getOperands()[0]);
    std::ranges::for_each(expressions, checkExpressionIsConstantForFloor);
    std::ranges::for_each(expressions, floorExpression);
    return expressions;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visitCeil(
  const Nodes::FunctionNode* node)
{
    auto expressions = dispatch(node->getOperands()[0]);
    std::ranges::for_each(expressions, checkExpressionIsConstantForCeil);
    std::ranges::for_each(expressions, ceilExpression);
    return expressions;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visitRound(
  const Nodes::FunctionNode* node)
{
    auto expressions = dispatch(node->getOperands()[0]);
    std::ranges::for_each(expressions, checkExpressionIsConstantForRound);
    std::ranges::for_each(expressions, roundExpression);
    return expressions;
}

TimeDependentLinearExpression ReadLinearExpressionVisitor::visitAbs(const Nodes::FunctionNode* node)
{
    auto expressions = dispatch(node->getOperands()[0]);
    std::ranges::for_each(expressions, checkExpressionIsConstantForAbs);
    std::ranges::for_each(expressions, absExpression);
    return expressions;
}

auto max_element_of_vector = [](const auto& v) { return *std::ranges::max_element(v); };
auto min_element_of_vector = [](const auto& v) { return *std::ranges::min_element(v); };

TimeDependentLinearExpression ReadLinearExpressionVisitor::visit(const Nodes::FunctionNode* node)
{
    switch (node->type())
    {
    case Nodes::FunctionNodeType::reduced_cost:
        return visitReducedCost(node);
    case Nodes::FunctionNodeType::dual:
        return visitDual(node);
    case Nodes::FunctionNodeType::max:
        return applyOperation(visitChildrenNodes(node), max_element_of_vector);
    case Nodes::FunctionNodeType::min:
        return applyOperation(visitChildrenNodes(node), min_element_of_vector);
    case Nodes::FunctionNodeType::pow:
        return visitPower(node);
    case Nodes::FunctionNodeType::floor:
        return visitFloor(node);
    case Nodes::FunctionNodeType::ceil:
        return visitCeil(node);
    case Nodes::FunctionNodeType::round:
        return visitRound(node);
    case Nodes::FunctionNodeType::abs:
        return visitAbs(node);
    default:
        throw std::runtime_error("Function " + node->typeToString() + " is not implemented.");
    }
}

void ReadLinearExpressionVisitor::checkForbiddenInTimeArgument(const Nodes::Node* argument,
                                                               const Nodes::Node* parent)
{
    Expressions::Visitors::PrintVisitor printVisitor;
    std::string exprStr = printVisitor.dispatch(parent);
    ForbidNodes::ForbiddenNodesVisitor checker(ForbidNodes::forbiddenInTimeArguments, exprStr);
    checker.dispatch(argument);
}

} // Namespace Antares::LinearProblem
