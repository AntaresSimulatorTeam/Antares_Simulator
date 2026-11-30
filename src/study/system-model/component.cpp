// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <algorithm>
#include <fmt/format.h>

#include <boost/algorithm/string/case_conv.hpp>

#include <antares/study/system-model/component.h>
#include "antares/logs/logs.h"
using namespace Antares::Expressions::Nodes;

std::string toLowerCase(const std::string& str)
{
    std::string lowerCaseStr = str;
    boost::algorithm::to_lower(lowerCaseStr);
    return lowerCaseStr;
}

namespace Antares::ModelerStudy::SystemModel
{

static void checkIntegerStrategyValidity(const ComponentData& data)
{
    const auto& strategy = data.integer_strategy;

    if (strategy.id != "exact" && strategy.id != "relaxed" && strategy.id != "heuristic")
    {
        throw std::invalid_argument(fmt::format("Component '{}': invalid integer strategy '{}'. "
                                                "Expected 'exact', 'relaxed' or 'heuristic'",
                                                data.id,
                                                strategy.id));
    }

    if (strategy.id == "heuristic")
    {
        if (strategy.heuristic_id.empty())
        {
            throw std::invalid_argument(fmt::format("Component '{}': 'heuristic-id' is mandatory "
                                                    "when integer strategy is 'heuristic'",
                                                    data.id));
        }

        if (strategy.heuristic_id != "fast" && strategy.heuristic_id != "accurate")
        {
            throw std::invalid_argument(fmt::format("Component '{}': invalid heuristic-id '{}'. "
                                                    "Expected 'fast' or 'accurate'",
                                                    data.id,
                                                    strategy.heuristic_id));
        }
    }
    else if (!strategy.heuristic_id.empty())
    {
        throw std::invalid_argument(
          fmt::format("Component '{}': 'heuristic-id' must not be specified "
                      "when integer strategy is '{}'",
                      data.id,
                      strategy.id));
    }
}

static void checkComponentDataValidity(const ComponentData& data)
{
    // Check that mandatory attributes are not empty
    if (data.id.empty())
    {
        throw std::invalid_argument("A component can't have an empty id");
    }
    if (data.model == nullptr)
    {
        throw std::invalid_argument("A component can't have an empty model");
    }
    checkIntegerStrategyValidity(data);
    // Check that parameters values are coherent with the model
    if (data.model->Parameters().size() != data.parameter_values.size())
    {
        throw std::invalid_argument(
          fmt::format("The component \"{}\" has {} parameter(s), but its model has {}",
                      data.id,
                      data.parameter_values.size(),
                      data.model->Parameters().size()));
    }

    auto dependanceMismatchThrow =
      [&data](const std::string& parameterId, const std::string& dependanceType)
    {
        throw std::invalid_argument(
          fmt::format("Model '{}': Component '{}': Parameter '{}': {} dependance mismatch "
                      "between model and system",
                      data.model->Id(),
                      data.id,
                      parameterId,
                      dependanceType));
    };

    for (const auto& [paramName, param]: data.model->Parameters())
    {
        try
        {
            auto value = data.parameter_values.at(paramName);
            bool timeMismatch = !param.isTimeDependent() && isTimeDependent(value.type);
            bool scenarioMismatch = !param.isScenarioDependent() && isScenarioDependent(value.type);
            if (timeMismatch && scenarioMismatch)
            {
                dependanceMismatchThrow(paramName, "Time and Scenario");
            }
            if (timeMismatch)
            {
                dependanceMismatchThrow(paramName, "Time");
            }
            if (scenarioMismatch)
            {
                dependanceMismatchThrow(paramName, "Scenario");
            }
        }
        catch (const std::out_of_range&)
        {
            throw std::invalid_argument(
              fmt::format("The component '{}' has no value for parameter '{}'",
                          data.id,
                          paramName));
        }
    }
}

const std::map<std::string, ThermalComponent>& Component::portToThermalCapacityConnections() const
{
    return portToThermalConnections_;
}

const std::map<std::string, LinkComponent>& Component::portToLinkCapacityConnections() const
{
    return portToLinkConnections_;
}

Component::Component(const ComponentData& component_data)
{
    checkComponentDataValidity(component_data);
    data_ = std::move(component_data);
}

void Component::addComponentConnection(const std::string& localPortId, ConnectionEnd&& connexionEnd)
{
    componentConnectionEnds_[localPortId].push_back(std::move(connexionEnd));
}

const std::optional<AreaConnection>& Component::areaConnectionAtPort(
  const std::string& portId) const
{
    const auto& ports = getModel()->Ports();
    const auto it = ports.find(portId);
    if (it == ports.end())
    {
        std::string errMsg = "Port '" + portId + "' not found in component '" + data_.id + "'";
        throw std::invalid_argument(errMsg);
    }
    return it->second.Type().areaConnection();
}

const std::vector<ConnectionEnd>& Component::componentConnectionsViaPort(
  const std::string& portId) const
{
    static const std::vector<ConnectionEnd> emptyConnections;
    if (const auto it = componentConnectionEnds_.find(portId); it != componentConnectionEnds_.end())
    {
        return it->second;
    }
    return emptyConnections;
}

Node* Component::nodeAtPortField(const std::string& portId, const std::string& fieldId) const
{
    try
    {
        PortFieldKey key(portId, fieldId);
        return getModel()->PortFieldDefinitions().at(key).Definition().RootNode();
    }
    catch (const std::out_of_range&)
    {
        throw std::invalid_argument(
          fmt::format("Port field '{}.{}' not found in component '{}'", portId, fieldId, data_.id));
    }
}

const Expression& Component::expressionAtPortField(const std::string& portId,
                                                   const std::string& fieldId) const
{
    try
    {
        PortFieldKey key(portId, fieldId);
        return getModel()->PortFieldDefinitions().at(key).Definition();
    }
    catch (const std::out_of_range&)
    {
        throw std::invalid_argument(
          fmt::format("Port field '{}.{}' not found in component '{}'", portId, fieldId, data_.id));
    }
}

const Port& Component::findPort(const std::string& portId, const std::string& prefixMessage) const
{
    const auto& ports = getModel()->Ports();
    const auto& it = ports.find(portId);
    if (it == ports.end())
    {
        throw std::invalid_argument(prefixMessage + "Port with id '" + portId
                                    + "' not found in component '" + Id() + "'.");
    }
    return it->second;
}

void Component::checkPortFieldDefinitionExists(const std::string& portName,
                                               const std::string& fieldName,
                                               const std::string& errMsgPrefix) const
{
    if (!fieldName.empty())
    {
        PortFieldKey key(portName, fieldName);
        if (!getModel()->PortFieldDefinitions().contains(key))
        {
            logs.warning()
              << errMsgPrefix
              << fmt::format("port field '{}' is not defined in the component's model '{}'",
                             fieldName,
                             getModel()->Id());
        }
    }
}

void Component::requirePortFieldDefinition(const std::string& portId,
                                           const std::string& fieldId,
                                           const std::string& errMsgPrefix) const
{
    if (!getModel()->PortFieldDefinitions().contains(PortFieldKey(portId, fieldId)))
    {
        throw std::invalid_argument(
          errMsgPrefix
          + fmt::format("port field '{}' is not defined in the component's model '{}'",
                        fieldId,
                        getModel()->Id()));
    }
}

void Component::addAreaConnection(const std::string& localPortId, const std::string& areaId)
{
    std::string exceptionPrefix = fmt::format(
      "Cannot connect area '{}' to port '{}' of component '{}': ",
      areaId,
      localPortId,
      data_.id);
    const auto& port = findPort(localPortId, exceptionPrefix);
    const auto& area_connection = port.Type().areaConnection();
    if (!area_connection.has_value())
    {
        throw std::invalid_argument(
          exceptionPrefix
          + fmt::format("port type '{}' has no area-connection field ID defined",
                        port.Type().Id()));
    }

    checkPortFieldDefinitionExists(localPortId,
                                   area_connection->inject_to_balance,
                                   exceptionPrefix);
    checkPortFieldDefinitionExists(localPortId, area_connection->spillage_bound, exceptionPrefix);
    checkPortFieldDefinitionExists(localPortId,
                                   area_connection->unsupplied_energy_bound,
                                   exceptionPrefix);

    // 'price' is optional. Unlike the fields above it is not defined by the component's model
    // (it is provided by the area), so it must be one of the port type's fields.
    if (const auto& price = area_connection->price; !price.empty())
    {
        const auto& fields = port.Type().Fields();
        if (std::ranges::none_of(fields, [&price](const auto& f) { return f.Id() == price; }))
        {
            throw std::invalid_argument(
              exceptionPrefix
              + fmt::format("price field '{}' is not a field of port type '{}'",
                            price,
                            port.Type().Id()));
        }
    }

    if (portToAreaConnections_.contains(localPortId))
    {
        throw std::invalid_argument(exceptionPrefix
                                    + fmt::format("port is already connected to '{}'",
                                                  portToAreaConnections_.at(localPortId)));
    }

    portToAreaConnections_[localPortId] = toLowerCase(areaId);
}

void Component::addThermalCapacityConnection(const std::string& portId,
                                             const std::string& areaId,
                                             const std::string& clusterId)
{
    const std::string exceptionPrefix = fmt::format(
      "Cannot connect thermal capacity '(area = {}, "
      "clusterId = {})' to port '{}' of component '{}': ",
      areaId,
      clusterId,
      portId,
      data_.id);
    const auto& port = findPort(portId, exceptionPrefix);
    const auto thermalCapacityConnectionFieldId = port.Type().ThermalCapacityConnectionFieldId();
    if (!thermalCapacityConnectionFieldId.has_value())
    {
        throw std::invalid_argument(
          exceptionPrefix
          + fmt::format("port type '{}' has no thermal-capacity-connection field ID defined",
                        port.Type().Id()));
    }
    requirePortFieldDefinition(portId, thermalCapacityConnectionFieldId.value(), exceptionPrefix);
    if (portToThermalConnections_.contains(portId))
    {
        const auto msg = fmt::format("port '{}' port is already connected to '(area = {}, "
                                     "clusterId = {})'",
                                     portId,
                                     areaId,
                                     clusterId);
        throw std::invalid_argument(msg);
    }

    portToThermalConnections_.try_emplace(portId, ThermalComponent{toLowerCase(areaId), clusterId});
}

void Component::addLinkCapacityConnection(const std::string& portId, const LinkComponent& link)
{
    const std::string exceptionPrefix = fmt::format(
      "Cannot connect link '(from = {}, to = {})' to port '{}' of component '{}': ",
      link.from,
      link.to,
      portId,
      data_.id);
    const auto& port = findPort(portId, exceptionPrefix);
    const auto& linkCapacityConnectionFields = port.Type().LinkCapacityConnectionFieldIds();
    if (!linkCapacityConnectionFields.has_value())
    {
        throw std::invalid_argument(
          exceptionPrefix
          + fmt::format("port type '{}' has no link-capacity-connection field IDs defined",
                        port.Type().Id()));
    }
    requirePortFieldDefinition(portId, linkCapacityConnectionFields->direct, exceptionPrefix);
    requirePortFieldDefinition(portId, linkCapacityConnectionFields->indirect, exceptionPrefix);
    const auto [it, inserted] = portToLinkConnections_.try_emplace(
      portId,
      LinkComponent{toLowerCase(link.from), toLowerCase(link.to)});
    if (!inserted)
    {
        throw std::invalid_argument(
          exceptionPrefix
          + fmt::format("port is already connected to '(from = {}, to = {})'",
                        it->second.from,
                        it->second.to));
    }
}

std::optional<std::string> Component::areaConnectedToPort(const std::string& portId) const
{
    if (const auto it = portToAreaConnections_.find(portId); it != portToAreaConnections_.end())
    {
        return it->second;
    }
    return std::nullopt;
}

std::optional<ThermalComponent> Component::thermalCapacityConnectedToPort(
  const std::string& portId) const
{
    const auto it = portToThermalConnections_.find(portId);
    if (it == portToThermalConnections_.end())
    {
        return std::nullopt;
    }
    return it->second;
}

const std::map<std::string, std::string>& Component::portToAreaConnections() const
{
    return portToAreaConnections_;
}

/**
 * \brief Sets the ID of the component.
 *
 * \param id The ID to set.
 * \return Reference to the ComponentBuilder object.
 */
ComponentBuilder& ComponentBuilder::withId(const std::string_view id)
{
    data_.id = id;
    return *this;
}

/**
 * \brief Sets the model of the component.
 *
 * \param model The model to set.
 * \return Reference to the ComponentBuilder object.
 */
ComponentBuilder& ComponentBuilder::withModel(const Model* model)
{
    data_.model = model;
    return *this;
}

/**
 * \brief Sets the integer strategy of the component.
 *
 * \param id The integer strategy: exact, relaxed or heuristic.
 * \param heuristicId The heuristic (fast or accurate), only when id is heuristic.
 * \return Reference to the ComponentBuilder object.
 */
ComponentBuilder& ComponentBuilder::withIntegerStrategy(std::string id, std::string heuristicId)
{
    data_.integer_strategy.id = std::move(id);
    data_.integer_strategy.heuristic_id = std::move(heuristicId);
    return *this;
}

/**
 * \brief Sets the parameter values of the component. The parameters included should be all of the
 * model's parameters.
 *
 * \param parameter_values The map of parameter values to set.
 * \return Reference to the ComponentBuilder object.
 */
ComponentBuilder& ComponentBuilder::withParameterValues(
  std::map<std::string, ParameterTypeAndValue> parameter_values)
{
    data_.parameter_values = std::move(parameter_values);
    return *this;
}

/**
 * \brief Sets the ID of the scenario group to which the component belongs.
 *
 * \param scenario_group_id The scenario group ID to set.
 * \return Reference to the ComponentBuilder object.
 */
ComponentBuilder& ComponentBuilder::withScenarioGroupId(const std::string& scenario_group_id)
{
    data_.scenario_group_id = scenario_group_id;
    return *this;
}

/**
 * \brief Builds and returns the Component object.
 *
 * \return The constructed Component object.
 */
Component ComponentBuilder::build()
{
    Component component(data_);
    data_.reset(); // makes the ComponentBuilder re-usable
    return component;
}

} // namespace Antares::ModelerStudy::SystemModel
