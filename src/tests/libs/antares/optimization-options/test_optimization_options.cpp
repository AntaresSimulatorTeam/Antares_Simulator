// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <type_traits>
#include <unit_test_utils.h>

#include <boost/test/unit_test.hpp>

#include <antares/optimization-options/options.h>
#include "antares/checks/checksOnLPsolver.h"
#include "antares/exception/LoadingError.hpp"

using namespace Antares;
using namespace Antares::Optimization;

struct CmdLineOptionsFixture
{
    CmdLineOptimOptions cmdLineOptions;
};

BOOST_FIXTURE_TEST_SUITE(OptimizationOptionsTests, CmdLineOptionsFixture)

BOOST_AUTO_TEST_CASE(default_QP_solver_is_sirius__no_exception_raised)
{
    BOOST_CHECK_NO_THROW(Check::checkSolverOptions(cmdLineOptions));
}

BOOST_AUTO_TEST_CASE(when_cmd_line_options_has_linear_solver_name_empty__exception_raised)
{
    cmdLineOptions.linearSolver.clear();
    BOOST_CHECK_THROW(Check::checkSolverOptions(cmdLineOptions), Error::InvalidSolver);
}

BOOST_AUTO_TEST_CASE(when_cmd_line_options_has_quadratic_solver_name_empty__exception_raised)
{
    cmdLineOptions.quadraticSolver.clear();
    BOOST_CHECK_THROW(Check::checkSolverOptions(cmdLineOptions), Error::InvalidSolver);
}

BOOST_AUTO_TEST_CASE(cmd_line_options_has_params_for_both_optims_and_for_optim_1__exception_raised)
{
    cmdLineOptions.linearSolverParameters = "some params for both optims";
    cmdLineOptions.lpSolverParamOptim1 = "some params for optim 1";
    BOOST_CHECK_THROW(Check::checkSolverOptions(cmdLineOptions),
                      Error::IncompatibleLinearSolverParameters);
}

BOOST_AUTO_TEST_CASE(cmd_line_options_asks_for_MILP_with_Sirius_solver__exception_raised)
{
    bool MILPrequired = true;
    cmdLineOptions.quadraticSolver = "scip";
    BOOST_CHECK_THROW(Check::checkSolverOptions(cmdLineOptions, MILPrequired),
                      Error::IncompatibleMILPOrtoolsSolver);
}

BOOST_AUTO_TEST_CASE(MILP_is_required_and_params_for_optim1_is_supplied__exception_raised)
{
    bool MILPrequired = true;
    cmdLineOptions.linearSolver = "scip"; // When MILP, linear solver cannot be Sirius (default)
    cmdLineOptions.quadraticSolver = "scip";
    cmdLineOptions.lpSolverParamOptim1 = "Some parameters for solver at optim 1";
    BOOST_CHECK_THROW(Check::checkSolverOptions(cmdLineOptions, MILPrequired),
                      Error::UseMILPsolverWithWrongOptions);
}

BOOST_AUTO_TEST_CASE(initializing_options_from_cmd_line_options)
{
    cmdLineOptions.quadraticSolver = "coin";
    cmdLineOptions.linearSolverParameters = "opt1 5";
    cmdLineOptions.quadraticSolverParameters = "threads: 7";
    cmdLineOptions.solverLogs = true;
    cmdLineOptions.useOptim1BasisInNextWeek = false;
    cmdLineOptions.useOptim1BasisInOptim2 = true;

    OptimizationOptions options;
    options.firstOptimOptions.solverName = "scip";
    options.quadraticOptimOptions.solverName = "xpress";
    options.firstOptimOptions.solverParameters = "opt2 52";
    options.quadraticOptimOptions.solverParameters.iteration_limit = 23;

    options.initializeWith(cmdLineOptions);

    BOOST_CHECK_EQUAL(options.firstOptimOptions.solverName, "sirius");
    BOOST_CHECK_EQUAL(options.quadraticOptimOptions.solverName, "coin");
    BOOST_CHECK_EQUAL(options.firstOptimOptions.solverParameters, "opt1 5");
    const auto& quadraticParameters = options.quadraticOptimOptions.solverParameters;
    BOOST_REQUIRE(quadraticParameters.threads);
    BOOST_CHECK_EQUAL(*quadraticParameters.threads, 7);
    BOOST_CHECK(!quadraticParameters.iteration_limit);
    BOOST_CHECK(options.firstOptimOptions.solverLogs);
    BOOST_CHECK(options.secondOptimOptions.solverLogs);
    BOOST_CHECK(options.quadraticOptimOptions.solverLogs);
    BOOST_CHECK(!options.firstOptimOptions.solverUsesBasis);
    BOOST_CHECK(options.firstOptimOptions.solverExportsBasis);
    BOOST_CHECK(options.secondOptimOptions.solverUsesBasis);
    BOOST_CHECK(!options.secondOptimOptions.solverExportsBasis);
}

BOOST_AUTO_TEST_CASE(reinitializing_clears_quadratic_parameters)
{
    OptimizationOptions options;
    cmdLineOptions.quadraticSolverParameters = "threads: 2 presolve: EMPHASIS_OFF";
    options.initializeWith(cmdLineOptions);
    BOOST_CHECK(options.quadraticOptimOptions.hasSolverParameters());

    cmdLineOptions.quadraticSolverParameters.clear();
    options.initializeWith(cmdLineOptions);
    BOOST_CHECK(!options.quadraticOptimOptions.hasSolverParameters());
}

BOOST_AUTO_TEST_CASE(invalid_quadratic_parameters_are_reported_during_initialization)
{
    OptimizationOptions options;
    cmdLineOptions.quadraticSolverParameters = "threads: invalid";
    BOOST_CHECK_EXCEPTION(options.initializeWith(cmdLineOptions),
                          std::invalid_argument,
                          containsMessage("Invalid quadratic solver parameters"));
}

BOOST_AUTO_TEST_CASE(explicit_default_output_is_not_reported_as_nondefault)
{
    OptimizationOptions options;
    cmdLineOptions.quadraticSolverParameters = "enable_output: false";
    options.initializeWith(cmdLineOptions);
    BOOST_CHECK(!options.quadraticOptimOptions.hasSolverParameters());

    cmdLineOptions.quadraticSolverParameters = " \t\n ";
    options.initializeWith(cmdLineOptions);
    BOOST_CHECK(!options.quadraticOptimOptions.hasSolverParameters());
}

BOOST_AUTO_TEST_CASE(explicit_optional_zero_is_reported_as_nondefault)
{
    OptimizationOptions options;
    cmdLineOptions.quadraticSolverParameters = "iteration_limit: 0";
    options.initializeWith(cmdLineOptions);
    BOOST_CHECK(options.quadraticOptimOptions.hasSolverParameters());
}

BOOST_AUTO_TEST_CASE(programmatic_parameters_are_reported_as_supplied)
{
    QuadraticOptimOptions options;
    BOOST_CHECK(!options.hasSolverParameters());
    options.solverParameters.threads = 2;
    BOOST_CHECK(options.hasSolverParameters());
}

BOOST_AUTO_TEST_SUITE_END()
