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
    FAST,
    ACCURATE
};

/**
 * Hard-coded inputs/outputs of the heuristics. optim-config.yml maps each of them to a parameter
 * or a variable of the GEMS model.
 */
enum class HeuristicElement
{
    // accurate
    NUM_UNITS_ON_OPT,
    NUM_UNITS_MAX,
    MINIMUM_NUM_UNITS_ON,
    // fast
    GENERATION_POWER,
    CLUSTER_MAX_GENERATION,
    MIN_POWER_PER_UNIT,
    MAX_POWER_PER_UNIT,
    MINIMUM_GENERATION_POWER,
    // both
    MIN_UP_DURATION,
    MIN_DOWN_DURATION
};

enum class HeuristicInputSource
{
    PARAMETER,
    VARIABLE_SOLUTION,
    VARIABLE_LOWER_BOUND,
    VARIABLE_UPPER_BOUND
};

enum class HeuristicOutputTarget
{
    VARIABLE_LOWER_BOUND,
    VARIABLE_UPPER_BOUND
};

/// Time dependency expected by the heuristic for a given element
enum class HeuristicElementTimeDependency
{
    CONSTANT,
    TIME_DEPENDENT,
    ANY
};

struct HeuristicInput
{
    HeuristicElement element;
    std::string id; ///< parameter or variable id in the model
    HeuristicInputSource source = HeuristicInputSource::PARAMETER;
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
    return std::holds_alternative<FastHeuristic>(heuristic) ? HeuristicType::FAST
                                                            : HeuristicType::ACCURATE;
}

[[nodiscard]] inline std::optional<HeuristicType> heuristicTypeFromString(std::string_view value)
{
    if (value == "fast")
    {
        return HeuristicType::FAST;
    }
    if (value == "accurate")
    {
        return HeuristicType::ACCURATE;
    }
    return std::nullopt;
}

[[nodiscard]] constexpr std::string_view toString(HeuristicType type) noexcept
{
    return type == HeuristicType::FAST ? "fast" : "accurate";
}

/// Name of each heuristic element in optim-config.yml
inline constexpr std::array<std::pair<HeuristicElement, std::string_view>, 10>
  heuristicElementNames{{{HeuristicElement::NUM_UNITS_ON_OPT, "num_units_on_opt"},
                         {HeuristicElement::NUM_UNITS_MAX, "num_units_max"},
                         {HeuristicElement::MINIMUM_NUM_UNITS_ON, "minimum_num_units_on"},
                         {HeuristicElement::GENERATION_POWER, "generation_power"},
                         {HeuristicElement::CLUSTER_MAX_GENERATION, "cluster_max_generation"},
                         {HeuristicElement::MIN_POWER_PER_UNIT, "min_power_per_unit"},
                         {HeuristicElement::MAX_POWER_PER_UNIT, "max_power_per_unit"},
                         {HeuristicElement::MINIMUM_GENERATION_POWER, "minimum_generation_power"},
                         {HeuristicElement::MIN_UP_DURATION, "min_up_duration"},
                         {HeuristicElement::MIN_DOWN_DURATION, "min_down_duration"}}};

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
    static constexpr std::array accurate = {NUM_UNITS_ON_OPT,
                                            NUM_UNITS_MAX,
                                            MIN_UP_DURATION,
                                            MIN_DOWN_DURATION};
    static constexpr std::array fast = {GENERATION_POWER,
                                        CLUSTER_MAX_GENERATION,
                                        MIN_POWER_PER_UNIT,
                                        MAX_POWER_PER_UNIT,
                                        MIN_UP_DURATION,
                                        MIN_DOWN_DURATION};
    return type == HeuristicType::ACCURATE ? std::span<const HeuristicElement>(accurate)
                                           : std::span<const HeuristicElement>(fast);
}

/// Mandatory outputs of each heuristic (fixed schema)
[[nodiscard]] inline std::span<const HeuristicElement> mandatoryOutputs(HeuristicType type) noexcept
{
    static constexpr std::array accurate = {HeuristicElement::MINIMUM_NUM_UNITS_ON};
    static constexpr std::array fast = {HeuristicElement::MINIMUM_GENERATION_POWER};
    return type == HeuristicType::ACCURATE ? std::span<const HeuristicElement>(accurate)
                                           : std::span<const HeuristicElement>(fast);
}

[[nodiscard]] inline HeuristicElementTimeDependency expectedTimeDependency(HeuristicElement element)
{
    using enum HeuristicElement;
    switch (element)
    {
    case MIN_UP_DURATION:
    case MIN_DOWN_DURATION:
    case MIN_POWER_PER_UNIT:
    case MAX_POWER_PER_UNIT:
        return HeuristicElementTimeDependency::CONSTANT;
    case NUM_UNITS_ON_OPT:
    case GENERATION_POWER:
    case MINIMUM_NUM_UNITS_ON:
    case MINIMUM_GENERATION_POWER:
        return HeuristicElementTimeDependency::TIME_DEPENDENT;
    case NUM_UNITS_MAX:
    case CLUSTER_MAX_GENERATION:
    default:
        return HeuristicElementTimeDependency::ANY;
    }
}

} // namespace Antares::ModelerStudy::SystemModel
