// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <filesystem>
#include <fstream>
#include <random>
#include <unit_test_utils.h>

#include <boost/test/unit_test.hpp>

#include <antares/solver/modeler/loadFiles/loadFiles.h>
#include <antares/study/system-model/system.h>

using namespace Antares::Solver;
using namespace Antares::Solver::LoadFiles;
using namespace Antares::ModelerStudy::SystemModel;

namespace
{
// A thermal model with constant and time-dependent parameters and variables, to bind the
// elements of both heuristics
const std::string thermalLibrary = R"(library:
  id: lib
  models:
    - id: thermal
      parameters:
        - id: p_min_unit
          time-dependent: false
          scenario-dependent: false
        - id: p_max_unit
          time-dependent: false
          scenario-dependent: false
        - id: d_min_up
          time-dependent: false
          scenario-dependent: false
        - id: d_min_down # may be time-dependent: checked on the component values
        - id: p_max_cluster
        - id: nb_units_max
      variables:
        - id: generation
          lower-bound: 0
        - id: nb_units_on
          lower-bound: 0
          upper-bound: nb_units_max
          variable-type: integer
        - id: invested
          time-dependent: false
          scenario-dependent: false
)";

const std::string fastHeuristic = R"(
      - id: fast
        inputs:
          - heuristic-element: generation_power
            id: generation
            type: variable-solution
          - heuristic-element: cluster_max_generation
            id: p_max_cluster
          - heuristic-element: min_power_per_unit
            id: p_min_unit
          - heuristic-element: max_power_per_unit
            id: p_max_unit
          - heuristic-element: min_up_duration
            id: d_min_up
          - heuristic-element: min_down_duration
            id: d_min_down
        outputs:
          - heuristic-element: minimum_generation_power
            id: generation
            type: variable-lower-bound)";

const std::string accurateHeuristic = R"(
      - id: accurate
        inputs:
          - heuristic-element: num_units_on_opt
            id: nb_units_on
            type: variable-solution
          - heuristic-element: num_units_max
            id: nb_units_on
            type: variable-upper-bound
          - heuristic-element: min_up_duration
            id: d_min_up
          - heuristic-element: min_down_duration
            id: d_min_down
        outputs:
          - heuristic-element: minimum_num_units_on
            id: nb_units_on
            type: variable-lower-bound)";

std::string optimConfig(const std::string& heuristics)
{
    return "models:\n  - id: lib.thermal\n    heuristics:" + heuristics + "\n";
}

struct HeuristicsFixture
{
    HeuristicsFixture()
    {
        std::random_device random;
        do
        {
            studyFolder = std::filesystem::temp_directory_path()
                          / ("antares-test-load-heuristics-" + std::to_string(random()));
        } while (!std::filesystem::create_directory(studyFolder));
    }

    ~HeuristicsFixture()
    {
        std::error_code error;
        std::filesystem::remove_all(studyFolder, error);
    }

    LoadedLibraries load(const std::string& optimConfigContent,
                         const std::string& library = thermalLibrary)
    {
        std::filesystem::create_directories(studyFolder / "input" / "model-libraries");
        write(studyFolder / "input" / "model-libraries" / "lib.yml", library);
        write(studyFolder / "input" / "optim-config.yml", optimConfigContent);
        return loadLibraries(studyFolder);
    }

    static void write(const std::filesystem::path& path, const std::string& content)
    {
        std::ofstream out(path, std::ofstream::trunc);
        out << content;
    }

    std::filesystem::path studyFolder;
};

/// The thermal model of the loaded libraries
const Model& thermalModel(const LoadedLibraries& loaded)
{
    BOOST_REQUIRE(!loaded.libraries.empty());
    return loaded.libraries[0].Models().at("thermal");
}

/// Replaces the first occurrence of `from` in `text` by `to`
std::string replace(std::string text, const std::string& from, const std::string& to)
{
    const auto position = text.find(from);
    BOOST_REQUIRE(position != std::string::npos);
    return text.replace(position, from.size(), to);
}

void checkLoadingFails(HeuristicsFixture& fixture,
                       const std::string& heuristics,
                       const std::string& expectedMessage)
{
    BOOST_CHECK_EXCEPTION(fixture.load(optimConfig(heuristics)),
                          std::exception,
                          containsMessage(expectedMessage));
}
} // namespace

BOOST_AUTO_TEST_SUITE(convert_heuristics)

