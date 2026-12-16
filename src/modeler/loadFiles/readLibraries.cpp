// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <algorithm>
#include <fmt/format.h>
#include <map>
#include <string>
#include <yaml-cpp/yaml.h>

#include <boost/algorithm/string.hpp>

#include <antares/io/file.h>
#include <antares/io/inputs/model-converter/modelConverter.h>
#include <antares/io/inputs/yml-model/parser.h>
#include <antares/logs/logs.h>
#include "antares/exception/InvalidArgumentError.hpp"
#include "antares/exception/LoadingError.hpp"
#include "antares/io/inputs/yml-optim-config/OptimConfig.h"
#include "antares/solver/modeler/loadFiles/loadFiles.h"
#include "antares/solver/modeler/loadFiles/readOptimConfig.h"

using namespace Antares::ModelerStudy;
using namespace Antares::IO::Inputs;
namespace fs = std::filesystem;

namespace Antares::Solver::LoadFiles
{
YmlModel::Library loadSingleLibrary(const fs::path& filePath)
{
    std::string libraryStr;
    try
    {
        libraryStr = IO::readFile(filePath);
    }
    catch (const std::runtime_error& e)
    {
        logs.error() << "Error while trying to read this library file: " << filePath;
        throw ErrorLoadingYaml(e.what());
    }

    try
    {
        auto lib = YmlModel::Parser::parse(libraryStr);
        lib.filename = filePath.string();
        return lib;
    }
    catch (const YAML::Exception& e)
    {
        auto&& err = markYamlError(e, filePath.string());
        throw Error::LoadingError(err);
    }
    catch (const Antares::IO::Inputs::InputError& e)
    {
        auto&& err = markInputError(e, filePath.string());
        throw Error::LoadingError(err);
    }
}

std::vector<SystemModel::Library> convertIntoSystemLibs(
  const std::vector<YmlModel::Library>& libs,
  const SystemModel::HeuristicsByModel& heuristicsByModel)
{
    std::vector<SystemModel::Library> libraries;
    for (const auto& lib: libs)
    {
        try
        {
            libraries.push_back(ModelConverter::convert(lib, heuristicsByModel));
        }
        catch (const std::runtime_error& e)
        {
            logs.error() << "Error while converting library : " << lib.id << ": " << e.what();
            throw ErrorLoadingYaml(e.what());
        }

        logs.info() << "Library loaded: " << libraries.back().Id();
    }
    return libraries;
}

std::vector<YmlModel::Library> loadLibrariesFromYaml(const fs::path& studyPath)
{
    std::vector<YmlModel::Library> yml_libs;
    const fs::path directoryPath = studyPath / "input" / "model-libraries";
    if (!fs::exists(directoryPath))
    {
        logs.info() << "Model library directory not found at " << directoryPath
                    << ", loading no libraries";
        return yml_libs;
    }

    for (const auto& entry: fs::directory_iterator(directoryPath))
    {
        if (entry.path().extension() != ".yml")
        {
            logs.info() << entry.path()
                        << " ignored, only files having the `.yml` extension are loaded";
            continue;
        }

        yml_libs.push_back(loadSingleLibrary(entry.path()));
    }
    return yml_libs;
}

/// Splits a model id of optim-config.yml at its first '.', as the model ids of system.yml
std::pair<std::string, std::string> splitModelId(const std::string& modelId)
{
    const auto pos = modelId.find('.');
    if (pos == std::string::npos || pos == 0 || pos + 1 == modelId.size())
    {
        throw Error::InvalidArgumentError("Invalid model id '" + modelId
                                          + "' in optim-config.yml: expected libraryId.modelId");
    }
    return {modelId.substr(0, pos), modelId.substr(pos + 1)};
}

YmlModel::Model& fetchModelInLibrairies(const Model& optimConfigModel,
                                        std::vector<YmlModel::Library>& ymlLibs)
{
    const auto [libId, modelId] = splitModelId(optimConfigModel.id);

    auto lib = std::ranges::find_if(ymlLibs, [&libId](const auto& l) { return l.id == libId; });
    if (lib == ymlLibs.end())
    {
        throw std::runtime_error("No library '" + libId + "' found.");
    }

    auto modelIt = std::ranges::find_if(lib->models,
                                        [&modelId](const auto& m) { return m.id == modelId; });
    if (modelIt == lib->models.end())
    {
        throw std::runtime_error("No model '" + libId + "." + modelId + "' found.");
    }

    return *modelIt;
}

template<class U, class V>
void update(std::vector<U>& out, const std::vector<V>& yml_in, const std::string& elementType)
{
    for (const auto& ymlOptCfg: yml_in)
    {
        auto predicate = [&ymlOptCfg](const auto& v) { return v.id == ymlOptCfg.id; };
        auto element = std::ranges::find_if(out, predicate);
        if (element == out.end())
        {
            throw std::runtime_error("No " + elementType + " '" + ymlOptCfg.id + "' found.");
        }
        element->location = ymlOptCfg.location;
    }
}

void updateSystemModel(YmlModel::Model& model, const Model& optimConfigModel)
{
    update(model.variables, optimConfigModel.variables, "variable");
    update(model.constraints, optimConfigModel.constraints, "constraint");
    update(model.objectives, optimConfigModel.objectives, "objective");
}

namespace
{
std::string normalizeOutOfBoundsProcessingMode(const std::string& mode)
{
    if (mode.empty() || mode == "cyclic")
    {
        return "cyclic";
    }
    if (mode == "drop")
    {
        return "drop";
    }
    throw Error::InvalidArgumentError(
      fmt::format("Invalid out-of-bounds processing mode in optim-config.yaml: {}", mode));
}

void updateConstraintOutOfBoundsProcessing(YmlModel::Model& model, const Model& optimConfigModel)
{
    for (const auto& ymlOptCfg: optimConfigModel.constraints_out_of_bounds_processing)
    {
        auto predicate = [&ymlOptCfg](const auto& v) { return v.id == ymlOptCfg.id; };
        auto element = std::ranges::find_if(model.constraints, predicate);
        if (element != model.constraints.end())
        {
            element->out_of_bounds_processing_mode = normalizeOutOfBoundsProcessingMode(
              ymlOptCfg.mode);
            continue;
        }

        auto bindingConstraint = std::ranges::find_if(model.binding_constraints, predicate);
        if (bindingConstraint != model.binding_constraints.end())
        {
            bindingConstraint->out_of_bounds_processing_mode = normalizeOutOfBoundsProcessingMode(
              ymlOptCfg.mode);
            continue;
        }

        throw Error::InvalidArgumentError("No constraint '" + ymlOptCfg.id + "' found.");
    }
}

Solver::ResolutionMode convertResolutionMode(std::string ymlMode)
{
    if (ymlMode == "benders-decomposition")
    {
        return Solver::ResolutionMode::BENDERS_DECOMPOSITION;
    }
    if (ymlMode == "sequential-subproblems" || ymlMode.empty())
    {
        return Solver::ResolutionMode::SEQUENTIAL_SUBPROBLEMS;
    }
    throw Error::InvalidArgumentError(
      fmt::format("Invalid resolution mode in optim-config.yaml: {}", ymlMode));
}

Solver::ScenarioScope convertScenarioScope(const OptimConfig& ymlOptimConfig)
{
    if (!ymlOptimConfig.scenario_scope.has_value())
    {
        return {};
    }
    const auto& ymlScope = ymlOptimConfig.scenario_scope.value();
    Solver::ScenarioScope scope;
    scope.include = ymlScope.include;
    scope.exclude = ymlScope.exclude;
    return scope;
}
} // namespace

namespace
{
SystemModel::HeuristicType convertHeuristicType(const std::string& id,
                                                const std::string& errorPrefix)
{
    if (id == "fast")
    {
        return SystemModel::HeuristicType::Fast;
    }
    if (id == "accurate")
    {
        return SystemModel::HeuristicType::Accurate;
    }
    throw Error::InvalidArgumentError(errorPrefix
                                      + "unknown heuristic (expected 'fast' or "
                                        "'accurate')");
}

SystemModel::HeuristicElement convertHeuristicElement(const std::string& name,
                                                      const std::string& errorPrefix)
{
    if (const auto element = SystemModel::heuristicElementFromString(name))
    {
        return *element;
    }
    throw Error::InvalidArgumentError(errorPrefix + "unknown heuristic element '" + name + "'");
}

SystemModel::HeuristicInputSource convertHeuristicInputSource(const std::string& type,
                                                              const std::string& errorPrefix)
{
    if (type == "parameter")
    {
        return SystemModel::HeuristicInputSource::Parameter;
    }
    if (type == "variable-solution")
    {
        return SystemModel::HeuristicInputSource::VariableSolution;
    }
    if (type == "variable-lower-bound")
    {
        return SystemModel::HeuristicInputSource::VariableLowerBound;
    }
    if (type == "variable-upper-bound")
    {
        return SystemModel::HeuristicInputSource::VariableUpperBound;
    }
    throw Error::InvalidArgumentError(errorPrefix + "unknown heuristic input type '" + type + "'");
}

SystemModel::HeuristicOutputTarget convertHeuristicOutputTarget(const std::string& type,
                                                                const std::string& errorPrefix)
{
    if (type == "variable-lower-bound")
    {
        return SystemModel::HeuristicOutputTarget::VariableLowerBound;
    }
    if (type == "variable-upper-bound")
    {
        return SystemModel::HeuristicOutputTarget::VariableUpperBound;
    }
    throw Error::InvalidArgumentError(errorPrefix + "unknown heuristic output type '" + type + "'");
}

const YmlModel::Model& findYmlModel(const std::string& fullModelId,
                                    const std::vector<YmlModel::Library>& libraries)
{
    const auto [libId, modelId] = splitModelId(fullModelId);
    for (const auto& lib: libraries)
    {
        if (lib.id != libId)
        {
            continue;
        }
        if (const auto it = std::ranges::find(lib.models, modelId, &YmlModel::Model::id);
            it != lib.models.end())
        {
            return *it;
        }
    }
    throw Error::InvalidArgumentError("No model '" + fullModelId + "' found.");
}

/// Checks that the model element bound to a heuristic element exists and has the expected time
/// dependency
void checkHeuristicElementBinding(const YmlModel::Model& model,
                                  const std::string& errorPrefix,
                                  SystemModel::HeuristicElement element,
                                  const std::string& id,
                                  bool isParameter)
{
    const auto prefix = errorPrefix + "'" + SystemModel::toString(element) + "': ";
    bool timeDependent = false;
    if (isParameter)
    {
        const auto it = std::ranges::find(model.parameters, id, &YmlModel::Parameter::id);
        if (it == model.parameters.end())
        {
            throw Error::InvalidArgumentError(prefix + "no parameter '" + id + "' in the model");
        }
        timeDependent = it->time_dependent;
    }
    else
    {
        const auto it = std::ranges::find(model.variables, id, &YmlModel::Variable::id);
        if (it == model.variables.end())
        {
            throw Error::InvalidArgumentError(prefix + "no variable '" + id + "' in the model");
        }
        // The heuristics read and bound variables of the subproblems
        if (!boost::iequals(it->location, "subproblems")
            && !boost::iequals(it->location, "master-and-subproblems"))
        {
            throw Error::InvalidArgumentError(prefix + "'" + id
                                              + "' must be located in the subproblems");
        }
        timeDependent = it->time_dependent;
    }

    switch (SystemModel::expectedTimeDependency(element))
    {
    case SystemModel::HeuristicElementTimeDependency::Constant:
        // Model parameters are time-dependent by default: the value given by each component is
        // checked when the system is loaded (see checkIntegerStrategies)
        if (timeDependent && !isParameter)
        {
            throw Error::InvalidArgumentError(prefix + "'" + id + "' must not be time-dependent");
        }
        break;
    case SystemModel::HeuristicElementTimeDependency::TimeDependent:
        if (!timeDependent)
        {
            throw Error::InvalidArgumentError(prefix + "'" + id + "' must be time-dependent");
        }
        break;
    case SystemModel::HeuristicElementTimeDependency::Any:
    default:
        break;
    }
}

/// Checks that a variable bound used as heuristic input is defined in the model (an undefined
/// bound is infinite)
void checkInputBoundIsDefined(const YmlModel::Model& model,
                              const std::string& errorPrefix,
                              SystemModel::HeuristicElement element,
                              const std::string& id,
                              SystemModel::HeuristicInputSource source)
{
    const bool isLower = source == SystemModel::HeuristicInputSource::VariableLowerBound;
    if (!isLower && source != SystemModel::HeuristicInputSource::VariableUpperBound)
    {
        return;
    }
    const auto it = std::ranges::find(model.variables, id, &YmlModel::Variable::id);
    const auto& bound = isLower ? it->lower_bound : it->upper_bound;
    if (bound.input_expr.empty())
    {
        throw Error::InvalidArgumentError(errorPrefix + "'" + SystemModel::toString(element)
                                          + "': '" + id + "' has no "
                                          + (isLower ? "lower" : "upper") + " bound");
    }
}

SystemModel::HeuristicDefinition convertHeuristic(const YmlOptimConfig::Heuristic& ymlHeuristic,
                                                  const YmlModel::Model& model,
                                                  const std::string& fullModelId)
{
    const auto errorPrefix = fmt::format("optim-config.yml: model '{}', heuristic '{}': ",
                                         fullModelId,
                                         ymlHeuristic.id);
    const auto type = convertHeuristicType(ymlHeuristic.id, errorPrefix);

    std::map<SystemModel::HeuristicElement, SystemModel::HeuristicInput> inputs;
    const auto expectedInputs = SystemModel::mandatoryInputs(type);
    for (const auto& ymlInput: ymlHeuristic.inputs)
    {
        const auto element = convertHeuristicElement(ymlInput.heuristic_element, errorPrefix);
        if (std::ranges::find(expectedInputs, element) == expectedInputs.end())
        {
            throw Error::InvalidArgumentError(errorPrefix + "'" + SystemModel::toString(element)
                                              + "' is not an input of this heuristic");
        }
        if (inputs.contains(element))
        {
            throw Error::InvalidArgumentError(errorPrefix + "input '"
                                              + SystemModel::toString(element)
                                              + "' is defined several times");
        }
        const auto source = convertHeuristicInputSource(ymlInput.type, errorPrefix);
        checkHeuristicElementBinding(model,
                                     errorPrefix,
                                     element,
                                     ymlInput.id,
                                     source == SystemModel::HeuristicInputSource::Parameter);
        checkInputBoundIsDefined(model, errorPrefix, element, ymlInput.id, source);
        inputs.try_emplace(element,
                           SystemModel::HeuristicInput{.element = element,
                                                       .id = ymlInput.id,
                                                       .source = source});
    }

    std::map<SystemModel::HeuristicElement, SystemModel::HeuristicOutput> outputs;
    const auto expectedOutputs = SystemModel::mandatoryOutputs(type);
    for (const auto& ymlOutput: ymlHeuristic.outputs)
    {
        const auto element = convertHeuristicElement(ymlOutput.heuristic_element, errorPrefix);
        if (std::ranges::find(expectedOutputs, element) == expectedOutputs.end())
        {
            throw Error::InvalidArgumentError(errorPrefix + "'" + SystemModel::toString(element)
                                              + "' is not an output of this heuristic");
        }
        if (outputs.contains(element))
        {
            throw Error::InvalidArgumentError(errorPrefix + "output '"
                                              + SystemModel::toString(element)
                                              + "' is defined several times");
        }
        checkHeuristicElementBinding(model, errorPrefix, element, ymlOutput.id, false);
        outputs.try_emplace(element,
                            SystemModel::HeuristicOutput{
                              .element = element,
                              .id = ymlOutput.id,
                              .target = convertHeuristicOutputTarget(ymlOutput.type, errorPrefix)});
    }

    for (const auto element: expectedInputs)
    {
        if (!inputs.contains(element))
        {
            throw Error::InvalidArgumentError(errorPrefix + "missing input '"
                                              + SystemModel::toString(element) + "'");
        }
    }
    for (const auto element: expectedOutputs)
    {
        if (!outputs.contains(element))
        {
            throw Error::InvalidArgumentError(errorPrefix + "missing output '"
                                              + SystemModel::toString(element) + "'");
        }
    }

    using enum SystemModel::HeuristicElement;
    if (type == SystemModel::HeuristicType::Fast)
    {
        return SystemModel::FastHeuristic{.generationPower = inputs.at(GenerationPower),
                                          .clusterMaxGeneration = inputs.at(ClusterMaxGeneration),
                                          .minPowerPerUnit = inputs.at(MinPowerPerUnit),
                                          .maxPowerPerUnit = inputs.at(MaxPowerPerUnit),
                                          .minUpDuration = inputs.at(MinUpDuration),
                                          .minDownDuration = inputs.at(MinDownDuration),
                                          .minimumGenerationPower = outputs.at(
                                            MinimumGenerationPower)};
    }
    return SystemModel::AccurateHeuristic{.numUnitsOnOpt = inputs.at(NumUnitsOnOpt),
                                          .numUnitsMax = inputs.at(NumUnitsMax),
                                          .minUpDuration = inputs.at(MinUpDuration),
                                          .minDownDuration = inputs.at(MinDownDuration),
                                          .minimumNumUnitsOn = outputs.at(MinimumNumUnitsOn)};
}

/// Converts the heuristics of optim-config.yml and checks them against the models they refer to
SystemModel::HeuristicsByModel convertHeuristics(const OptimConfig& ymlOptimConfig,
                                                 const std::vector<YmlModel::Library>& libraries)
{
    SystemModel::HeuristicsByModel heuristicsByModel;
    for (const auto& optimConfigModel: ymlOptimConfig.models)
    {
        if (optimConfigModel.heuristics.empty())
        {
            continue;
        }
        const auto& model = findYmlModel(optimConfigModel.id, libraries);
        auto& heuristics = heuristicsByModel[optimConfigModel.id];
        for (const auto& ymlHeuristic: optimConfigModel.heuristics)
        {
            auto heuristic = convertHeuristic(ymlHeuristic, model, optimConfigModel.id);
            if (std::ranges::any_of(heuristics,
                                    [&heuristic](const auto& other)
                                    { return typeOf(other) == typeOf(heuristic); }))
            {
                throw Error::InvalidArgumentError(
                  fmt::format("optim-config.yml: model '{}': heuristic '{}' is defined several "
                              "times",
                              optimConfigModel.id,
                              ymlHeuristic.id));
            }
            heuristics.push_back(std::move(heuristic));
        }
    }
    return heuristicsByModel;
}
} // namespace

void updateLibrariesWithOptimConfig(std::vector<YmlModel::Library>& ymlLibs,
                                    const OptimConfig& ymlOptimConfig)
{
    for (const auto& optimConfigModel: ymlOptimConfig.models)
    {
        auto& model = fetchModelInLibrairies(optimConfigModel, ymlLibs);
        updateSystemModel(model, optimConfigModel);
        updateConstraintOutOfBoundsProcessing(model, optimConfigModel);
    }
}

LoadedLibraries loadLibraries(const fs::path& studyPath)
{
    auto ymlLibraries = loadLibrariesFromYaml(studyPath);
    const auto ymlOptimConfig = loadOptimConfigFromYaml(studyPath);
    updateLibrariesWithOptimConfig(ymlLibraries, ymlOptimConfig);
    LoadedLibraries loadedLibraries;
    loadedLibraries.libraries = convertIntoSystemLibs(ymlLibraries,
                                                      convertHeuristics(ymlOptimConfig,
                                                                        ymlLibraries));
    loadedLibraries.resolutionMode = convertResolutionMode(ymlOptimConfig.resolution_mode);
    loadedLibraries.scenarioScope = convertScenarioScope(ymlOptimConfig);
    return loadedLibraries;
}
} // namespace Antares::Solver::LoadFiles
