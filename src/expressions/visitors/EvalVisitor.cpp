// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/expressions/visitors/EvalVisitor.h"

#include <fmt/format.h>
#include <numeric>
#include <optional>
#include <ranges>
#include <stdexcept>

#include <antares/expressions/nodes/ExpressionsNodes.h>
#include <antares/expressions/visitors/PrintVisitor.h>
#include <antares/expressions/visitors/TimeSumUtils.h>
#include <antares/expressions/visitors/VariabilityVisitor.h>
#include <antares/optimisation/linear-problem-api/ILinearProblemData.h>
#include <antares/solver/optim-model-filler/outOfBoundsTimeShift.h>
#include "antares/expressions/ShiftVector.h"
#include "antares/modeler-optimisation-container/OptimEntityContainer.h"
#include "antares/utils/vector-utils.h"

using namespace Antares::LinearProblem;
using namespace Antares::Utils;

namespace Antares::Expressions::Visitors
{
// Time sum utilities are provided by TimeSumUtils.h

EvalVisitor::EvalVisitor(const OptimEntityContainer& optimContainer,
                         const Api::FillContext& fillContext,
                         const ModelerStudy::SystemModel::Component& component,
                         const Api::ILinearProblemData* data,
                         const Api::IScenario& scenario,
                         const Api::IAreaPriceProvider* areaPriceProvider):
    // TODO put component or its id inside context, it is already component-bound.
    // Plus it is mandatory to visit Variables & PortFieldSums
    // Else, create a PostOptimEvalVisitor that inherits from EvalVisitor & has a different ctor
    optimContainer_(optimContainer),
    component_(component),
    data_(data),
    scenario_(scenario),
    evalContext_(&component, data, &scenario),
    fillContext_(fillContext),
    areaPriceProvider_(areaPriceProvider)
{
}

const ModelerStudy::SystemModel::Component& EvalVisitor::component() const
{
    return component_;
}

const LinearProblem::OptimEntityContainer& EvalVisitor::optimEntityContainer() const
{
    return optimContainer_;
}

EvalVisitor EvalVisitor::forComponent(const ModelerStudy::SystemModel::Component& component) const
{
    return EvalVisitor(optimContainer_,
                       fillContext_,
                       component,
                       data_,
                       scenario_,
                       areaPriceProvider_);
}

EvaluationResult EvalVisitor::visit(const Nodes::SumNode* node)
{
    const auto& operands = node->getOperands();
    return std::accumulate(std::begin(operands),
                           std::end(operands),
                           EvaluationResult{0.},
                           [this](const EvaluationResult& sum, const Nodes::Node* operand)
                           { return sum + dispatch(operand); });
}

EvaluationResult EvalVisitor::visit(const Nodes::SubtractionNode* node)
{
    return dispatch(node->left()) - dispatch(node->right());
}

EvaluationResult EvalVisitor::visit(const Nodes::MultiplicationNode* node)
{
    return dispatch(node->left()) * dispatch(node->right());
}

EvaluationResult EvalVisitor::visit(const Nodes::DivisionNode* node)
{
    return dispatch(node->left()) / dispatch(node->right());
}

EvaluationResult EvalVisitor::visit(const Nodes::EqualNode* node)
{
    return dispatch(node->left()) == dispatch(node->right());
}

EvaluationResult EvalVisitor::visit(const Nodes::LessThanOrEqualNode* node)
{
    return dispatch(node->left()) <= dispatch(node->right());
}

EvaluationResult EvalVisitor::visit(const Nodes::GreaterThanOrEqualNode* node)
{
    return dispatch(node->left()) >= dispatch(node->right());
}

EvaluationResult EvalVisitor::visit(const Nodes::VariableNode* node)
{
    if (isTimeConstant(node->variability()))
    {
        const std::span componentVariables = optimContainer_.getComponentVariable(
          component_,
          node->Index(),
          1 /* single timestep*/);

        return EvaluationResult(componentVariables[0]->solutionValue());
    }
    // VARYING_IN_TIME_ONLY or VARYING_IN_TIME_AND_SCENARIO)
    const unsigned nbTimeStep = fillContext_.getLocalNumberOfTimeSteps();
    std::vector<double> varValues(nbTimeStep, 0.0);
    const std::span componentVariables = optimContainer_.getComponentVariable(component_,
                                                                              node->Index(),
                                                                              nbTimeStep);
    for (unsigned varInd = 0; varInd < nbTimeStep; ++varInd)
    {
        varValues[varInd] = componentVariables[varInd]->solutionValue();
    }

    return EvaluationResult{varValues};
}

EvaluationResult EvalVisitor::visit(const Nodes::ParameterNode* node)
{
    const auto systemParameter = evalContext_.getParameter(node->value());
    if (isConstant(systemParameter.type))
    {
        return EvaluationResult{
          parameterValueToDouble(node->value(),
                                 evalContext_.getSystemParameterValue(node->value()))};
    }

    unsigned year = fillContext_.getYear();
    if (systemParameter.type == VariabilityType::VARYING_IN_SCENARIO_ONLY)
    {
        return EvaluationResult(evalContext_.getParameterValue(node->value(), year, 0));
    }

    std::vector<double> params;
    params.reserve(fillContext_.getLocalNumberOfTimeSteps());
    for (auto t = fillContext_.getGlobalFirstTimeStep(); t <= fillContext_.getGlobalLastTimeStep();
         ++t)
    {
        params.emplace_back(evalContext_.getParameterValue(node->value(), year, t));
    }
    return EvaluationResult{params};
}

EvaluationResult EvalVisitor::visit(const Nodes::LiteralNode* node)
{
    return EvaluationResult{node->value()};
}

EvaluationResult EvalVisitor::visit(const Nodes::NegationNode* node)
{
    return -dispatch(node->child());
}

EvaluationResult EvalVisitor::visit(const Nodes::PortFieldNode* node)
{
    // gp : what's the point of this function ?
    // gp : indeed, it seems that, considering function visit below
    // gp : (visit(const Nodes::PortFieldSumNode* node)), we never call the current function.
    // gp : in this case, it should be empty, at least to make it clear it's dead code.
    std::string portId = node->getPortName();
    std::string fieldId = node->getFieldName();

    const auto* nodeToVisit = component_.nodeAtPortField(portId, fieldId);
    return dispatch(nodeToVisit);
}

EvaluationResult EvalVisitor::visit(const Nodes::PortFieldSumNode* node)
{
    std::string portId = node->getPortName();
    std::string fieldId = node->getFieldName();

    if (const auto* noConnectionExpr = node->noConnectionExpr();
        noConnectionExpr && !component_.isPortConnected(portId))
    {
        return dispatch(noConnectionExpr);
    }

    EvaluationResult result(0.);
    for (const auto connectionEnd: component_.componentConnectionsViaPort(portId))
    {
        const auto& component = connectionEnd.component();
        const auto& port = connectionEnd.port();
        EvalVisitor visitor(optimContainer_,
                            fillContext_,
                            component,
                            data_,
                            scenario_,
                            areaPriceProvider_);
        const auto* nodeToVisit = component.nodeAtPortField(port.Id(), fieldId);
        auto dispatchResult = visitor.dispatch(nodeToVisit);
        result += dispatchResult;
    }

    // A port is either connected to GEMS peers (componentConnectionsViaPort, looped above) or
    // to a single legacy area (portToAreaConnections_), never both: the two maps backing these
    // accessors are mutually exclusive per port. So in practice only one of the two additions to
    // `result` is ever non-zero for a given port; this just completes sum_connections' semantics
    // for the area-connected case, where the "connection" is a legacy area rather than a GEMS
    // component and the only field that can be summed this way is the area's dual price.
    if (const auto areaId = component_.areaConnectedToPort(portId))
    {
        const auto& areaConnection = component_.areaConnectionAtPort(portId);
        if (areaConnection && !fieldId.empty() && areaConnection->price == fieldId)
        {
            result += areaPrice(*areaId);
        }
    }

    return result;
}

EvaluationResult EvalVisitor::areaPrice(const std::string& areaId) const
{
    if (!areaPriceProvider_)
    {
        return EvaluationResult(0.);
    }

    const unsigned nbTimeStep = fillContext_.getLocalNumberOfTimeSteps();
    std::vector prices(nbTimeStep, 0.0);
    for (unsigned t = 0; t < nbTimeStep; ++t)
    {
        prices[t] = areaPriceProvider_->getAreaPrice(areaId,
                                                     fillContext_.getLocalFirstTimeStep() + t);
    }
    return EvaluationResult{prices};
}

EvaluationResult EvalVisitor::visit(const Nodes::TimeShiftNode* node)
{
    const auto ret = dispatch(node->left());
    // it must be single value:  expression[IHaveTobeEvaluatedAsSingleValue],
    const auto timeShift = resolveTimeShift(node->right(), *this);
    return ret.timeShift(timeShift);
}

EvaluationResult EvalVisitor::visit(const Nodes::TimeIndexNode* node)
{
    const auto ret = dispatch(node->left());
    VariabilityVisitor variabilityVisitor(optimContainer_, component_);
    const auto timeIndex = resolveTimeIndex(node->right(), *this, variabilityVisitor);
    const auto numberOfTimeSteps = fillContext_.getLocalNumberOfTimeSteps();
    if (timeIndex < 0 || static_cast<std::size_t>(timeIndex) >= numberOfTimeSteps)
    {
        PrintVisitor printVisitor;
        throw EvalResultTimeIndexOutOfRange(
          fmt::format("TimeIndexNode: index {} is out of range in expression '{}' ({} time steps)",
                      timeIndex,
                      printVisitor.dispatch(node),
                      numberOfTimeSteps));
    }
    return ret[timeIndex];
}

EvaluationResult EvalVisitor::visit(const Nodes::TimeSumNode* node)
{
    VariabilityVisitor variabilityVisitor(optimContainer_, component_);
    checkTimeSumBoundVariability(node->from(), variabilityVisitor);
    checkTimeSumBoundVariability(node->to(), variabilityVisitor);

    auto result = dispatch(node->expression());
    result.toConstantVector(fillContext_.getLocalNumberOfTimeSteps());

    std::vector<double> values(fillContext_.getLocalNumberOfTimeSteps(), 0.0);
    const int size = static_cast<int>(values.size());

    // Sum of one full cycle of the block: independent of the time step, computed on first use.
    // Complete cycles are summed once and scaled afterwards, so that cancelling values do not
    // turn into inf - inf = NaN.
    std::optional<double> cycleSum;
    const auto getCycleSum = [&]
    {
        if (!cycleSum)
        {
            double sum = 0.0;
            for (int i = 0; i < size; ++i)
            {
                sum += result[i].valueAsDouble();
            }
            cycleSum = sum;
        }
        return *cycleSum;
    };

    for (unsigned localTimeStep = 0; localTimeStep < values.size(); ++localTimeStep)
    {
        const auto from = resolveTimeSumBound(node->from(), *this, localTimeStep, size);
        const auto to = resolveTimeSumBound(node->to(), *this, localTimeStep, size);
        const auto window = splitTimeSumWindow(from, to, size);
        double tailSum = 0.0;
        for (long long offset = 0; offset < window.remainder; ++offset)
        {
            tailSum += result[wrapTimeSumIndex(window.first, offset, size)].valueAsDouble();
        }
        values[localTimeStep] = window.fullCycles > 0
                                  ? static_cast<double>(window.fullCycles) * getCycleSum() + tailSum
                                  : tailSum;
    }

    return EvaluationResult(values);
}

EvaluationResult EvalVisitor::visit(const Nodes::TPlusNode* node)
{
    const auto offset = static_cast<int>(dispatch(node->child()).valueAsDouble());
    return EvaluationResult(
      static_cast<double>(static_cast<int>(fillContext_.getGlobalFirstTimeStep()) + offset));
}

EvaluationResult EvalVisitor::visit(const Nodes::AllTimeSumNode* node)
{
    const EvaluationResult result = dispatch(node->child());
    return result.alltimeSum(fillContext_.getLocalNumberOfTimeSteps());
}

EvaluationResult EvalVisitor::visitDual(const Nodes::FunctionNode* node)
{
    const auto indexNode = dynamic_cast<Nodes::LiteralNode*>(node->getOperands().at(1));
    unsigned int cstrIndex = static_cast<unsigned int>(indexNode->value());
    const auto& constraint = component_.getModel()->Constraints().at(cstrIndex);
    const auto& variability = optimContainer_.getConstraintVariability(component_, cstrIndex);

    if (isTimeConstant(variability))
    {
        const auto constraints = optimContainer_.componentConstraints(component_, cstrIndex, 1);
        return EvaluationResult(constraints[0]->dual());
    }

    // The constraint depends on time
    const unsigned nbTimeStep = fillContext_.getLocalNumberOfTimeSteps();
    std::vector<double> constraintValues(nbTimeStep, 0.0);
    const auto activeConstraintCount = optimContainer_.getConstraintCount(component_, cstrIndex);
    const auto componentConstraints = optimContainer_.componentConstraints(component_,
                                                                           cstrIndex,
                                                                           activeConstraintCount);

    if (constraint.outOfBoundsProcessingMode()
        == ModelerStudy::SystemModel::OutOfBoundsProcessingMode::CYCLIC)
    {
        for (unsigned constraintInd = 0; constraintInd < nbTimeStep; ++constraintInd)
        {
            constraintValues[constraintInd] = componentConstraints[constraintInd]->dual();
        }
        return EvaluationResult{constraintValues};
    }

    std::size_t activeConstraintIndex = 0;
    for (unsigned timeStep = fillContext_.getLocalFirstTimeStep();
         timeStep <= fillContext_.getLocalLastTimeStep();
         ++timeStep)
    {
        const auto localTimeStep = timeStep - fillContext_.getLocalFirstTimeStep();
        if (LinearProblem::hasOutOfBoundsTimeShift(constraint.expression().RootNode(),
                                                   timeStep,
                                                   fillContext_,
                                                   *this))
        {
            continue;
        }

        if (activeConstraintIndex >= componentConstraints.size())
        {
            throw std::runtime_error("Inconsistent number of active constraints for dual().");
        }

        constraintValues[localTimeStep] = componentConstraints[activeConstraintIndex++]->dual();
    }

    return EvaluationResult{constraintValues};
}

auto PowerOp = [](const auto& a, const auto& b) { return std::pow(a, b); };
auto FloorOp = [](double d) { return std::floor(d); };
auto CeilOp = [](double d) { return std::ceil(d); };
auto RoundOp = [](double d) { return std::round(d); };
auto AbsOp = [](double d) { return std::abs(d); };

EvaluationResult EvalVisitor::visitPow(const Nodes::FunctionNode* node)
{
    const auto numbers = node->getOperands();
    auto base = dispatch(numbers.at(0));
    auto exponent = dispatch(numbers.at(1));
    return base.evaluateBinaryOperation(exponent, PowerOp);
}

EvaluationResult EvalVisitor::visitFloor(const Nodes::FunctionNode* node)
{
    auto* floor_arg = node->getOperands()[0];
    return dispatch(floor_arg).evaluateUnaryOperation(FloorOp);
}

EvaluationResult EvalVisitor::visitCeil(const Nodes::FunctionNode* node)
{
    auto* ceil_arg = node->getOperands()[0];
    return dispatch(ceil_arg).evaluateUnaryOperation(CeilOp);
}

EvaluationResult EvalVisitor::visitRound(const Nodes::FunctionNode* node)
{
    auto* round_arg = node->getOperands()[0];
    return dispatch(round_arg).evaluateUnaryOperation(RoundOp);
}

EvaluationResult EvalVisitor::visitAbs(const Nodes::FunctionNode* node)
{
    auto* abs_arg = node->getOperands()[0];
    return dispatch(abs_arg).evaluateUnaryOperation(AbsOp);
}

EvaluationResult EvalVisitor::visit(const Nodes::FunctionNode* node)
{
    switch (node->type())
    {
    case Nodes::FunctionNodeType::reduced_cost:
        return visitReducedCost(node);
    case Nodes::FunctionNodeType::dual:
        return visitDual(node);
    case Nodes::FunctionNodeType::max:
        return applyOperation(visitChildrenNodes(node),
                              [](const auto& v) { return *std::ranges::max_element(v); });
    case Nodes::FunctionNodeType::min:
        return applyOperation(visitChildrenNodes(node),
                              [](const auto& v) { return *std::ranges::min_element(v); });
    case Nodes::FunctionNodeType::pow:
        return visitPow(node);
    case Nodes::FunctionNodeType::floor:
        return visitFloor(node);
    case Nodes::FunctionNodeType::ceil:
        return visitCeil(node);
    case Nodes::FunctionNodeType::round:
        return visitRound(node);
    case Nodes::FunctionNodeType::abs:
        return visitAbs(node);
    default:
        return EvaluationResult(0);
    }
}

EvaluationResult EvalVisitor::visitReducedCost(const Nodes::FunctionNode* node)
{
    const auto varNode = dynamic_cast<Nodes::VariableNode*>(node->getOperands().at(0));

    if (isTimeConstant(varNode->variability()))
    {
        const std::span componentVariables = optimContainer_.getComponentVariable(
          component_,
          varNode->Index(),
          1 /* single timestep*/);
        return EvaluationResult(componentVariables[0]->reducedCost());
    }

    // The variable depends on time
    const unsigned nbTimeStep = fillContext_.getLocalNumberOfTimeSteps();
    std::vector<double> varValues(nbTimeStep, 0.);
    const std::span componentVariables = optimContainer_.getComponentVariable(component_,
                                                                              varNode->Index(),
                                                                              nbTimeStep);
    for (unsigned varInd = 0; varInd < nbTimeStep; ++varInd)
    {
        varValues[varInd] = componentVariables[varInd]->reducedCost();
    }
    return EvaluationResult{varValues};
}

std::string EvalVisitor::name() const
{
    return "EvalVisitor";
}

EvalVisitorDivisionException::EvalVisitorDivisionException(double left,
                                                           double right,
                                                           const std::string& message):
    std::runtime_error("DivisionNode: Error while evaluating : " + std::to_string(left) + "/"
                       + std::to_string(right) + " " + message)
{
}

EvalVisitorNotImplemented::EvalVisitorNotImplemented(const std::string& visitor,
                                                     const std::string& node):
    std::invalid_argument("Visitor" + visitor + " not implemented for node type " + node)
{
}

EvaluationResult::EvaluationResult(double value):
    value_(value)
{
}

EvaluationResult::EvaluationResult(const std::vector<double>& values):
    value_(values)
{
}

EvaluationResult::EvaluationResult(std::vector<double>&& values)
{
    value_ = std::move(values);
}

size_t EvaluationResult::size() const
{
    if (std::holds_alternative<std::vector<double>>(value_))
    {
        return std::get<std::vector<double>>(value_).size();
    }
    return 1;
}

void EvaluationResult::toConstantVector(const size_t size)
{
    if (std::holds_alternative<double>(value_))
    {
        const double value = std::get<double>(value_);
        value_ = std::vector<double>(size, value);
    }
}

double EvaluationResult::value(unsigned i) const
{
    if (std::holds_alternative<std::vector<double>>(value_))
    {
        const auto& values = std::get<std::vector<double>>(value_);
        return values.at(i);
    }
    return std::get<double>(value_);
}

EvaluationResult::EvaluationResult(const std::variant<double, std::vector<double>>& value):
    value_(value)
{
}

EvaluationResult EvaluationResult::timeShift(int shift) const
{
    if (std::holds_alternative<double>(value_))
    {
        return EvaluationResult(std::get<double>(value_));
    }

    auto shifted_values = shiftVector(std::get<std::vector<double>>(value_), shift);
    return EvaluationResult(shifted_values);
}

EvaluationResult EvaluationResult::timeSumOnVector(int from, int to) const
{
    const std::vector<double> values = valuesAsVector(); // Exception throw if value_ not a vector
    std::vector<double> to_return(values.size(), 0.);
    // 64-bit counter: with to == INT_MAX, an int counter would overflow on the last increment
    for (long long shift = from; shift <= to; ++shift)
    {
        std::vector<double> shifted_values = shiftVector(values, static_cast<int>(shift));
        to_return += shifted_values;
    }
    return EvaluationResult(to_return);
}

EvaluationResult EvaluationResult::alltimeSum(int numberOfTimeStep) const
{
    EvaluationResult ret(0.);
    for (auto t = 0; t < numberOfTimeStep; ++t)
    {
        ret += operator[](t);
    }
    return ret;
}

EvaluationResult EvaluationResult::operator[](int timeIndex) const
{
    if (std::holds_alternative<double>(value_))
    {
        return *this;
    }
    const auto& vec = std::get<std::vector<double>>(value_);
    if (timeIndex < 0 || (unsigned)timeIndex >= vec.size())
    {
        throw EvalResultTimeIndexOutOfRange("timeIndex is out of range");
    }
    return EvaluationResult(vec.at(timeIndex));
}

} // namespace Antares::Expressions::Visitors