BOOST_FIXTURE_TEST_CASE(both_heuristics_are_converted, HeuristicsFixture)
{
    const auto loaded = load(optimConfig(fastHeuristic + accurateHeuristic));

    const auto* fastPtr = thermalModel(loaded).heuristic(HeuristicType::FAST);
    BOOST_REQUIRE(fastPtr != nullptr);
    const auto& fast = std::get<FastHeuristic>(*fastPtr);
    BOOST_CHECK_EQUAL(fast.generationPower.binding.id, "generation");
    BOOST_CHECK(fast.generationPower.binding.source == ComponentValueSource::VARIABLE_SOLUTION);
    BOOST_CHECK_EQUAL(fast.minUpDuration.binding.id, "d_min_up");
    BOOST_CHECK(fast.minUpDuration.binding.source == ComponentValueSource::PARAMETER);
    BOOST_CHECK_EQUAL(fast.minimumGenerationPower.id, "generation");
    BOOST_CHECK(fast.minimumGenerationPower.target == HeuristicOutputTarget::VARIABLE_LOWER_BOUND);

    const auto* accuratePtr = thermalModel(loaded).heuristic(HeuristicType::ACCURATE);
    BOOST_REQUIRE(accuratePtr != nullptr);
    const auto& accurate = std::get<AccurateHeuristic>(*accuratePtr);
    BOOST_CHECK(accurate.numUnitsMax.binding.source == ComponentValueSource::VARIABLE_UPPER_BOUND);
    BOOST_CHECK_EQUAL(accurate.minimumNumUnitsOn.id, "nb_units_on");
    BOOST_CHECK(accurate.minimumNumUnitsOn.target == HeuristicOutputTarget::VARIABLE_LOWER_BOUND);
}

BOOST_FIXTURE_TEST_CASE(minimum_outputs_can_target_upper_bounds, HeuristicsFixture)
{
    const auto loaded = load(optimConfig(
      replace(fastHeuristic, "type: variable-lower-bound", "type: variable-upper-bound")
      + replace(accurateHeuristic, "type: variable-lower-bound", "type: variable-upper-bound")));
    const auto* fast = thermalModel(loaded).heuristic(HeuristicType::FAST);
    const auto* accurate = thermalModel(loaded).heuristic(HeuristicType::ACCURATE);
    BOOST_REQUIRE(fast);
    BOOST_REQUIRE(accurate);
    BOOST_CHECK(std::get<FastHeuristic>(*fast).minimumGenerationPower.target
                == HeuristicOutputTarget::VARIABLE_UPPER_BOUND);
    BOOST_CHECK(std::get<AccurateHeuristic>(*accurate).minimumNumUnitsOn.target
                == HeuristicOutputTarget::VARIABLE_UPPER_BOUND);
}

BOOST_FIXTURE_TEST_CASE(implicit_boolean_bounds_can_be_inputs, HeuristicsFixture)
{
    const auto library = replace(
      thermalLibrary,
      "lower-bound: 0\n          upper-bound: nb_units_max\n          variable-type: integer",
      "variable-type: boolean");
    BOOST_CHECK_NO_THROW(load(optimConfig(accurateHeuristic), library));
    BOOST_CHECK_NO_THROW(load(optimConfig(replace(accurateHeuristic,
                                                  "type: variable-upper-bound",
                                                  "type: variable-lower-bound")),
                              library));
}

BOOST_FIXTURE_TEST_CASE(variable_bounds_can_be_inputs, HeuristicsFixture)
{
    auto heuristic = replace(accurateHeuristic,
                             "type: variable-upper-bound",
                             "type: variable-lower-bound");
    const auto loaded = load(optimConfig(heuristic));
    const auto& accurate = std::get<AccurateHeuristic>(
      *thermalModel(loaded).heuristic(HeuristicType::ACCURATE));
    BOOST_CHECK(accurate.numUnitsMax.binding.source == ComponentValueSource::VARIABLE_LOWER_BOUND);
}

BOOST_FIXTURE_TEST_CASE(models_without_heuristics_are_ignored, HeuristicsFixture)
{
    const auto loaded = load(R"(models:
  - id: lib.thermal
    model-decomposition:
      variables:
        - id: generation
          location: subproblems
)");
    BOOST_CHECK(thermalModel(loaded).heuristic(HeuristicType::FAST) == nullptr);
    BOOST_CHECK(thermalModel(loaded).heuristic(HeuristicType::ACCURATE) == nullptr);
}

