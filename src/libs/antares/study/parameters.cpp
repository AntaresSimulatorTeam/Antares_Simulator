// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/study/parameters.h"

#include <algorithm>
#include <map>
#include <sstream> // std::stringstream
#include <string>

#include <boost/algorithm/string/case_conv.hpp>

#include <antares/exception/AssertionError.hpp>
#include <antares/exception/InvalidArgumentError.hpp>
#include <antares/inifile/inifile.h>
#include <antares/logs/logs.h>
#include <antares/utils/utils.h>
#include "antares/study/load-options.h"

namespace Antares::Data
{

static bool ConvertCStrToListTimeSeries(const std::string& value, unsigned int& v)
{
    v = 0;
    if (value.empty())
    {
        return true;
    }

    const std::string separators = " ,;\t\r\n";
    std::size_t begin = 0;
    while (begin <= value.size())
    {
        const std::size_t end = value.find_first_of(separators, begin);
        const std::string word = value.substr(begin,
                                              end == std::string::npos ? std::string::npos
                                                                       : end - begin);
        const std::string lower = Antares::stringToLower(word);
        if (lower == "load")
        {
            v |= timeSeriesLoad;
        }
        else if (lower == "reserves-need")
        {
            v |= timeSeriesReservesNeed;
        }
        else if (lower == "wind")
        {
            v |= timeSeriesWind;
        }
        else if (lower == "hydro")
        {
            v |= timeSeriesHydro;
        }
        else if (lower == "thermal")
        {
            v |= timeSeriesThermal;
        }
        else if (lower == "solar")
        {
            v |= timeSeriesSolar;
        }
        else if (lower == "renewables")
        {
            v |= timeSeriesRenewable;
        }
        else if (lower == "ntc")
        {
            v |= timeSeriesTransmissionCapacities;
        }

        if (end == std::string::npos)
        {
            break;
        }
        begin = end + 1;
    }
    return true;
}

/*!
** \brief Convert a text into a renewable generation modelling
*/
static bool ConvertStringToRenewableGenerationModelling(const std::string& text,
                                                        RenewableGenerationModelling& out)
{
    const std::string s = Antares::stringToLower(Antares::stringTrim(text));
    if (s == "aggregated")
    {
        out = rgAggregated;
        return true;
    }
    if (s == "clusters") // Using renewable clusters
    {
        out = rgClusters;
        return true;
    }

    logs.error() << "parameters: invalid renewable generation modelling. Got '" << text << "'";
    out = rgUnknown;

    return false;
}

static bool ConvertCStrToResultFormat(const std::string& text, ResultFormat& out)
{
    const std::string s = Antares::stringToLower(Antares::stringTrim(text));
    if (s == "txt-files")
    {
        out = legacyFilesDirectories;
        return true;
    }
    if (s == "zip")
    {
        out = zipArchive;
        return true;
    }
    if (s == "in-memory")
    {
        out = inMemory;
        return true;
    }

    logs.error() << "parameters:  invalid result format. Got '" << text << "'";
    out = legacyFilesDirectories;

    return false;
}

bool StringToSimulationMode(SimulationMode& mode, const std::string& text)
{
    if (text.empty())
    {
        return false;
    }
    if (text.size() == 1)
    {
        return false;
    }

    // Converting into lowercase
    const std::string lower = Antares::stringToLower(text);

    // Economy
    if (lower == "economy" || lower == "economic")
    {
        // The term `economic` was mis-used in previous versions of antares (<3.4)
        mode = SimulationMode::Economy;
        return true;
    }
    // Adequacy
    if (lower == "adequacy")
    {
        mode = SimulationMode::Adequacy;
        return true;
    }
    // Expansion
    if (lower == "expansion")
    {
        mode = SimulationMode::Expansion;
        return true;
    }
    return false;
}

const char* SimulationModeToCString(SimulationMode mode)
{
    switch (mode)
    {
    case SimulationMode::Economy:
        return "Economy";
    case SimulationMode::Adequacy:
        return "Adequacy";
    case SimulationMode::Expansion:
        return "Expansion";
    default:
        return "Unknown";
    }
}

bool StringToCompatibilityHydroPmax(Parameters::Compatibility::HydroPmax& mode,
                                    const std::string& text)
{
    if (text == "daily")
    {
        mode = Parameters::Compatibility::HydroPmax::Daily;
        return true;
    }
    if (text == "hourly")
    {
        mode = Parameters::Compatibility::HydroPmax::Hourly;
        return true;
    }
    return false;
}

bool StringToCompatibilityHydroRuleCurves(Parameters::Compatibility::HydroRuleCurves& mode,
                                          const std::string& text)
{
    if (text == "single")
    {
        mode = Parameters::Compatibility::HydroRuleCurves::Single;
        return true;
    }
    if (text == "scenarized")
    {
        mode = Parameters::Compatibility::HydroRuleCurves::Scenarized;
        return true;
    }
    return false;
}

bool Parameters::economy() const
{
    return mode == SimulationMode::Economy;
}

bool Parameters::adequacy() const
{
    return mode == SimulationMode::Adequacy;
}

bool Parameters::writeMonteCarloResults() const
{
    return outputSelection.shouldExportMonteCarloResults();
}

bool Parameters::writeSimulationTable() const
{
    return outputSelection.shouldExportSimulationTable();
}

void Parameters::resetSeeds()
{
    // Initialize all seeds
    // For retro-compatibility, the wind ts-generator should produce the
    // same results than before 3.8.
    // It must have the same seed than before
    auto increment = antaresSeedIncrement;
    auto s = antaresSeedDefaultValue;

    seed[seedTsGenWind] = s;
    // The same way for all others
    for (auto i = (unsigned int)seedTsGenLoad; i != seedMax; ++i)
    {
        seed[i] = (s += increment);
    }
}

void Parameters::resetPlayedYears(unsigned int nbOfYears)
{
    // Set the number of years
    nbYears = nbOfYears;

    // Reset the filter
    yearsFilter.resize(nbYears);
    std::fill(yearsFilter.begin(), yearsFilter.end(), true);
}

void Parameters::reset()
{
    // Mode
    mode = SimulationMode::Economy;

    // Reset output variables print info tool
    variablesPrintInfo.clear();
    variablePrintInfoCollector collector(&variablesPrintInfo);
    ThematicTrimmingVariableRegistry::populate(collector);
    thematicTrimming = false;

    resetPlayedYears(1);
    resetYearsWeigth();

    yearByYear = false;
    derated = false;
    useCustomScenario = false;
    userPlaylist = false;
    geographicTrimming = false;
    simulationDays.first = 0;
    simulationDays.end = 365;
    dayOfThe1stJanuary = monday;
    firstWeekday = monday;
    firstMonthInYear = january;
    leapYear = false;

    effectiveNbYears = 0;

    // TimeSeries
    nbTimeSeriesLoad = 1;
    nbTimeSeriesSolar = 1;
    nbTimeSeriesHydro = 1;
    nbTimeSeriesWind = 1;
    nbTimeSeriesThermal = 1;
    // Archive
    timeSeriesToArchive = 0; // None
    // Pre-Processor
    timeSeriesToGenerate = 0; // None
    // Import
    exportTimeSeriesInInput = 0; // None
    // Same selection
    interModal = 0; // None

    // timeseries numbers
    storeTimeseriesNumbers = false;
    synthesis = true;

    // Hydro heuristic policy
    hydroHeuristicPolicy.hhPolicy = hhpAccommodateRuleCurves;

    // Hydro pricing
    hydroPricing.hpMode = hpHeuristic;

    // Shedding strategies
    power.fluctuations = lssFreeModulations;
    shedding.policy = shpShavePeaks;

    unitCommitment.ucMode = ucHeuristicFast;
    nbCores.ncMode = ncAvg;
    renewableGeneration.rgModelling = rgAggregated;

    include.constraints = true;
    include.hurdleCosts = true;
    transmissionCapacities = GlobalTransmissionCapacities::localValuesForAllLinks;
    include.thermal.minStablePower = true;
    include.thermal.minUPTime = true;

    include.reserve.dayAhead = true;
    include.reserve.strategic = true;
    include.reserve.spinning = true;
    include.reserve.primary = true;
    simplexOptimizationRange = sorWeek;

    include.reserves = false;

    include.thermal_ramping = false;

    include.exportMPS = mpsExportStatus::NO_EXPORT;
    include.exportStructure = false;
    include.exportSolutions = false;
    namedProblems = false;

    include.unfeasibleProblemBehavior = UnfeasibleProblemBehavior::ERROR_MPS;

    timeSeriesAccuracyOnCorrelation = 0;

    activeRulesScenario.clear();

    hydroDebug = false;

    simulationTableStages.clear();
    simulationTableStagesStr.clear();

    resultFormat = legacyFilesDirectories;

    // Adequacy patch parameters
    adqPatchParams.reset();

    // Initialize all seeds
    resetSeeds();

    optOptions = Antares::Optimization::OptimizationOptions();
}

bool Parameters::isTSGeneratedByPrepro(const TimeSeriesType ts) const
{
    return (timeSeriesToGenerate & ts);
}

static bool SGDIntLoadFamily_General(Parameters& d,
                                     const std::string& key,
                                     const std::string& value,
                                     const std::string&)
{
    if (key == "active-rules-scenario")
    {
        d.activeRulesScenario = value;
        return true;
    }
    if (key == "custom-scenario")
    {
        d.useCustomScenario = Antares::stringToBool(value);
        return true;
    }

    if (key == "derated")
    {
        d.derated = Antares::stringToBool(value);
        return true;
    }

    if (key == "first-month-in-year")
    {
        return Date::StringToMonth(d.firstMonthInYear, value);
    }

    if (key == "first.weekday")
    {
        return Date::StringToDayOfTheWeek(d.firstWeekday, value);
    }

    if (key == "geographic-trimming")
    {
        d.geographicTrimming = Antares::stringToBool(value);
        return true;
    }

    if (key == "generate")
    {
        return ConvertCStrToListTimeSeries(value, d.timeSeriesToGenerate);
    }

    // Same time-series
    if (key == "inter-modal")
    {
        return ConvertCStrToListTimeSeries(value, d.interModal);
    }
    if (key == "improveunitsstartup")
    {
        return true;
    }

    if (key == "january.1st") // after 4.3
    {
        return Date::StringToDayOfTheWeek(d.dayOfThe1stJanuary, value);
    }

    if (key == "leapyear")
    {
        d.leapYear = Antares::stringToBool(value);
        return true;
    }

    if (key == "mode")
    {
        return StringToSimulationMode(d.mode, value);
    }

    if (key == "nbyears")
    {
        unsigned int y;
        if (Antares::stringToUint(value, y))
        {
            d.resetPlaylist(y);
            return true;
        }
        d.resetPlaylist(1);
        return false;
    }
    if (key == "nbtimeseriesload")
    {
        return Antares::stringToUint(value, d.nbTimeSeriesLoad);
    }
    if (key == "nbtimeserieshydro")
    {
        return Antares::stringToUint(value, d.nbTimeSeriesHydro);
    }
    if (key == "nbtimeserieswind")
    {
        return Antares::stringToUint(value, d.nbTimeSeriesWind);
    }
    if (key == "nbtimeseriesthermal")
    {
        return Antares::stringToUint(value, d.nbTimeSeriesThermal);
    }
    if (key == "nbtimeseriessolar")
    {
        return Antares::stringToUint(value, d.nbTimeSeriesSolar);
    }
    if (key == "nbtimeserieslinks")
    {
        // This data is among solver data, but is useless while running a simulation
        // Only by TS generator. We skip it here (otherwise, we get a reading error).
        return true;
    }

    if (key == "simulation.start")
    {
        return Antares::stringToUint(value, d.simulationDays.first);
    }
    if (key == "simulation.end")
    {
        return Antares::stringToUint(value, d.simulationDays.end);
    }

    if (key == "thematic-trimming")
    {
        d.thematicTrimming = Antares::stringToBool(value);
        return true;
    }

    if (key == "user-playlist")
    {
        d.userPlaylist = Antares::stringToBool(value);
        return true;
    }

    if (key == "year-by-year")
    {
        d.yearByYear = Antares::stringToBool(value);
        return true;
    }

    return false;
}

static bool SGDIntLoadFamily_Input(Parameters& d,
                                   const std::string& key,
                                   const std::string& value,
                                   const std::string&)
{
    if (key == "import")
    {
        return ConvertCStrToListTimeSeries(value, d.exportTimeSeriesInInput);
    }

    return false;
}

static bool SGDIntLoadFamily_Output(Parameters& d,
                                    const std::string& key,
                                    const std::string& value,
                                    const std::string&)
{
    if (key == "archives")
    {
        return ConvertCStrToListTimeSeries(value, d.timeSeriesToArchive);
    }
    if (key == "storenewset")
    {
        d.storeTimeseriesNumbers = Antares::stringToBool(value);
        return true;
    }
    if (key == "synthesis")
    {
        d.synthesis = Antares::stringToBool(value);
        return true;
    }
    if (key == "hydro-debug")
    {
        d.hydroDebug = Antares::stringToBool(value);
        return true;
    }
    if (key == "result-format")
    {
        return ConvertCStrToResultFormat(value, d.resultFormat);
    }
    if (key == "remix-storage-debug")
    {
        d.remixStorageDebug = Antares::stringToBool(value);
        return true;
    }
    if (key == "adequacy-patch-debug")
    {
        d.adqPatchDebug = Antares::stringToBool(value);
        return true;
    }
    if (key == "simulation-table-stages")
    {
        if (value.find_first_not_of(" \t") == std::string::npos)
        {
            // An empty value reads like "write no simulation table", but the
            // selection only ever removes stages from the full set -- there is
            // no way to spell "none" here. Reject it rather than let it be
            // taken for "every stage", which is what an absent key means.
            throw Error::InvalidArgumentError(
              "Invalid value for simulation-table-stages in generaldata.ini: empty "
              "(expected all, last, or a comma-separated list of stage names)");
        }
        // Kept raw: the stage names belong to the simulation-table library,
        // which sits above this one. Validated and resolved when the command
        // line is applied, so that both sources go through the same check.
        d.simulationTableStagesStr = value;
        return true;
    }
    return false;
}

static bool SGDIntLoadFamily_Optimization(Parameters& d,
                                          const std::string& key,
                                          const std::string& value,
                                          const std::string&)
{
    if (key == "include-constraints")
    {
        d.include.constraints = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-hurdlecosts")
    {
        d.include.hurdleCosts = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-loopflowfee") // backward compatibility
    {
        return true;
    }
    if (key == "include-tc-minstablepower")
    {
        d.include.thermal.minStablePower = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-tc-min-ud-time")
    {
        d.include.thermal.minUPTime = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-dayahead")
    {
        d.include.reserve.dayAhead = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-strategicreserve")
    {
        d.include.reserve.strategic = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-spinningreserve")
    {
        d.include.reserve.spinning = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-primaryreserve")
    {
        d.include.reserve.primary = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-reserves")
    {
        d.include.reserves = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-thermal-cluster-ramping")
    {
        d.include.thermal_ramping = Antares::stringToBool(value);
        return true;
    }

    if (key == "include-exportmps")
    {
        d.include.exportMPS = stringToMPSexportStatus(value);
        if (d.include.exportMPS == mpsExportStatus::UNKNOWN_EXPORT)
        {
            logs.error() << "Reading parameters : invalid MPS export status : " << value
                         << ". Reset to no MPS export.";
            return false;
        }
        return true;
    }

    if (key == "include-export-solutions")
    {
        d.include.exportSolutions = Antares::stringToBool(value);
        return true;
    }

    if (key == "include-exportstructure")
    {
        d.include.exportStructure = Antares::stringToBool(value);
        return true;
    }
    if (key == "include-unfeasible-problem-behavior")
    {
        bool result = true;
        const std::string& string = value;

        try
        {
            d.include.unfeasibleProblemBehavior = Enum::fromString<UnfeasibleProblemBehavior>(
              string);
        }
        catch (AssertionError& ex)
        {
            logs.error()
              << "Assertion error for unfeasible problem behavior from string conversion : "
              << ex.what();

            result = false;
            d.include.unfeasibleProblemBehavior = UnfeasibleProblemBehavior::ERROR_MPS;
            logs.error() << "parameters: invalid unfeasible problem behavior. Got '" << value
                         << "'. reset to " << Enum::toString(d.include.unfeasibleProblemBehavior);
        }
        return result;
    }

    if (key == "simplex-range")
    {
        d.simplexOptimizationRange = (value.find("day") == 0) ? sorDay : sorWeek;
        if (d.simplexOptimizationRange == sorDay)
        {
            logs.error()
              << "simplex-range = day is deprecated and will be removed from future versions";
        }
        return true;
    }

    if (key == "transmission-capacities")
    {
        return stringToGlobalTransmissionCapacities(value, d.transmissionCapacities);
    }

    if (key == "solver-logs")
    {
        d.optOptions.solverLogs = Antares::stringToBool(value);
        return true;
    }
    return false;
}

static bool SGDIntLoadFamily_AdqPatch(Parameters& d,
                                      const std::string& key,
                                      const std::string& value,
                                      const std::string&)
{
    return d.adqPatchParams.updateFromKeyValue(key, value);
}

static bool SGDIntLoadFamily_OtherPreferences(Parameters& d,
                                              const std::string& key,
                                              const std::string& value,
                                              const std::string&)
{
    if (key == "hydro-heuristic-policy")
    {
        auto hhpolicy = StringToHydroHeuristicPolicy(value);
        if (hhpolicy != hhpUnknown)
        {
            d.hydroHeuristicPolicy.hhPolicy = hhpolicy;
            return true;
        }
        logs.error() << "parameters: invalid hydro heuristic policy. Got '" << value
                     << "'. Reset to default accommodate rule curves.";
        d.hydroHeuristicPolicy.hhPolicy = hhpAccommodateRuleCurves;
        return false;
    }
    if (key == "hydro-pricing-mode")
    {
        auto hpricing = StringToHydroPricingMode(value);
        if (hpricing != hpUnknown)
        {
            d.hydroPricing.hpMode = hpricing;
            return true;
        }
        logs.error() << "parameters: invalid hydro pricing mode. Got '" << value
                     << "'. reset to fast mode";
        d.hydroPricing.hpMode = hpHeuristic;
        return false;
    }

    if (key == "number-of-cores-mode")
    {
        auto ncores = StringToNumberOfCoresMode(value);
        if (ncores != ncUnknown)
        {
            d.nbCores.ncMode = ncores;
            return true;
        }
        logs.error() << "parameters: invalid number of cores mode. Got '" << value
                     << "'. reset to fast mode";
        d.nbCores.ncMode = ncMin;
        return false;
    }

    if (key == "power-fluctuations")
    {
        auto fluctuations = StringToPowerFluctuations(value);
        if (fluctuations != lssUnknown)
        {
            d.power.fluctuations = fluctuations;
            return true;
        }
        logs.error() << "parameters: invalid power fluctuations. Got '" << value
                     << "'. reset to 'free modulations'";
        d.power.fluctuations = lssFreeModulations;
        return false;
    }

    if (key == "shedding-policy")
    {
        auto policy = StringToSheddingPolicy(value);
        if (policy != shpUnknown)
        {
            if (IsDeprecatedSheddingPolicy(value))
            {
                logs.warning() << "parameters: shedding policy '" << value
                               << "' is deprecated, use '" << Enum::toString(policy)
                               << "' instead";
            }
            d.shedding.policy = policy;
            return true;
        }
        logs.error() << "parameters: invalid shedding policy. Got '" << value << "'";
        return false;
    }
    if (key == "unit-commitment-mode") // after 5.0
    {
        auto ucommitment = StringToUnitCommitmentMode(value);
        if (ucommitment != ucUnknown)
        {
            d.unitCommitment.ucMode = ucommitment;
            return true;
        }
        logs.error() << "parameters: invalid unit commitment mode. Got '" << value
                     << "'. reset to fast mode";
        d.unitCommitment.ucMode = ucHeuristicFast;
        return false;
    }
    // Renewable generation modelling
    if (key == "renewable-generation-modelling")
    {
        return ConvertStringToRenewableGenerationModelling(value,
                                                           d.renewableGeneration.rgModelling);
    }

    if (key == "accurate-shave-peaks-include-short-term-storage")
    {
        logs.warning() << "parameters: '" << key
                       << "' is no longer supported and will be ignored: short-term storages are "
                          "always included in the hydro remix";
        return true;
    }

    return false;
}

static bool SGDIntLoadFamily_AdvancedParameters(Parameters& d,
                                                const std::string& key,
                                                const std::string& value,
                                                const std::string&)
{
    if (key == "accuracy-on-correlation")
    {
        return ConvertCStrToListTimeSeries(value, d.timeSeriesAccuracyOnCorrelation);
    }
    return false;
}

static bool SGDIntLoadFamily_Playlist(Parameters& d,
                                      const std::string& key,
                                      const std::string& value,
                                      const std::string&)
{
    if (key == "playlist_reset")
    {
        bool mode = Antares::stringToBool(value);
        if (mode)
        {
            for (unsigned int i = 0; i != d.nbYears; ++i)
            {
                d.yearsFilter[i] = true;
            }
        }
        else
        {
            for (unsigned int i = 0; i != d.nbYears; ++i)
            {
                d.yearsFilter[i] = false;
            }
        }
        return true;
    }
    if (key == "playlist_year +")
    {
        unsigned int y;
        if (Antares::stringToUint(value, y))
        {
            if (y < d.nbYears)
            {
                d.yearsFilter[y] = true;
            }
            return true;
        }
        return false;
    }
    if (key == "playlist_year -")
    {
        unsigned int y;
        if (Antares::stringToUint(value, y))
        {
            if (y < d.nbYears)
            {
                d.yearsFilter[y] = false;
            }
            return true;
        }
        return false;
    }

    if (key == "playlist_year_weight")
    {
        // Get year index and weight from  string

        // Use of yuni to split string
        std::vector<float> values;
        std::size_t begin = 0;
        while (begin < value.size())
        {
            const std::size_t end = value.find(',', begin);
            const std::string segment = value.substr(begin,
                                                     end == std::string::npos ? std::string::npos
                                                                              : end - begin);
            const std::string trimmed = Antares::stringTrim(segment);
            if (!trimmed.empty())
            {
                values.push_back(Antares::stringToFloat(trimmed));
            }
            if (end == std::string::npos)
            {
                break;
            }
            begin = end + 1;
        }

        if (values.size() == 2)
        {
            unsigned int y = (unsigned int)(values[0]);
            float weight = values[1];

            // Check values
            bool valid = true;
            if (y > d.nbYears)
            {
                valid = false;
                logs.error()
                  << "parameters: invalid MC year index for MC year weight definition. Got '" << y
                  << "'. Value not used";
            }

            if (weight < 0.f)
            {
                valid = false;
                logs.error() << "parameters: invalid MC year weight.Got '" << weight
                             << "'. Value not used";
            }

            if (valid)
            {
                d.setYearWeight(y, weight);
            }

            return true;
        }
        else
        {
            logs.error() << "parameters: invalid MC year index and weight definition. Must be "
                            "defined by [year],[weight] Got '"
                         << value << "'. Value not used";
            return false;
        }
    }
    return false;
}

static bool deprecatedVariable(std::string var)
{
    static const std::vector<std::string> STSGroups_legacy = {
      "psp_open_level",      "psp_closed_level",      "pondage_level",
      "battery_level",       "other1_level",          "other2_level",
      "other3_level",        "other4_level",          "other5_level",

      "psp_open_injection",  "psp_closed_injection",  "pondage_injection",
      "battery_injection",   "other1_injection",      "other2_injection",
      "other3_injection",    "other4_injection",      "other5_injection",

      "psp_open_withdrawal", "psp_closed_withdrawal", "pondage_withdrawal",
      "battery_withdrawal",  "other1_withdrawal",     "other2_withdrawal",
      "other3_withdrawal",   "other4_withdrawal",     "other5_withdrawal"};
    boost::to_lower(var);
    return std::ranges::find(STSGroups_legacy, var) != STSGroups_legacy.end();
}

static bool SGDIntLoadFamily_VariablesSelection(Parameters& d,
                                                const std::string& key,
                                                const std::string& value,
                                                const std::string& original)
{
    if (key == "selected_vars_reset")
    {
        bool printAllVariables = Antares::stringToBool(value);
        d.variablesPrintInfo.setAllPrintStatusesTo(printAllVariables);
        return true;
    }
    if (key == "select_var +" || key == "select_var -")
    {
        if (deprecatedVariable(value))
        {
            logs.warning() << "Output variable `" << original
                           << "` no longer exists and has been ignored";
            return true;
        }
        // Check if the read output variable exists
        if (not d.variablesPrintInfo.exists(value))
        {
            logs.warning() << "Output variable `" << original << "` does not exist";
            return false;
        }

        bool is_var_printed = (key == "select_var +");
        d.variablesPrintInfo.setPrintStatus(value, is_var_printed);
        return true;
    }
    return false;
}

static bool SGDIntLoadFamily_SeedsMersenneTwister(Parameters& d,
                                                  const std::string& key,
                                                  const std::string& value,
                                                  const std::string&)
{
    if (key.rfind("seed", 0) == 0) // seeds
    {
        if (key.size() > 5 && key[4] == '_')
        {
            // This block is kept for compatibility with very old studies
            if (key == "seed_load")
            {
                return Antares::stringToUint(value, d.seed[seedTsGenLoad]);
            }
            if (key == "seed_wind")
            {
                return Antares::stringToUint(value, d.seed[seedTsGenWind]);
            }
            if (key == "seed_hydro")
            {
                return Antares::stringToUint(value, d.seed[seedTsGenHydro]);
            }
            if (key == "seed_thermal")
            {
                return Antares::stringToUint(value, d.seed[seedTsGenThermal]);
            }
            if (key == "seed_solar")
            {
                return Antares::stringToUint(value, d.seed[seedTsGenSolar]);
            }
            if (key == "seed_timeseriesnumbers")
            {
                return Antares::stringToUint(value, d.seed[seedTimeseriesNumbers]);
            }
        }
        else
        {
            // Looking for the good seed
            // TODO This algorithm should be replaced with something more efficient
            for (unsigned int sd = 0; sd != (unsigned int)seedMax; ++sd)
            {
                if (SeedToID((SeedIndex)sd) == key)
                {
                    return Antares::stringToUint(value, d.seed[sd]);
                }
            }
            if (key == "seed-tsgen-links")
            {
                return true; // Useless for solver, belongs to TS generator
            }
        }
    }
    return false;
}

static bool SGDIntLoadFamily_Compatibility(Parameters& d,
                                           const std::string& key,
                                           const std::string& value,
                                           const std::string&)
{
    if (key == "hydro-pmax")
    {
        return StringToCompatibilityHydroPmax(d.compatibility.hydroPmax, value);
    }

    else if (key == "hydro-rule-curves")
    {
        return StringToCompatibilityHydroRuleCurves(d.compatibility.hydroRuleCurves, value);
    }

    return false;
}

static void logNotSupported(const std::string& key, const StudyVersion& version)
{
    logs.warning() << "In generaldata.ini, parameter `" << key
                   << "` is no longer supported since version " << version.toString()
                   << ", consider removing it " << "from the study";
}

static bool SGDIntLoadFamily_Legacy(Parameters& d,
                                    const std::string& key,
                                    const std::string& value,
                                    const std::string& rawvalue,
                                    const StudyVersion& version)
{
    // Comparisons kept for compatibility reasons

    // Ignored since 9.3 : intra-modal correlation no longer exists (load/wind/solar
    // time-series generation was removed), only "correlateddraws" (its former name) and
    // "intra-modal" itself are kept here so old studies don't fail to parse
    if (key == "correlateddraws" || key == "intra-modal")
    {
        std::string trimmed = Antares::stringTrim(rawvalue);
        if (!trimmed.empty())
        {
            logNotSupported(key, StudyVersion(9, 3));
        }
        return true;
    }
    // Scenario builder
    if (key == "custom-ts-numbers")
    {
        d.useCustomScenario = Antares::stringToBool(value);
        return true;
    }

    if (key == "filtering" && version < StudyVersion(7, 1))
    {
        d.geographicTrimming = Antares::stringToBool(value);
        return true;
    }

    // Custom set
    if (key == "customset")
    {
        return true; // value ignored
    }

    if (key == "shedding-strategy") // Was never used
    {
        return true;
    }

    if (key == "day-ahead-reserve-management") // ignored since 8.4
    {
        return true;
    }

    if (key == "link-type") // ignored since 8.5.2
    {
        return true;
    }

    if (key == "adequacy-block-size") // ignored since 8.5
    {
        return true;
    }

    // deprecated but needed for testing old studies
    if (key == "include-split-exported-mps")
    {
        return true;
    }

    if (key == "initial-reservoir-levels") // ignored since 9.2
    {
        if (value == "hot start")
        {
            logNotSupported(key, StudyVersion(9, 2));
        }
        return true;
    }

    if (key == "set-to-null-ntc-between-physical-out-for-first-step") // ignored since 9.2
    {
        if (value == "false")
        {
            logNotSupported(key, StudyVersion(9, 2));
        }
        return true;
    }

    if (key == "enable-first-step") // ignored since 9.2
    {
        if (value == "true")
        {
            logNotSupported(key, StudyVersion(9, 2));
        }
        return true;
    }

    // ignored since 9.3
    if (key == "refreshintervalload" || key == "refreshintervalhydro"
        || key == "refreshintervalwind" || key == "refreshintervalthermal"
        || key == "refreshintervalsolar")
    {
        logNotSupported(key, StudyVersion(9, 3));
        return true;
    }

    // ignored since 9.3
    if (key == "refreshtimeseries")
    {
        std::string trimmed = Antares::stringTrim(rawvalue);
        if (!trimmed.empty())
        {
            logNotSupported(key, StudyVersion(9, 3));
        }
        return true;
    }

    // was never used, metadata
    if (key == "horizon")
    {
        return true;
    }

    // ignored since the GUI is gone
    if (key == "readonly")
    {
        return true;
    }

    return false;
}

bool firstKeyLetterIsValid(const std::string& name)
{
    char firstLetter = name.empty() ? '\0' : name[0];
    return (firstLetter >= 'a' && firstLetter <= 'z');
}

bool Parameters::loadFromINI(const IniFile& ini, const StudyVersion& version)
{
    // Reset inner data
    reset();

    // A temporary buffer, used for the values in lowercase
    using Callback = bool (*)(
      Parameters&,         // [out] Parameter object to load the data into
      const std::string&,  // [in] Key, comes left to the '=' sign in the .ini file
      const std::string&,  // [in] Lowercase value, comes right to the '=' sign in the .ini file
      const std::string&); // [in] Raw value as writtent right to the '=' sign in the .ini file

    static const std::map<std::string, Callback> sectionAssociatedToKeysProcess = {
      {"general", &SGDIntLoadFamily_General},
      {"input", &SGDIntLoadFamily_Input},
      {"output", &SGDIntLoadFamily_Output},
      {"optimization", &SGDIntLoadFamily_Optimization},
      {"adequacy patch", &SGDIntLoadFamily_AdqPatch},
      {"other preferences", &SGDIntLoadFamily_OtherPreferences},
      {"advanced parameters", &SGDIntLoadFamily_AdvancedParameters},
      {"playlist", &SGDIntLoadFamily_Playlist},
      {"variables selection", &SGDIntLoadFamily_VariablesSelection},
      {"seeds - mersenne twister", &SGDIntLoadFamily_SeedsMersenneTwister},
      {"compatibility", &SGDIntLoadFamily_Compatibility}};

    Callback handleAllKeysInSection;
    // Foreach section on the ini file...
    for (auto* section = ini.firstSection; section; section = section->next)
    {
        std::string sectionName = section->name;
        sectionName = Antares::stringToLower(sectionName);
        try
        {
            handleAllKeysInSection = sectionAssociatedToKeysProcess.at(sectionName);
        }
        catch (const std::out_of_range&)
        {
            // Continue on error
            logs.error() << ini.filename() << ": '" << section->name << "': Unknown section name";
            continue;
        }

        // Foreach properties in the section
        for (const IniFile::Property* p = section->firstProperty; p; p = p->next)
        {
            if (p->key.empty())
            {
                continue;
            }
            if (!firstKeyLetterIsValid(p->key))
            {
                continue;
            }
            // We convert the key and the value into the lower case format
            std::string value = p->value;
            value = Antares::stringToLower(value);

            // Deal with the current property
            // Do not forget the variable `key` and `value` are identical to
            // `p->key` and `p->value` except they are already in the lower case format
            if (!handleAllKeysInSection(*this, p->key, value, p->value))
            {
                if (!SGDIntLoadFamily_Legacy(*this, p->key, value, p->value, version))
                {
                    // Continue on error
                    logs.error() << ini.filename() << ": '" << p->key << "': Unknown property";
                }
            }
        }
    }

    fixGenRefreshForNTC();

    // We currently always returns true to not block any loading process
    // Anyway we already have reported all problems
    return true;
}

void Parameters::fixGenRefreshForNTC()
{
    if ((timeSeriesTransmissionCapacities & timeSeriesToGenerate) != 0)
    {
        timeSeriesToGenerate &= ~timeSeriesTransmissionCapacities;
        logs.error() << "Time-series generation is not available for transmission capacities. It "
                        "will be automatically disabled.";
    }
    if ((timeSeriesTransmissionCapacities & interModal) != 0)
    {
        interModal &= ~timeSeriesTransmissionCapacities;
        logs.error() << "Inter-modal correlation is not available for transmission capacities. It "
                        "will be automatically disabled.";
    }
}

void Parameters::fixBadValues()
{
    if (derated)
    {
        // Force the number of years to 1
        resetPlayedYears(1);
        resetYearsWeigth();
    }

    if (!nbTimeSeriesLoad)
    {
        nbTimeSeriesLoad = 1;
    }
    if (!nbTimeSeriesThermal)
    {
        nbTimeSeriesThermal = 1;
    }
    if (!nbTimeSeriesHydro)
    {
        nbTimeSeriesHydro = 1;
    }
    if (!nbTimeSeriesWind)
    {
        nbTimeSeriesWind = 1;
    }
    if (!nbTimeSeriesSolar)
    {
        nbTimeSeriesSolar = 1;
    }

    if (simulationDays.first == 0)
    {
        simulationDays.first = 1;
    }
    else
    {
        simulationDays.first = std::clamp(simulationDays.first, 1u, 365u);
        --simulationDays.first; // value between 0 and 364 for edge cases
    }

    simulationDays.end = std::clamp(simulationDays.end, 1u, 365u);
}

void Parameters::validateOptions(const StudyLoadOptions& options)
{
    if (options.forceDerated)
    {
        derated = true;
    }
    // forcing value
    if (options.nbYears != 0)
    {
        if (options.nbYears > nbYears)
        {
            // The variable `yearsFilter` must be enlarged
            yearsFilter.resize(options.nbYears, false);
        }
        nbYears = options.nbYears;

        // Resize years weight (add or remove item)
        if (yearsWeight.size() != nbYears)
        {
            yearsWeight.resize(nbYears, 1.f);
        }
    }

    // Simulation mode
    // ... Enforcing simulation mode
    if (options.forceMode != SimulationMode::Unknown)
    {
        mode = options.forceMode;
        logs.info() << "  forcing the simulation mode " << SimulationModeToCString(mode);
    }
    else
    {
        logs.info() << "  simulation mode: " << SimulationModeToCString(mode);
    }
    // Specific action before launching a simulation
    prepareForSimulation(options);

    if (options.mpsToExport || options.namedProblems)
    {
        this->include.exportMPS = mpsExportStatus::EXPORT_BOTH_OPTIMS;
    }

    namedProblems = options.namedProblems;
}

void Parameters::resetYearsWeigth()
{
    yearsWeight.clear();
    yearsWeight.assign(nbYears, 1.f);
}

std::vector<float> Parameters::getYearsWeight() const
{
    std::vector<float> result;

    if (userPlaylist)
    {
        result = yearsWeight;
    }
    else
    {
        result.assign(nbYears, 1.f);
    }

    return result;
}

float Parameters::getYearsWeightSum() const
{
    float result = 0.f;

    if (userPlaylist)
    {
        // must take into account inactive years
        for (unsigned int i = 0; i < nbYears; ++i)
        {
            if (yearsFilter[i])
            {
                result += yearsWeight[i];
            }
        }

        // Check if value is 0.0 then return 1.0 to avoid division by 0
        if (result == 0.f)
        {
            result = 1.f;
        }
    }
    else
    {
        // if no user playlist, nbYears
        result = (float)nbYears;
    }

    return result;
}

void Parameters::setYearWeight(unsigned int year, float weight)
{
    assert(year < yearsWeight.size());
    yearsWeight[year] = weight;
}

void Parameters::prepareForSimulation(const StudyLoadOptions& options)
{
    // Simplex optimization range
    switch (simplexOptimizationRange)
    {
    case sorDay:
        logs.info() << "  simplex optimization range: day";
        break;
    case sorWeek:
        logs.info() << "  simplex optimization range: week";
        break;
    case sorUnknown:
        break;
    }

    if (derated && userPlaylist)
    {
        userPlaylist = false;
        logs.error() << "The user's playlist will be ignored";
    }
    if (derated && useCustomScenario)
    {
        useCustomScenario = false;
        logs.error() << "The custom build mode can not be used with the derated option";
    }
    if (useCustomScenario && activeRulesScenario.empty())
    {
        useCustomScenario = false;
        logs.error() << "The custom build mode will be ignored (no active ruleset)";
    }

    // If the user's playlist is disabled, the filter must be reset
    assert(!yearsFilter.empty() && "The array yearsFilter must be not be empty at this point");
    if (!userPlaylist)
    {
        std::fill(yearsFilter.begin(), yearsFilter.end(), true);
        effectiveNbYears = nbYears;
    }
    else
    {
        // calculating the effective number of years
        effectiveNbYears = 0;
        for (unsigned int i = 0; i < nbYears; ++i)
        {
            if (yearsFilter[i])
            {
                ++effectiveNbYears;
            }
        }
        switch (effectiveNbYears)
        {
        case 0:
            logs.fatal() << "User's playlist: at least one year must be selected";
            break;
        case 1:
            logs.info() << "  1 year in the user's playlist";
            break;
        default:
            logs.info() << "  " << effectiveNbYears << " years in the user's playlist";
        }

        // Add log in case of MC year weight different from 1.0
        std::vector<int> maximumWeightYearsList;
        int nbYearsDifferentFrom1 = 0;
        float maximumWeight = *std::max_element(yearsWeight.begin(), yearsWeight.end());
        for (unsigned int i = 0; i < yearsWeight.size(); i++)
        {
            float weight = yearsWeight[i];
            if (weight != 1.f)
            {
                nbYearsDifferentFrom1++;
                if (weight == maximumWeight)
                {
                    maximumWeightYearsList.push_back(i);
                }
            }
        }

        if (nbYearsDifferentFrom1 != 0)
        {
            logs.info() << "  " << nbYearsDifferentFrom1
                        << " years with weight !=1 in the user's playlist";

            // Transform maximum value years to string
            std::stringstream ss;
            copy(maximumWeightYearsList.begin(),
                 maximumWeightYearsList.end(),
                 std::ostream_iterator<int>(ss, ","));
            std::string s = ss.str();
            s = s.substr(0, s.length() - 1); // get rid of the trailing ,

            logs.info() << "  maximum weight " << maximumWeight << " for year(s) " << s;
        }
    }

    // Prepare output variables print info before the simulation (used to initialize output
    // variables)

    // Force enable/disable when cluster/aggragated production is enabled
    // This will be deprecated when support for aggragated production is dropped.
    switch (renewableGeneration()) // Warn the user about that.
    {
    case rgClusters:
        logs.info()
          << "Cluster renewables were chosen. Output will be disabled for aggregated modes.";
        break;
    case rgAggregated:
        logs.info()
          << "Aggregate renewables were chosen. Output will be disabled for renewable clusters.";
        break;
    case rgUnknown:
        logs.error() << "Generation should be either `clusters` or `aggregated`";
    }
    std::vector<std::string> excluded_vars;
    renewableGeneration.addExcludedVariables(excluded_vars);
    adqPatchParams.addExcludedVariables(excluded_vars);
    unitCommitment.addExcludedVariables(excluded_vars);
    if (!include.thermal_ramping)
    {
        for (const auto* rampingVariable: {"RAMP COST", "RAMP COST BY PLANT"})
        {
            if (variablesPrintInfo.exists(rampingVariable))
            {
                excluded_vars.emplace_back(rampingVariable);
            }
        }
    }

    variablesPrintInfo.prepareForSimulation(thematicTrimming, excluded_vars);

    switch (mode)
    {
    case SimulationMode::Economy:
    case SimulationMode::Adequacy:
    case SimulationMode::Expansion:
    {
        // The year-by-year mode might have been requested from the command line
        if (options.forceYearByYear)
        {
            yearByYear = true;
        }
        break;
    }
    case SimulationMode::Unknown:
    {
        // The mode year-by-year can not be enabled in adequacy
        yearByYear = false;
        break;
    }
    }

    if (interModal == timeSeriesLoad || interModal == timeSeriesSolar
        || interModal == timeSeriesWind || interModal == timeSeriesHydro
        || interModal == timeSeriesThermal || interModal == timeSeriesRenewable)
    {
        // Only one timeseries in interModal correlation, which is the same than nothing
        interModal = 0;
    }

    if (options.noTimeseriesImportIntoInput && timeSeriesToArchive != 0)
    {
        logs.info() << "  :: ignoring timeseries importation to input";
        exportTimeSeriesInInput = 0;
    }

    if (mode == SimulationMode::Expansion)
    {
        logs.info() << "  :: enabling expansion";
    }
    if (yearByYear)
    {
        logs.info() << "  :: enabling the 'year-by-year' mode";
    }
    if (derated)
    {
        logs.info() << "  :: enabling the 'derated' mode";
    }
    if (userPlaylist)
    {
        logs.info() << "  :: enabling the user playlist";
    }
    if (thematicTrimming)
    {
        logs.info() << "  :: enabling the user variable selection";
    }
    if (useCustomScenario)
    {
        logs.info() << "  :: enabling the custom build mode";
    }
    if (geographicTrimming)
    {
        logs.info() << "  :: enabling filtering by file";
    }

    if (!include.constraints)
    {
        logs.info() << "  :: ignoring binding constraints";
    }
    if (!include.reserve.dayAhead)
    {
        logs.info() << "  :: ignoring day ahead reserves";
    }
    if (!include.reserve.primary)
    {
        logs.info() << "  :: ignoring primary reserves";
    }
    if (!include.reserves)
    {
        logs.info() << "  :: ignoring reserves (new implementation / not related to "
                       "primary/strategic/spinning reserves)";
    }
    if (!include.reserve.strategic)
    {
        logs.info() << "  :: ignoring strategic reserves";
    }
    if (!include.reserve.spinning)
    {
        logs.info() << "  :: ignoring spinning reserves";
    }
    if (!include.thermal.minStablePower)
    {
        logs.info() << "  :: ignoring min stable power for thermal clusters";
    }
    if (!include.thermal.minUPTime)
    {
        logs.info() << "  :: ignoring min up/down time for thermal clusters";
    }
    if (include.exportMPS == mpsExportStatus::NO_EXPORT)
    {
        logs.info() << "  :: ignoring export mps";
    }
    if (!adqPatchParams.enabled)
    {
        logs.info() << "  :: ignoring adequacy patch";
    }
    if (!include.exportStructure)
    {
        logs.info() << "  :: ignoring export structure";
    }
    if (!include.hurdleCosts)
    {
        logs.info() << "  :: ignoring hurdle costs";
    }
    if (!include.exportSolutions)
    {
        logs.info() << "  :: ignoring solution export";
    }

    logs.info() << "  :: solver " << options.solverOptions.quadraticSolver
                << " is used for quadratic problem resolution";

    // indicated that Problems will be named
    if (namedProblems)
    {
        logs.info() << "  :: The problems will contain named variables and constraints";
    }
}

void Parameters::resetPlaylist(unsigned int nbOfYears)
{
    resetPlayedYears(nbOfYears);
    resetYearsWeigth();
}

bool Parameters::loadFromFile(const std::filesystem::path& filename, const StudyVersion& version)
{
    // Loading the INI file
    IniFile ini;
    if (ini.open(filename))
    {
        return loadFromINI(ini, version);
    }

    // Error otherwise
    reset();

    // Try to detect and to fix some common mistakes
    fixBadValues();
    return false;
}

void Parameters::RenewableGeneration::addExcludedVariables(std::vector<std::string>& out) const
{
    const static std::vector<std::string> agg = {"WIND", "SOLAR"};

    switch (rgModelling)
    {
    // Using `aggregated` renewable generation, exclude `renewable` variables
    case rgAggregated:
        out.push_back("RENEWABLE GEN.");
        break;
    // Using `renewable clusters` renewable generation, exclude `aggregated` variables
    case rgClusters:
        out.insert(out.end(), agg.begin(), agg.end());
        break;
    default:
        break;
    }
}

bool Parameters::haveToImport(int tsKind) const
{
    if (tsKind == timeSeriesThermal)
    {
        // Special case: some clusters might override the global parameter,
        // see Cluster::doWeGenerateTS
        return exportTimeSeriesInInput & tsKind;
    }
    return (exportTimeSeriesInInput & tsKind) && (timeSeriesToGenerate & tsKind);
}

RenewableGenerationModelling Parameters::RenewableGeneration::operator()() const
{
    return rgModelling;
}

void Parameters::RenewableGeneration::toAggregated()
{
    rgModelling = Antares::Data::rgAggregated;
}

void Parameters::RenewableGeneration::toClusters()
{
    rgModelling = Antares::Data::rgClusters;
}

bool Parameters::RenewableGeneration::isAggregated() const
{
    return rgModelling == Antares::Data::rgAggregated;
}

bool Parameters::RenewableGeneration::isClusters() const
{
    return rgModelling == Antares::Data::rgClusters;
}

// Some variables rely on dual values & marginal costs
void Parameters::UCMode::addExcludedVariables(std::vector<std::string>& out) const
{
    // These variables rely on dual values & marginal costs
    // these don't really make sense for MILP problems
    // TODO : solve a LP problem with fixed values for integer variables
    //        extract values for dual variables & marginal costs from LP problem
    const static std::vector<std::string> milpExclude = {{"MARG. COST"},
                                                         {"BC. MARG. COST"},
                                                         {"CONG. FEE (ALG.)"},
                                                         {"CONG. FEE (ABS.)"},
                                                         {"MRG. PRICE"},
                                                         {"STS Cashflow By Cluster"},
                                                         {"Profit by plant"}};

    if (ucMode == ucMILP)
    {
        out.insert(out.end(), milpExclude.begin(), milpExclude.end());
    }
}
} // namespace Antares::Data
