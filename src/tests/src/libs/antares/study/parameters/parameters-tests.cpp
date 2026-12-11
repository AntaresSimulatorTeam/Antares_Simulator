// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define BOOST_TEST_MODULE "test parameters"

#include <filesystem>
#include <fstream>
#include <iostream>

#include <boost/test/unit_test.hpp>

#include <antares/solver/variable/registerThematicTrimmingVariables.h>
#include <antares/study/study.h>

using namespace Antares;
using namespace Antares::Data;

IniFile validINI()
{
    std::stringstream s;
    s << R"([general]
            mode = Economy
            nbyears = 5
            simulation.start = 1
            simulation.end = 365
            january.1st = Monday
            first-month-in-year = january
            first.weekday = Monday
            leapyear = false
            year-by-year = false
            derated = false
            custom-scenario = false
            user-playlist = false
            thematic-trimming = false
            geographic-trimming = false
            generate = hydro, wind, thermal
            nbtimeseriesload = 1
            nbtimeserieshydro = 1
            nbtimeserieswind = 1
            nbtimeseriesthermal = 1
            nbtimeseriessolar = 1
            intra-modal =
            inter-modal =

            [input]
            import =

            [output]
            synthesis = false
            storenewset = false
            archives =
            result-format = txt-files

            [optimization]
            simplex-range = day
            transmission-capacities = local-values
            include-constraints = true
            include-hurdlecosts = true
            include-tc-minstablepower = true
            include-tc-min-ud-time = true
            include-dayahead = true
            include-strategicreserve = true
            include-spinningreserve = true
            include-primaryreserve = true
            include-exportmps = none
            include-exportstructure = false
            include-unfeasible-problem-behavior = error-verbose

            [adequacy patch]
            include-adq-patch = false
            set-to-null-ntc-from-physical-out-to-physical-in-for-first-step = true
            set-to-null-ntc-between-physical-out-for-first-step = true
            enable-first-step = true
            price-taking-order = DENS
            include-hurdle-cost-csr = false
            check-csr-cost-function = false
            threshold-initiate-curtailment-sharing-rule = 0.000000
            threshold-ens = 12.500000
            threshold-display-local-matching-rule-violations = 0.000000
            threshold-csr-variable-bounds-relaxation = 3

            [other preferences]
            hydro-heuristic-policy = accommodate rule curves
            hydro-pricing-mode = fast
            power-fluctuations = free modulations
            shedding-policy = accurate shave peaks
            unit-commitment-mode = fast
            number-of-cores-mode = medium
            renewable-generation-modelling = aggregated

            [advanced parameters]
            accuracy-on-correlation =

            [seeds - Mersenne Twister]
            seed-tsgen-wind = 5489
            seed-tsgen-load = 5489
            seed-tsgen-hydro = 5489
            seed-tsgen-thermal = 5489
            seed-tsgen-solar = 5489
            seed-tsnumbers = 5489
            seed-unsupplied-energy-costs = 6005489
            seed-spilled-energy-costs = 7005489
            seed-thermal-costs = 8005489
            seed-hydro-costs = 9005489
            seed-initial-reservoir-levels = 10005489

            [compatibility]
            hydro-pmax = hourly)";
    IniFile ini;
    ini.readStream(s);
    return ini;
}

IniFile invalidINI()
{
    std::stringstream s;
    s << R"([general]
            nbyears = abc
            custom-scenario = 27
            first.weekday = 21

            [other preferences]
            renewable-generation-modelling = abc)";
    IniFile ini;
    ini.readStream(s);
    return ini;
}

struct Fixture
{
    Fixture()
    {
        Antares::Solver::Variable::RegisterThematicTrimmingVariables();
    }

    Parameters p;
    StudyLoadOptions options;
    StudyVersion version = StudyVersion::latest();
};

// ==================
// Tests section
// ==================

BOOST_AUTO_TEST_SUITE(parameters_tests)

BOOST_FIXTURE_TEST_CASE(reset, Fixture)
{
    p.adqPatchParams.curtailmentSharing.thresholdEns = 20.0;
    p.reset();
    BOOST_CHECK_EQUAL(p.simulationDays.first, 0);
    BOOST_CHECK_EQUAL(p.nbTimeSeriesThermal, 1);
    BOOST_CHECK_EQUAL(p.synthesis, true);
    BOOST_CHECK_EQUAL(p.optOptions.firstOptimOptions.solverName, "sirius");
    BOOST_CHECK_EQUAL(p.optOptions.secondOptimOptions.solverName, "sirius");
    BOOST_CHECK_EQUAL(p.optOptions.quadraticOptimOptions.solverName, "sirius");
    BOOST_CHECK_EQUAL(p.adqPatchParams.curtailmentSharing.thresholdEns, 0.0);
}

BOOST_FIXTURE_TEST_CASE(output_selection_defaults_to_monte_carlo_results_only, Fixture)
{
    p.reset();

    BOOST_CHECK_EQUAL(p.outputSelection.value(), OutputSelection::MonteCarlo);
    BOOST_CHECK_EQUAL(p.writeMonteCarloResults(), true);
    BOOST_CHECK_EQUAL(p.writeSimulationTable(), false);
}

BOOST_FIXTURE_TEST_CASE(initializing_solvers_options_with_cmd_line_options, Fixture)
{
    options.solverOptions.linearSolver = "xpress";
    options.solverOptions.quadraticSolver = "scip";

    p.optOptions.initializeWith(options.solverOptions);

    BOOST_CHECK_EQUAL(p.optOptions.firstOptimOptions.solverName, "xpress");
    BOOST_CHECK_EQUAL(p.optOptions.secondOptimOptions.solverName, "xpress");
    BOOST_CHECK_EQUAL(p.optOptions.quadraticOptimOptions.solverName, "scip");
}

