// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Antares::ModelerStudy::SystemModel
{

/**
 * Hard-coded thermal heuristics that can be applied, component by component, between two
 * linear optimisations (same algorithms as the legacy "fast" and "accurate" unit-commitment
 * modes).
 */
enum class HeuristicType
{
    Fast,
    Accurate
};

/**
 * Hard-coded inputs/outputs of the heuristics. optim-config.yml maps each of them to a parameter
 * or a variable of the GEMS model.
 */
enum class HeuristicElement
{
    // accurate
    NumUnitsOnOpt,
    NumUnitsMax,
    MinimumNumUnitsOn,
    // fast
    GenerationPower,
    ClusterMaxGeneration,
    MinPowerPerUnit,
    MaxPowerPerUnit,
    MinimumGenerationPower,
    // both
    MinUpDuration,
    MinDownDuration
};

enum class HeuristicInputSource
{
    Parameter,
    VariableSolution,
    VariableLowerBound,
    VariableUpperBound
};

enum class HeuristicOutputTarget
{
    VariableLowerBound,
    VariableUpperBound
};

/// Time dependency expected by the heuristic for a given element
enum class HeuristicElementTimeDependency
{
    Constant,
    TimeDependent,
    Any
};

struct HeuristicInput
{
    HeuristicElement element;
    std::string id; ///< parameter or variable id in the model
    HeuristicInputSource source = HeuristicInputSource::Parameter;
};

struct HeuristicOutput
{
    HeuristicElement element;
    std::string id; ///< variable id in the model
    HeuristicOutputTarget target;
};

/// Model elements bound to the fixed schema of the fast heuristic
struct FastHeuristic
{
    HeuristicInput generationPower;
    HeuristicInput clusterMaxGeneration;
    HeuristicInput minPowerPerUnit;
    HeuristicInput maxPowerPerUnit;
    HeuristicInput minUpDuration;
    HeuristicInput minDownDuration;
    HeuristicOutput minimumGenerationPower;
};

/// Model elements bound to the fixed schema of the accurate heuristic.
///
/// The heuristic rounds up the number of units on of the first optimisation and the maximum number
/// of units (num_units_max may be fractional, as the legacy maximum available power divided by the
/// power of a unit), then sets only the lower bound of the number of units on. The other bounds
/// and constraints of the model are not adjusted: the model must remain feasible for any whole
/// number of units up to ceil(num_units_max). In particular, a generation bounded above while
/// bounded below by min_power_per_unit * num_units_on needs an upper bound of at least
/// min_power_per_unit * ceil(num_units_max), as the legacy heuristic raises the available power
/// and as the reference thermal model does with
/// max(cluster_max_generation, min_power_per_unit * ceil(cluster_max_generation /
/// max_power_per_unit)).
struct AccurateHeuristic
{
    HeuristicInput numUnitsOnOpt;
    HeuristicInput numUnitsMax;
    HeuristicInput minUpDuration;
    HeuristicInput minDownDuration;
    HeuristicOutput minimumNumUnitsOn;
};

/// All the inputs of the fast heuristic
[[nodiscard]] inline std::array<std::reference_wrapper<const HeuristicInput>, 6> heuristicInputs(
  const FastHeuristic& heuristic)
{
    return {heuristic.generationPower,
            heuristic.clusterMaxGeneration,
            heuristic.minPowerPerUnit,
            heuristic.maxPowerPerUnit,
            heuristic.minUpDuration,
            heuristic.minDownDuration};
}

/// All the inputs of the accurate heuristic
[[nodiscard]] inline std::array<std::reference_wrapper<const HeuristicInput>, 4> heuristicInputs(
  const AccurateHeuristic& heuristic)
{
    return {heuristic.numUnitsOnOpt,
            heuristic.numUnitsMax,
            heuristic.minUpDuration,
            heuristic.minDownDuration};
}

using HeuristicDefinition = std::variant<FastHeuristic, AccurateHeuristic>;

/// Heuristics declared in optim-config.yml, by model id (format: libraryId.modelId)
using HeuristicsByModel = std::map<std::string, std::vector<HeuristicDefinition>>;

[[nodiscard]] inline HeuristicType typeOf(const HeuristicDefinition& heuristic)
{
    return std::holds_alternative<FastHeuristic>(heuristic) ? HeuristicType::Fast
                                                            : HeuristicType::Accurate;
}

[[nodiscard]] inline std::optional<HeuristicType> heuristicTypeFromString(std::string_view value)
{
    if (value == "fast")
    {
        return HeuristicType::Fast;
    }
    if (value == "accurate")
    {
        return HeuristicType::Accurate;
    }
    return std::nullopt;
}

[[nodiscard]] constexpr std::string_view toString(HeuristicType type) noexcept
{
    return type == HeuristicType::Fast ? "fast" : "accurate";
}

/// Name of each heuristic element in optim-config.yml
inline constexpr std::array<std::pair<HeuristicElement, std::string_view>, 10>
  heuristicElementNames{{{HeuristicElement::NumUnitsOnOpt, "num_units_on_opt"},
                         {HeuristicElement::NumUnitsMax, "num_units_max"},
                         {HeuristicElement::MinimumNumUnitsOn, "minimum_num_units_on"},
                         {HeuristicElement::GenerationPower, "generation_power"},
                         {HeuristicElement::ClusterMaxGeneration, "cluster_max_generation"},
                         {HeuristicElement::MinPowerPerUnit, "min_power_per_unit"},
                         {HeuristicElement::MaxPowerPerUnit, "max_power_per_unit"},
                         {HeuristicElement::MinimumGenerationPower, "minimum_generation_power"},
                         {HeuristicElement::MinUpDuration, "min_up_duration"},
                         {HeuristicElement::MinDownDuration, "min_down_duration"}}};

[[nodiscard]] constexpr std::string_view toString(HeuristicElement element) noexcept
{
    for (const auto& [candidate, name]: heuristicElementNames)
    {
        if (candidate == element)
        {
            return name;
        }
    }
    return "unknown";
}

/// Heuristic element named `name` in optim-config.yml, if any
[[nodiscard]] inline std::optional<HeuristicElement> heuristicElementFromString(
  std::string_view name)
{
    for (const auto& [element, candidate]: heuristicElementNames)
    {
        if (candidate == name)
        {
            return element;
        }
    }
    return std::nullopt;
}

/// Mandatory inputs of each heuristic (fixed schema)
[[nodiscard]] inline std::span<const HeuristicElement> mandatoryInputs(HeuristicType type) noexcept
{
    using enum HeuristicElement;
    static constexpr std::array accurate = {NumUnitsOnOpt,
                                            NumUnitsMax,
                                            MinUpDuration,
                                            MinDownDuration};
    static constexpr std::array fast = {GenerationPower,
                                        ClusterMaxGeneration,
                                        MinPowerPerUnit,
                                        MaxPowerPerUnit,
                                        MinUpDuration,
                                        MinDownDuration};
    return type == HeuristicType::Accurate ? std::span<const HeuristicElement>(accurate)
                                           : std::span<const HeuristicElement>(fast);
}

/// Mandatory outputs of each heuristic (fixed schema)
[[nodiscard]] inline std::span<const HeuristicElement> mandatoryOutputs(HeuristicType type) noexcept
{
    static constexpr std::array accurate = {HeuristicElement::MinimumNumUnitsOn};
    static constexpr std::array fast = {HeuristicElement::MinimumGenerationPower};
    return type == HeuristicType::Accurate ? std::span<const HeuristicElement>(accurate)
                                           : std::span<const HeuristicElement>(fast);
}

[[nodiscard]] inline HeuristicElementTimeDependency expectedTimeDependency(HeuristicElement element)
{
    using enum HeuristicElement;
    switch (element)
    {
    case MinUpDuration:
    case MinDownDuration:
    case MinPowerPerUnit:
    case MaxPowerPerUnit:
        return HeuristicElementTimeDependency::Constant;
    case NumUnitsOnOpt:
    case GenerationPower:
    case MinimumNumUnitsOn:
    case MinimumGenerationPower:
        return HeuristicElementTimeDependency::TimeDependent;
    case NumUnitsMax:
    case ClusterMaxGeneration:
    default:
        return HeuristicElementTimeDependency::Any;
    }
}

} // namespace Antares::ModelerStudy::SystemModel
