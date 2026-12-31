// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <string>
#include <vector>

namespace Antares::IO::Inputs::YmlSystem
{

struct Parameter
{
    std::string id;
    bool time_dependent;
    bool scenario_dependent;
    std::string value;
};

struct Property
{
    std::string id;
    std::string value;
};

struct IntegerStrategy
{
    std::string id = "exact";
    std::string heuristic_id;
};

struct Component
{
    std::string id;
    std::string model;
    std::string scenarioGroup;
    std::vector<Parameter> parameters;
    IntegerStrategy integer_strategy;

    // This field isn't an input for simulation, it's an output for the view builder
    // It's only used for building the system-for-views.yml
    std::vector<Property> properties;
};

struct ConnectionEntry
{
    std::string componentId;
    std::string portId;
};

struct Connection
{
    ConnectionEntry firstEntry;
    ConnectionEntry secondEntry;
};

struct AreaConnection
{
    std::string componentId;
    std::string portId;
    std::string areaId;
};

struct ThermalComponent
{
    std::string areaId;
    std::string clusterId;
};

struct ThermalCapacityConnection
{
    std::string componentId;
    std::string portId;
    ThermalComponent thermalComponent;
};

struct LinkComponent
{
    std::string from;
    std::string to;
};

struct LinkCapacityConnection
{
    std::string componentId;
    std::string portId;
    LinkComponent linkComponent;
};

struct System
{
    std::string id;
    std::vector<Component> components;
    std::vector<Connection> connections;
    std::vector<AreaConnection> areaConnections;
    std::vector<ThermalCapacityConnection> thermalCapacityConnections;
    std::vector<LinkCapacityConnection> linkCapacityConnections;
};

} // namespace Antares::IO::Inputs::YmlSystem