BOOST_FIXTURE_TEST_CASE(ramping_outputs_follow_global_flag, Fixture)
{
    p.reset();
    p.variablesPrintInfo.setPrintStatus("RAMP COST", true);
    p.variablesPrintInfo.setPrintStatus("RAMP COST BY PLANT", true);

    p.validateOptions(options);

    BOOST_CHECK_EQUAL(p.include.thermal_ramping, false);
    BOOST_CHECK_EQUAL(p.variablesPrintInfo.isPrinted("RAMP COST"), false);
    BOOST_CHECK_EQUAL(p.variablesPrintInfo.isPrinted("RAMP COST BY PLANT"), false);

    p.include.thermal_ramping = true;
    p.validateOptions(options);

    BOOST_CHECK_EQUAL(p.variablesPrintInfo.isPrinted("RAMP COST"), true);
    BOOST_CHECK_EQUAL(p.variablesPrintInfo.isPrinted("RAMP COST BY PLANT"), true);
}

BOOST_FIXTURE_TEST_CASE(loadValid, Fixture)
{
    p.loadFromINI(validINI(), version);
    p.validateOptions(options);
    p.fixBadValues();

    BOOST_CHECK_EQUAL(p.nbYears, 5);
    BOOST_CHECK_EQUAL(p.seed[seedTsGenThermal], 5489);
    BOOST_CHECK_EQUAL(p.include.reserve.dayAhead, true);
    // Deprecated "accurate shave peaks" is read as "shave peaks"
    BOOST_CHECK_EQUAL(p.shedding.policy, shpShavePeaks);
    BOOST_CHECK_EQUAL(p.adqPatchParams.curtailmentSharing.thresholdRun, 0.0);
    BOOST_CHECK_EQUAL(p.adqPatchParams.curtailmentSharing.thresholdEns, 12.5);
}

BOOST_AUTO_TEST_CASE(shedding_policy_from_string)
{
    BOOST_CHECK_EQUAL(StringToSheddingPolicy("none"), shpNone);
    BOOST_CHECK_EQUAL(StringToSheddingPolicy("shave peaks"), shpShavePeaks);
    BOOST_CHECK_EQUAL(StringToSheddingPolicy("Smooth Unsupplied Energy"),
                      shpSmoothUnsuppliedEnergy);
    BOOST_CHECK_EQUAL(StringToSheddingPolicy("accurate shave peaks"), shpShavePeaks);
    BOOST_CHECK_EQUAL(StringToSheddingPolicy("minimize duration"), shpNone);
    BOOST_CHECK_EQUAL(StringToSheddingPolicy("abc"), shpUnknown);

    BOOST_CHECK(IsDeprecatedSheddingPolicy("accurate shave peaks"));
    BOOST_CHECK(IsDeprecatedSheddingPolicy("minimize duration"));
    BOOST_CHECK(!IsDeprecatedSheddingPolicy("shave peaks"));
    BOOST_CHECK(!IsDeprecatedSheddingPolicy("none"));
}

BOOST_FIXTURE_TEST_CASE(default_shedding_policy_is_shave_peaks, Fixture)
{
    p.reset();
    BOOST_CHECK_EQUAL(p.shedding.policy, shpShavePeaks);
}

BOOST_FIXTURE_TEST_CASE(fixBadValue, Fixture)
{
    p.nbYears = 100;
    p.derated = true;
    p.nbTimeSeriesThermal = 0;

    p.fixBadValues();

    BOOST_CHECK_EQUAL(p.nbYears, 1);
    BOOST_CHECK_EQUAL(p.nbTimeSeriesThermal, 1);
}

BOOST_FIXTURE_TEST_CASE(invalidValues, Fixture)
{
    BOOST_CHECK(p.loadFromINI(invalidINI(), version));
    p.validateOptions(options);
    p.fixBadValues();

    BOOST_CHECK_EQUAL(p.nbYears, 1);
    BOOST_CHECK_EQUAL(p.useCustomScenario, 0);
    BOOST_CHECK_EQUAL(p.firstWeekday, 0);
    BOOST_CHECK_EQUAL(p.renewableGeneration(), rgUnknown);
}

BOOST_FIXTURE_TEST_CASE(hydroPmax, Fixture)
{
    BOOST_CHECK(p.compatibility.hydroPmax == Parameters::Compatibility::HydroPmax::Daily);

    BOOST_CHECK(p.loadFromINI(validINI(), version));
    p.validateOptions(options);
    p.fixBadValues();

    BOOST_CHECK(p.compatibility.hydroPmax == Parameters::Compatibility::HydroPmax::Hourly);

    BOOST_CHECK(StringToCompatibilityHydroPmax(p.compatibility.hydroPmax, "daily"));
    BOOST_CHECK(!StringToCompatibilityHydroPmax(p.compatibility.hydroPmax, ""));
    BOOST_CHECK(!StringToCompatibilityHydroPmax(p.compatibility.hydroPmax, "abc"));
}

BOOST_AUTO_TEST_CASE(missingEnsThresholdUsesDefault)
{
    std::stringstream stream;
    stream << "[adequacy patch]\nthreshold-initiate-curtailment-sharing-rule = 9.0\n";
    IniFile ini;
    ini.readStream(stream);

    Parameters parameters;
    parameters.loadFromINI(ini, StudyVersion::latest());

    BOOST_CHECK_EQUAL(parameters.adqPatchParams.curtailmentSharing.thresholdRun, 9.0);
    BOOST_CHECK_EQUAL(parameters.adqPatchParams.curtailmentSharing.thresholdEns, 0.0);
}

BOOST_AUTO_TEST_SUITE_END()
