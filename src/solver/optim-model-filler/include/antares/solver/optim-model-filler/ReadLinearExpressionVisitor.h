// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <antares/expressions/visitors/NodeVisitor.h>
#include <antares/optimisation/linear-problem-api/ILinearProblemData.h>
#include <antares/solver/optim-model-filler/TimeDependentLinearExpression.h>
#include "antares/expressions/nodes/ExpressionsNodes.h"
#include "antares/expressions/visitors/EvalVisitor.h"
#include "antares/modeler-optimisation-container/OptimEntityContainer.h"
#include "antares/study/system-model/component.h"
/**
 * Read Linear Expression Visitor
 * Visits a Node and produces a Linear Expression (defined by an offset and non-zero
 * coefficients of variables)
 * Comparison Nodes are not allowed
 */

using namespace Antares::Expressions;

namespace Antares::LinearProblem
{

class ReadLinearExpressionVisitor: public Expressions::Visitors::NodeVisitor<
                                     Antares::Optimization::TimeDependentLinearExpression>
{
public:
    /**
     * @brief Constructs a clone visitor with the specified registry for creating new nodes.
     *
     * @param registry The registry used for creating new nodes.
     */
    explicit ReadLinearExpressionVisitor(
      const OptimEntityContainer& optimEntityContainer,
      const Antares::LinearProblem::Api::FillContext& fillContext,
      const Antares::ModelerStudy::SystemModel::Component& component,
      const LinearProblem::Api::ILinearProblemData* data,
      const LinearProblem::ScenarioGroupRepository& scenarioGroupRepo);

    Antares::Optimization::TimeDependentLinearExpression visitMergeDuplicates(
      const Nodes::Node* node);

    std::string name() const override;

    Antares::Optimization::TimeDependentLinearExpression visit(const Nodes::SumNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::SubtractionNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::MultiplicationNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::DivisionNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::EqualNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::LessThanOrEqualNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::GreaterThanOrEqualNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::NegationNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::VariableNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::ParameterNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::LiteralNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::PortFieldNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::PortFieldSumNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::TimeShiftNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::TimeIndexNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::TimeSumNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::TPlusNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::AllTimeSumNode* node) override;

    Antares::Optimization::TimeDependentLinearExpression visit(
      const Nodes::FunctionNode* node) override;

    static void checkForbiddenInTimeArgument(const Nodes::Node* argument,
                                             const Nodes::Node* parent);

private:
    Optimization::TimeDependentLinearExpression visitPower(const Nodes::FunctionNode* node);
    Optimization::TimeDependentLinearExpression visitFloor(const Nodes::FunctionNode* node);
    Optimization::TimeDependentLinearExpression visitCeil(const Nodes::FunctionNode* node);
    Optimization::TimeDependentLinearExpression visitRound(const Nodes::FunctionNode* node);
    Optimization::TimeDependentLinearExpression visitAbs(const Nodes::FunctionNode* node);

    const Antares::LinearProblem::OptimEntityContainer& optimEntityContainer_;
    const Antares::ModelerStudy::SystemModel::Component& component_;
    const LinearProblem::ScenarioGroupRepository& scenarioGroupRepo_;
    const LinearProblem::Api::IScenario& scenario_;
    Antares::Expressions::Visitors::EvalVisitor evalVisitor_;
    const Antares::LinearProblem::EvaluationContext evalContext_;
    const Antares::LinearProblem::Api::FillContext& fillContext_;
    const LinearProblem::Api::ILinearProblemData* data_;

    const unsigned nbtimeSteps_;
};
} // namespace Antares::LinearProblem
