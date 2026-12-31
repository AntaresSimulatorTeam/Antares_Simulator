
// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "antares/io/inputs/yml-optim-config/OptimConfig.h"

#include "yaml-cpp/yaml.h"

namespace Antares::IO::Inputs::YmlOptimConfig
{
inline bool hasModelDecomposition(const YAML::Node& model)
{
    const auto section = model["model-decomposition"];
    return section.IsDefined() && !section.IsNull();
}

inline bool hasHeuristicDefinitions(const YAML::Node& model)
{
    const auto section = model["heuristics"];
    return section.IsDefined() && section.IsSequence() && section.size() != 0;
}
} // namespace Antares::IO::Inputs::YmlOptimConfig

namespace YAML
{

template<typename T>
inline T as_fallback_default(const Node& n)
{
    return n.as<T>(T());
}

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::Variable>
{
public:
    static bool decode(const Node& node, Antares::IO::Inputs::YmlOptimConfig::Variable& rhs);
};

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::Constraint>
{
public:
    static bool decode(const Node& node, Antares::IO::Inputs::YmlOptimConfig::Constraint& rhs);
};

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::ConstraintOutOfBoundsProcessing>
{
public:
    static bool decode(const Node& node,
                       Antares::IO::Inputs::YmlOptimConfig::ConstraintOutOfBoundsProcessing& rhs);
};

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::Objective>
{
public:
    static bool decode(const Node& node, Antares::IO::Inputs::YmlOptimConfig::Objective& rhs);
};

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::Model>
{
public:
    static bool decode(const Node& node, Antares::IO::Inputs::YmlOptimConfig::Model& rhs);
};

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::ScenarioScope>
{
public:
    static bool decode(const Node& node, Antares::IO::Inputs::YmlOptimConfig::ScenarioScope& rhs);
};

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::OptimConfig>
{
public:
    static bool decode(const Node& node, Antares::IO::Inputs::YmlOptimConfig::OptimConfig& rhs);
};

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::HeuristicInput>
{
public:
    static bool decode(const Node& node, Antares::IO::Inputs::YmlOptimConfig::HeuristicInput& rhs);
};

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::HeuristicOutput>
{
public:
    static bool decode(const Node& node, Antares::IO::Inputs::YmlOptimConfig::HeuristicOutput& rhs);
};

template<>
class convert<Antares::IO::Inputs::YmlOptimConfig::Heuristic>
{
public:
    static bool decode(const Node& node, Antares::IO::Inputs::YmlOptimConfig::Heuristic& rhs);
};

} // namespace YAML