BOOST_FIXTURE_TEST_CASE(unknown_model, HeuristicsFixture)
{
    BOOST_CHECK_EXCEPTION(load("models:\n  - id: lib.unknown\n    heuristics:" + fastHeuristic),
                          std::exception,
                          containsMessage("No model 'lib.unknown' found"));
}

BOOST_FIXTURE_TEST_CASE(unknown_heuristic, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic, "- id: fast", "- id: medium"),
                      "heuristic 'medium': unknown heuristic (expected 'fast' or 'accurate')");
}

BOOST_FIXTURE_TEST_CASE(unknown_heuristic_element, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic, "cluster_max_generation", "unknown"),
                      "unknown heuristic element 'unknown'");
}

BOOST_FIXTURE_TEST_CASE(unknown_input_type, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic, "type: variable-solution", "type: variable"),
                      "unknown component value source 'variable'");
}

BOOST_FIXTURE_TEST_CASE(output_type_must_be_a_variable_bound, HeuristicsFixture)
{
    for (const std::string type: {"parameter", "variable-solution"})
    {
        checkLoadingFails(*this,
                          replace(fastHeuristic, "type: variable-lower-bound", "type: " + type),
                          "unknown heuristic output type '" + type + "'");
    }
}

BOOST_AUTO_TEST_CASE(unknown_heuristic_element_name)
{
    BOOST_CHECK_EQUAL(toString(static_cast<HeuristicElement>(99)), "unknown");
    BOOST_CHECK(!heuristicElementFromString("unknown").has_value());
}

BOOST_FIXTURE_TEST_CASE(malformed_model_id, HeuristicsFixture)
{
    // Missing dot, empty library id, empty model id
    for (const std::string id: {"single_model", ".thermal", "lib."})
    {
        BOOST_CHECK_EXCEPTION(load("models:\n  - id: " + id + "\n    heuristics:" + fastHeuristic),
                              std::exception,
                              containsMessage("Invalid model id '" + id
                                              + "' in optim-config.yml: expected "
                                                "libraryId.modelId"));
    }
}

BOOST_FIXTURE_TEST_CASE(heuristic_defined_twice, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      fastHeuristic + fastHeuristic,
                      "heuristic 'fast' is defined several times");
}

BOOST_FIXTURE_TEST_CASE(input_of_the_other_heuristic, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic, "cluster_max_generation", "num_units_max"),
                      "'num_units_max' is not an input of this heuristic");
}

BOOST_FIXTURE_TEST_CASE(input_defined_twice, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic, "cluster_max_generation", "min_power_per_unit"),
                      "input 'min_power_per_unit' is defined several times");
}

BOOST_FIXTURE_TEST_CASE(missing_input, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic,
                              R"(          - heuristic-element: cluster_max_generation
            id: p_max_cluster
)",
                              ""),
                      "missing input 'cluster_max_generation'");
}

BOOST_FIXTURE_TEST_CASE(output_of_the_other_heuristic, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic, "minimum_generation_power", "minimum_num_units_on"),
                      "'minimum_num_units_on' is not an output of this heuristic");
}

BOOST_FIXTURE_TEST_CASE(output_defined_twice, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      fastHeuristic + R"(
          - heuristic-element: minimum_generation_power
            id: generation
            type: variable-upper-bound)",
                      "output 'minimum_generation_power' is defined several times");
}

BOOST_FIXTURE_TEST_CASE(missing_output, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic,
                              R"(
        outputs:
          - heuristic-element: minimum_generation_power
            id: generation
            type: variable-lower-bound)",
                              ""),
                      "missing output 'minimum_generation_power'");
}

BOOST_FIXTURE_TEST_CASE(unknown_parameter, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic, "id: p_max_cluster", "id: unknown_param"),
                      "no parameter 'unknown_param' in the model");
}

BOOST_FIXTURE_TEST_CASE(unknown_variable, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic,
                              "id: generation\n            type: variable-solution",
                              "id: unknown_var\n            type: variable-solution"),
                      "no variable 'unknown_var' in the model");
}

BOOST_FIXTURE_TEST_CASE(constant_element_bound_to_a_time_dependent_variable, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic,
                              "id: d_min_up",
                              "id: generation\n            type: variable-solution"),
                      "'generation' must not be time-dependent");
}

