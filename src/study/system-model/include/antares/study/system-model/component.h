// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <map>
#include <optional>
#include <vector>

#include <antares/expressions/nodes/PortFieldNode.h>
#include <antares/study/system-model-base/variabilityType.h>
#include "antares/study/system-model/connection.h"
#include "antares/study/system-model/heuristic.h"

#include "model.h"

namespace Antares::ModelerStudy::SystemModel
{

// this struct contains more or less the same infos as the one in system.h
struct ParameterTypeAndValue
{
    std::string id;
    LinearProblem::VariabilityType type;
    std::string value;
};

/**
 * How the integer variables of a component are handled (system.yml, field "integer-strategy"):
 * - EXACT: the model is used as is (integer variables stay integer)
 * - RELAXED: integer variables are linearly relaxed
 * - HEURISTIC: integer variables are linearly relaxed, and a heuristic (fast or accurate) adjusts
 *   the bounds of some variables between two optimisations
 */
enum class IntegerStrategyKind
{
    EXACT,
    RELAXED,
    HEURISTIC
};

struct IntegerStrategy
{
    IntegerStrategyKind kind = IntegerStrategyKind::EXACT;
    /// The heuristic applied, used only when kind is HEURISTIC
    std::optional<HeuristicType> heuristic;
};

/**
 * Defines the attributes of the Component class
 * Made into a struct to avoid duplication in ComponentBuilder
 */
class ComponentData final
{
public:
    std::string id;
    const Model* model = nullptr;
    std::map<std::string, ParameterTypeAndValue> parameter_values;
    std::string scenario_group_id;
    IntegerStrategy integer_strategy;

    void reset()
    {
        id.clear();
        model = nullptr;
        parameter_values.clear();
        scenario_group_id.clear();
        integer_strategy = {};
    }
};

struct ThermalComponent
{
    std::string areaId;
    std::string clusterId;
};

struct LinkComponent
{
    std::string from;
    std::string to;
};

/**
 * Defines an actual component of the simulated system.
 */
class Component final
{
public:
    // Only allowing one private constructor (see below) to forbid empty Components
    Component() = delete;

    const std::string& Id() const
    {
        return data_.id;
    }

    const Model* getModel() const
    {
        return data_.model;
    }

    [[nodiscard]] bool hasRelaxedIntegerVariables() const
    {
        return data_.integer_strategy.kind != IntegerStrategyKind::EXACT;
    }

    /// The heuristic applied to the component, if its integer strategy is "heuristic"
    [[nodiscard]] std::optional<HeuristicType> heuristicType() const
    {
        if (data_.integer_strategy.kind != IntegerStrategyKind::HEURISTIC)
        {
            return std::nullopt;
        }
        return data_.integer_strategy.heuristic;
    }

    /// The heuristic applied to the component, nullptr if its integer strategy is not "heuristic"
    /// or if the heuristic is not declared for its model
    [[nodiscard]] const HeuristicDefinition* heuristic() const
    {
        const auto type = heuristicType();
        return type ? data_.model->heuristic(*type) : nullptr;
    }

    const std::map<std::string, ParameterTypeAndValue>& getParameterValues() const
    {
        return data_.parameter_values;
    }

    std::string getParameterValue(const std::string& parameter_id) const
    {
        if (!data_.parameter_values.contains(parameter_id))
        {
            throw std::invalid_argument("Parameter '" + parameter_id + "' not found in component '"
                                        + data_.id + "'");
        }
        return data_.parameter_values.at(parameter_id).value;
    }

    std::string getScenarioGroupId() const
    {
        return data_.scenario_group_id;
    }

    void addComponentConnection(const std::string& localPortId, ConnectionEnd&& connection);
    const std::optional<AreaConnection>& areaConnectionAtPort(const std::string& portId) const;

    const std::vector<ConnectionEnd>& componentConnectionsViaPort(const std::string& portId) const;

    /**
     * @brief Whether the port is connected to anything: another component, a legacy area, a
     * legacy thermal cluster or a legacy link.
     */
    [[nodiscard]] bool isPortConnected(const std::string& portId) const;

    Expressions::Nodes::Node* nodeAtPortField(const std::string& portId,
                                              const std::string& fieldId) const;

    const Expression& expressionAtPortField(const std::string& portId,
                                            const std::string& fieldId) const;

    void addAreaConnection(const std::string& localPortId, const std::string& areaId);

    void addThermalCapacityConnection(const std::string& portId,
                                      const std::string& areaId,
                                      const std::string& clusterId);
    void addLinkCapacityConnection(const std::string& portId, const LinkComponent& link);
    std::optional<std::string> areaConnectedToPort(const std::string& portId) const;

    const std::map<std::string, std::string>& portToAreaConnections() const;

    const std::map<std::string, ThermalComponent>& portToThermalCapacityConnections() const;
    const std::map<std::string, LinkComponent>& portToLinkCapacityConnections() const;

    std::optional<ThermalComponent> thermalCapacityConnectedToPort(const std::string& portId) const;

    const Port& findPort(const std::string& portId, const std::string& prefixMessage) const;

private:
    void checkPortFieldDefinitionExists(const std::string& portName,
                                        const std::string& fieldName,
                                        const std::string& errMsgPrefix) const;
    void requirePortFieldDefinition(const std::string& portId,
                                    const std::string& fieldId,
                                    const std::string& errMsgPrefix) const;

    // Only ComponentBuilder is allowed to build Component instances
    friend class ComponentBuilder;
    explicit Component(const ComponentData& component_data);
    std::map<std::string, std::vector<ConnectionEnd>> componentConnectionEnds_;
    std::map<std::string, std::string> portToAreaConnections_;
    std::map<std::string, ThermalComponent> portToThermalConnections_;
    std::map<std::string, LinkComponent> portToLinkConnections_;
    ComponentData data_;
};

class ComponentBuilder final
{
public:
    ComponentBuilder& withId(std::string_view id);
    ComponentBuilder& withModel(const Model* model);
    ComponentBuilder& withIntegerStrategy(IntegerStrategy integerStrategy);
    ComponentBuilder& withParameterValues(
      std::map<std::string, ParameterTypeAndValue> parameter_values);
    ComponentBuilder& withScenarioGroupId(const std::string& scenario_group_id);
    Component build();

private:
    ComponentData data_;
};

} // namespace Antares::ModelerStudy::SystemModel