BOOST_FIXTURE_TEST_CASE(time_dependent_element_bound_to_a_constant_variable, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic,
                              "id: generation\n            type: variable-solution",
                              "id: invested\n            type: variable-solution"),
                      "'invested' must be time-dependent");
}

BOOST_FIXTURE_TEST_CASE(time_dependent_element_bound_to_a_constant_parameter, HeuristicsFixture)
{
    checkLoadingFails(*this,
                      replace(fastHeuristic,
                              "id: generation\n            type: variable-solution",
                              "id: p_min_unit\n            type: parameter"),
                      "'p_min_unit' must be time-dependent");
}

BOOST_FIXTURE_TEST_CASE(free_element_accepts_a_constant_variable, HeuristicsFixture)
{
    const auto heuristic = replace(fastHeuristic,
                                   "id: p_max_cluster",
                                   "id: invested\n            type: variable-solution");
    const auto loaded = load(optimConfig(heuristic));
    const auto& fast = std::get<FastHeuristic>(
      *thermalModel(loaded).heuristic(HeuristicType::FAST));
    BOOST_CHECK_EQUAL(fast.clusterMaxGeneration.binding.id, "invested");
}

BOOST_FIXTURE_TEST_CASE(upper_bound_input_bound_to_an_unbounded_variable, HeuristicsFixture)
{
    // 'generation' has a lower bound but no upper bound: num_units_max would be infinite
    checkLoadingFails(*this,
                      replace(accurateHeuristic,
                              "id: nb_units_on\n            type: variable-upper-bound",
                              "id: generation\n            type: variable-upper-bound"),
                      "'generation' has no upper bound");
}

BOOST_FIXTURE_TEST_CASE(lower_bound_input_bound_to_an_unbounded_variable, HeuristicsFixture)
{
    // 'invested' has no lower bound
    checkLoadingFails(*this,
                      replace(fastHeuristic,
                              "id: p_max_cluster",
                              "id: invested\n            type: variable-lower-bound"),
                      "'invested' has no lower bound");
}

BOOST_FIXTURE_TEST_CASE(heuristic_element_bound_to_a_master_variable, HeuristicsFixture)
{
    BOOST_CHECK_EXCEPTION(load(R"(models:
  - id: lib.thermal
    model-decomposition:
      variables:
        - id: generation
          location: master
    heuristics:)" + fastHeuristic
                               + "\n"),
                          std::exception,
                          containsMessage("'generation' must be located in the subproblems"));
}

BOOST_FIXTURE_TEST_CASE(heuristic_element_bound_to_a_master_and_subproblems_variable,
                        HeuristicsFixture)
{
    BOOST_CHECK_NO_THROW(load(R"(models:
  - id: lib.thermal
    model-decomposition:
      variables:
        - id: generation
          location: master-and-subproblems
    heuristics:)" + fastHeuristic
                              + "\n"));
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(check_integer_strategies)

namespace
{
IntegerStrategy heuristic(HeuristicType type)
{
    return {.kind = IntegerStrategyKind::HEURISTIC, .heuristic = type};
}

struct IntegerStrategiesFixture: HeuristicsFixture
{
    /// Builds a modeler data with one thermal component
    ModelerData modelerData(IntegerStrategy strategy,
                            const std::string& optimConfigContent,
                            Antares::LinearProblem::VariabilityType minDownType = Antares::
                              LinearProblem::VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO)
    {
        auto loaded = load(optimConfigContent);
        ModelerData data;
        data.libraries = std::move(loaded.libraries);

        const auto* model = &data.libraries[0].Models().at("thermal");
        std::map<std::string, ParameterTypeAndValue> parameters;
        for (const auto& [id, parameter]: model->Parameters())
        {
            parameters[id] = {
              .id = id,
              .type = Antares::LinearProblem::VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO,
              .value = "1"};
        }
        parameters["d_min_down"].type = minDownType;
        std::vector<Component> components;
        components.push_back(ComponentBuilder()
                               .withId("G")
                               .withModel(model)
                               .withParameterValues(parameters)
                               .withIntegerStrategy(strategy)
                               .build());
        data.system = std::make_unique<System>(
          SystemBuilder().withId("system").withComponents(std::move(components)).build());
        return data;
    }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(exact_and_relaxed_components_need_no_heuristic, IntegerStrategiesFixture)
{
    const auto config = optimConfig(fastHeuristic);
    BOOST_CHECK_NO_THROW(checkIntegerStrategies(
      modelerData({.kind = IntegerStrategyKind::EXACT, .heuristic = std::nullopt}, config)));
    BOOST_CHECK_NO_THROW(checkIntegerStrategies(
      modelerData({.kind = IntegerStrategyKind::RELAXED, .heuristic = std::nullopt}, config)));
}

BOOST_AUTO_TEST_CASE(no_system_is_accepted)
{
    BOOST_CHECK_NO_THROW(checkIntegerStrategies(ModelerData{}));
}

BOOST_FIXTURE_TEST_CASE(declared_heuristic_is_accepted, IntegerStrategiesFixture)
{
    const auto data = modelerData(heuristic(HeuristicType::FAST), optimConfig(fastHeuristic));
    BOOST_CHECK_NO_THROW(checkIntegerStrategies(data));
    BOOST_CHECK(hasHeuristicComponents(data));
    BOOST_REQUIRE(data.system->Components()[0].heuristic() != nullptr);
    BOOST_CHECK(typeOf(*data.system->Components()[0].heuristic()) == HeuristicType::FAST);
}

BOOST_FIXTURE_TEST_CASE(heuristic_not_declared_for_the_model, IntegerStrategiesFixture)
{
    BOOST_CHECK_EXCEPTION(checkIntegerStrategies(modelerData(heuristic(HeuristicType::ACCURATE),
                                                             optimConfig(fastHeuristic))),
                          std::exception,
                          containsMessage("Component 'G': heuristic 'accurate' is not declared in "
                                          "optim-config.yml for model 'lib.thermal'"));
}

BOOST_FIXTURE_TEST_CASE(model_without_any_heuristic, IntegerStrategiesFixture)
{
    const auto data = modelerData(heuristic(HeuristicType::FAST),
                                  R"(models:
  - id: lib.thermal
    model-decomposition:
      variables: []
)");
    BOOST_CHECK(data.system->Components()[0].heuristic() == nullptr);
    BOOST_CHECK_EXCEPTION(checkIntegerStrategies(data),
                          std::exception,
                          containsMessage("heuristic 'fast' is not declared"));
}

BOOST_FIXTURE_TEST_CASE(heuristics_are_incompatible_with_benders, IntegerStrategiesFixture)
{
    auto data = modelerData(heuristic(HeuristicType::FAST), optimConfig(fastHeuristic));
    data.resolutionMode = ResolutionMode::BENDERS_DECOMPOSITION;
    BOOST_CHECK_EXCEPTION(checkIntegerStrategies(data),
                          std::exception,
                          containsMessage("integer strategy 'heuristic' is not compatible with "
                                          "the benders-decomposition resolution mode"));
}

BOOST_FIXTURE_TEST_CASE(constant_input_given_a_time_series, IntegerStrategiesFixture)
{
    const auto data = modelerData(heuristic(HeuristicType::FAST),
                                  optimConfig(fastHeuristic),
                                  Antares::LinearProblem::VariabilityType::VARYING_IN_TIME_ONLY);
    BOOST_CHECK_EXCEPTION(checkIntegerStrategies(data),
                          std::exception,
                          containsMessage("parameter 'd_min_down' is used as heuristic input "
                                          "'min_down_duration' and must not be time-dependent"));
}

BOOST_FIXTURE_TEST_CASE(time_dependent_input_given_a_scalar, IntegerStrategiesFixture)
{
    const auto fast = replace(fastHeuristic,
                              "id: generation\n            type: variable-solution",
                              "id: p_max_cluster");
    const auto accurate = replace(accurateHeuristic,
                                  "id: nb_units_on\n            type: variable-solution",
                                  "id: nb_units_max");
    BOOST_CHECK_EXCEPTION(checkIntegerStrategies(
                            modelerData(heuristic(HeuristicType::FAST), optimConfig(fast))),
                          std::exception,
                          containsMessage("parameter 'p_max_cluster' is used as heuristic input "
                                          "'generation_power' and must be time-dependent"));
    BOOST_CHECK_EXCEPTION(checkIntegerStrategies(
                            modelerData(heuristic(HeuristicType::ACCURATE), optimConfig(accurate))),
                          std::exception,
                          containsMessage("parameter 'nb_units_max' is used as heuristic input "
                                          "'num_units_on_opt' and must be time-dependent"));
}

BOOST_AUTO_TEST_SUITE_END()
