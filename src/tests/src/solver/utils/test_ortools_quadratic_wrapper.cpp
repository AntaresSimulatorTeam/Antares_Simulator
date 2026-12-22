// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <cmath>
#include <iostream>
#include <ortools/math_opt/cpp/math_opt.h>
#include <pi_constantes_externes.h>
#include <sstream>
#include <unit_test_utils.h>

#include <boost/test/unit_test.hpp>

#include <antares/solver/optimisation/ortools_quadratic_wrapper.h>
#include "antares/optimization-options/extract_QP_params.h"

#include "spx_constantes_externes.h"

BOOST_AUTO_TEST_SUITE(QuadraticSolveArgumentsTests)

BOOST_AUTO_TEST_CASE(forwards_generic_and_solver_specific_parameters)
{
    using namespace operations_research::math_opt;
    Antares::Optimization::QuadraticOptimOptions options;
    options.solverParameters = Antares::Optimization::extractQPparams(
      "threads: 7 presolve: EMPHASIS_HIGH time_limit { seconds: 5 } "
      "pdlp { verbosity_level: 1 }");
    const auto args = makeArgsForAdequacyPatch(options);
    BOOST_CHECK_EQUAL(args.parameters.Proto().SerializeAsString(),
                      options.solverParameters.Proto().SerializeAsString());
    BOOST_REQUIRE(args.parameters.threads);
    BOOST_CHECK_EQUAL(*args.parameters.threads, 7);
    BOOST_CHECK(args.parameters.presolve == Emphasis::kHigh);
    BOOST_CHECK_EQUAL(args.parameters.Proto().time_limit().seconds(), 5);
    BOOST_CHECK_EQUAL(args.parameters.pdlp.verbosity_level(), 1);
}

BOOST_AUTO_TEST_CASE(either_solver_logs_or_enable_output_enables_output)
{
    Antares::Optimization::QuadraticOptimOptions options;
    BOOST_CHECK(!makeArgsForAdequacyPatch(options).parameters.enable_output);
    options.solverParameters.enable_output = true;
    BOOST_CHECK(makeArgsForAdequacyPatch(options).parameters.enable_output);
    options.solverLogs = true;
    BOOST_CHECK(makeArgsForAdequacyPatch(options).parameters.enable_output);
    options.solverParameters.enable_output = false;
    BOOST_CHECK(makeArgsForAdequacyPatch(options).parameters.enable_output);
}

BOOST_AUTO_TEST_CASE(empty_parameters_preserve_mathopt_defaults_and_logging)
{
    Antares::Optimization::QuadraticOptimOptions options;
    operations_research::math_opt::SolveParameters expected;
    BOOST_CHECK_EQUAL(makeArgsForAdequacyPatch(options).parameters.Proto().SerializeAsString(),
                      expected.Proto().SerializeAsString());
    options.solverLogs = true;
    expected.enable_output = true;
    BOOST_CHECK_EQUAL(makeArgsForAdequacyPatch(options).parameters.Proto().SerializeAsString(),
                      expected.Proto().SerializeAsString());
}

BOOST_AUTO_TEST_CASE(flow_recalculation_warns_and_ignores_parameters_without_solver_logging)
{
    Antares::UnitTests::CaptureAntaresLogs logs;
    Antares::Optimization::QuadraticOptimOptions options;
    options.solverParameters = Antares::Optimization::extractQPparams("threads: 2");
    const auto args = makeArgsForFlowsRecalculation(options);
    operations_research::math_opt::SolveParameters expected;
    BOOST_CHECK_EQUAL(args.parameters.Proto().SerializeAsString(),
                      expected.Proto().SerializeAsString());
    BOOST_CHECK_EQUAL(logs.getWarnings().size(), 1);
}

BOOST_AUTO_TEST_CASE(flow_recalculation_does_not_warn_for_default_parameters)
{
    Antares::UnitTests::CaptureAntaresLogs logs;
    Antares::Optimization::CmdLineOptimOptions cmdLineOptions;
    cmdLineOptions.quadraticSolverParameters = "enable_output: false";
    Antares::Optimization::OptimizationOptions options;
    options.initializeWith(cmdLineOptions);
    makeArgsForFlowsRecalculation(options.quadraticOptimOptions);
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_CASE(flow_recalculation_logging_alone_does_not_warn)
{
    Antares::UnitTests::CaptureAntaresLogs logs;
    Antares::Optimization::QuadraticOptimOptions options;
    options.solverLogs = true;
    const auto args = makeArgsForFlowsRecalculation(options);
    BOOST_CHECK(args.parameters.enable_output);
    BOOST_CHECK(logs.getWarnings().empty());
}

BOOST_AUTO_TEST_SUITE_END()

static double tolerance = 1e-5;

struct QpFixture
{
    QpFixture()
    {
        // We only support PDLP solver for now
        options.solverName = "pdlp";
        // Init empty problem
        problemeAResoudre.NombreDeVariables = 0;
        problemeAResoudre.NombreDeContraintes = 0;
        problemeAResoudre.IncrementDAllocationMatriceDesContraintes = 0;
        problemeAResoudre.NombreDeTermesDansLaMatriceDesContraintes = 0;
        problemeAResoudre.ExistenceDUneSolution = NON_PI;
    }

    PROBLEME_ANTARES_A_RESOUDRE problemeAResoudre;
    std::vector<double> primals;
    std::vector<double> duals;
    std::vector<double> reducedCosts;
    Antares::Optimization::QuadraticOptimOptions options;

    void prepareProblem()
    {
        problemeAResoudre.X.resize(problemeAResoudre.NombreDeVariables);
        primals.resize(problemeAResoudre.NombreDeVariables);
        problemeAResoudre.CoutsMarginauxDesContraintes.resize(
          problemeAResoudre.NombreDeContraintes);
        duals.resize(problemeAResoudre.NombreDeContraintes);
        problemeAResoudre.CoutsReduits.resize(problemeAResoudre.NombreDeVariables);
        reducedCosts.resize(problemeAResoudre.NombreDeVariables);
        for (int i = 0; i < problemeAResoudre.NombreDeVariables; ++i)
        {
            problemeAResoudre.AdresseOuPlacerLaValeurDesVariablesOptimisees.emplace_back(
              &primals[i]);
            problemeAResoudre.AdresseOuPlacerLaValeurDesCoutsReduits.emplace_back(&reducedCosts[i]);
        }
        for (int i = 0; i < problemeAResoudre.NombreDeContraintes; ++i)
        {
            problemeAResoudre.AdresseOuPlacerLaValeurDesCoutsMarginaux.emplace_back(&duals[i]);
        }
    }

    void solve()
    {
        prepareProblem();
        SolveQuadraticProblemWithOrtools(options,
                                         &problemeAResoudre,
                                         makeArgsForAdequacyPatch(options));
    }

    void addVar(const std::string& name, double lb, double ub, double linObj, double quadObj)
    {
        ++problemeAResoudre.NombreDeVariables;
        problemeAResoudre.NomDesVariables.emplace_back(name);
        problemeAResoudre.VariablesEntieres.emplace_back(false);
        problemeAResoudre.Xmin.emplace_back(lb);
        problemeAResoudre.Xmax.emplace_back(ub);
        problemeAResoudre.CoutQuadratique.emplace_back(quadObj);
        problemeAResoudre.CoutLineaire.emplace_back(linObj);
        int type = VARIABLE_NON_BORNEE;
        if (std::isfinite(lb) && std::isfinite(ub))
        {
            type = ub - lb < 1e-3 ? VARIABLE_FIXE : VARIABLE_BORNEE_DES_DEUX_COTES;
        }
        else if (std::isfinite(lb))
        {
            type = VARIABLE_BORNEE_INFERIEUREMENT;
        }
        else if (std::isfinite(ub))
        {
            type = VARIABLE_BORNEE_SUPERIEUREMENT;
        }
        problemeAResoudre.TypeDeVariable.emplace_back(type);
    }

    void addConstr(const std::string& name,
                   double lb,
                   double ub,
                   const std::vector<int>& vars,
                   const std::vector<double>& coefs)
    {
        ++problemeAResoudre.NombreDeContraintes;
        problemeAResoudre.NomDesContraintes.emplace_back(name);
        std::string sens;
        if (lb == ub)
        {
            problemeAResoudre.Sens += "=";
            problemeAResoudre.SecondMembre.emplace_back(lb);
        }
        else if (std::isinf(lb))
        {
            problemeAResoudre.Sens += "<";
            problemeAResoudre.SecondMembre.emplace_back(ub);
        }
        else if (std::isinf(ub))
        {
            problemeAResoudre.Sens += ">";
            problemeAResoudre.SecondMembre.emplace_back(lb);
        }
        else
        {
            throw std::invalid_argument(
              "Constraint lb and ub must be equal, or one of them infinite");
        }
        int iStart = problemeAResoudre.CoefficientsDeLaMatriceDesContraintes.size();
        problemeAResoudre.IndicesDebutDeLigne.emplace_back(iStart);
        problemeAResoudre.NombreDeTermesDesLignes.emplace_back(coefs.size());

        problemeAResoudre.IndicesColonnes.resize(coefs.size() + iStart);
        problemeAResoudre.CoefficientsDeLaMatriceDesContraintes.resize(coefs.size() + iStart);
        for (unsigned i = 0; i < coefs.size(); ++i)
        {
            problemeAResoudre.IndicesColonnes[iStart + i] = vars[i];
            problemeAResoudre.CoefficientsDeLaMatriceDesContraintes[iStart + i] = coefs[i];
        }
    }

    void checkPrimalSolution(const std::vector<double>& expected)
    {
        BOOST_TEST(problemeAResoudre.X == expected,
                   boost::test_tools::tolerance(tolerance)
                     << "comparison failed" << boost::test_tools::per_element());
        BOOST_TEST(primals == expected,
                   boost::test_tools::tolerance(tolerance)
                     << "comparison failed" << boost::test_tools::per_element());
    }

    void checkDualSolution(const std::vector<double>& expected)
    {
        BOOST_TEST(problemeAResoudre.CoutsMarginauxDesContraintes == expected,
                   boost::test_tools::tolerance(tolerance)
                     << "comparison failed" << boost::test_tools::per_element());
        BOOST_TEST(duals == expected,
                   boost::test_tools::tolerance(tolerance)
                     << "comparison failed" << boost::test_tools::per_element());
    }

    void checkReducedCosts(const std::vector<double>& expected)
    {
        BOOST_TEST(problemeAResoudre.CoutsReduits == expected,
                   boost::test_tools::tolerance(tolerance)
                     << "comparison failed" << boost::test_tools::per_element());
        BOOST_TEST(reducedCosts == expected,
                   boost::test_tools::tolerance(tolerance)
                     << "comparison failed" << boost::test_tools::per_element());
    }

    void checkAllNan(const std::vector<double>& actual)
    {
        for (unsigned i = 0; i < actual.size(); ++i)
        {
            BOOST_TEST(std::isnan(actual[i]));
        }
    }
};

BOOST_FIXTURE_TEST_SUITE(tests_on_ortools_quadratic_wrapper, QpFixture)

BOOST_AUTO_TEST_CASE(simple_qp_one_var)
{
    // minimize(x * x - 0.5 * x)
    // such that 0 <= x <= 1
    // expected optimal value of x : 0.25
    addVar("x", 0, 1, -0.5, 1);
    solve();
    BOOST_CHECK_EQUAL(OUI_PI, problemeAResoudre.ExistenceDUneSolution);
    checkPrimalSolution({0.25});
    checkDualSolution({});
    checkReducedCosts({0});
}

BOOST_AUTO_TEST_CASE(simple_qp_with_text_proto_parameters)
{
    options.solverParameters = Antares::Optimization::extractQPparams("threads: 1");
    addVar("x", 0, 1, -0.5, 1);
    solve();
    BOOST_CHECK_EQUAL(OUI_PI, problemeAResoudre.ExistenceDUneSolution);
    checkPrimalSolution({0.25});
}

BOOST_AUTO_TEST_CASE(oversized_constraint_result_buffers)
{
    addVar("x", 0, 1, -0.5, 1);
    addConstr("c1", 0.5, std::numeric_limits<double>::infinity(), {0}, {1});
    prepareProblem();

    // CSR allocates an upper bound, then skips binding constraints outside the perimeter.
    double unusedDual = 42;
    problemeAResoudre.CoutsMarginauxDesContraintes.resize(3, 42);
    problemeAResoudre.AdresseOuPlacerLaValeurDesCoutsMarginaux.push_back(&unusedDual);
    problemeAResoudre.AdresseOuPlacerLaValeurDesCoutsMarginaux.push_back(nullptr);

    SolveQuadraticProblemWithOrtools(options,
                                     &problemeAResoudre,
                                     makeArgsForAdequacyPatch(options));

    BOOST_REQUIRE_EQUAL(OUI_PI, problemeAResoudre.ExistenceDUneSolution);
    checkPrimalSolution({0.5});
    checkReducedCosts({0});
    const std::vector<double> expectedDuals{0.5, 42, 42};
    BOOST_TEST(problemeAResoudre.CoutsMarginauxDesContraintes == expectedDuals,
               boost::test_tools::tolerance(tolerance) << boost::test_tools::per_element());
    BOOST_TEST(duals[0] == 0.5, boost::test_tools::tolerance(tolerance));
    BOOST_CHECK_EQUAL(unusedDual, 42);
}

BOOST_AUTO_TEST_CASE(oversized_variable_result_buffers)
{
    addVar("x", 0, 1, -0.5, 1);
    prepareProblem();

    double unusedPrimal = 42;
    double unusedReducedCost = 42;
    problemeAResoudre.X.resize(2, 42);
    problemeAResoudre.CoutsReduits.resize(2, 42);
    problemeAResoudre.AdresseOuPlacerLaValeurDesVariablesOptimisees.push_back(&unusedPrimal);
    problemeAResoudre.AdresseOuPlacerLaValeurDesCoutsReduits.push_back(&unusedReducedCost);

    SolveQuadraticProblemWithOrtools(options,
                                     &problemeAResoudre,
                                     makeArgsForAdequacyPatch(options));

    BOOST_REQUIRE_EQUAL(OUI_PI, problemeAResoudre.ExistenceDUneSolution);
    const std::vector<double> expectedPrimals{0.25, 42};
    const std::vector<double> expectedReducedCosts{0, 42};
    BOOST_TEST(problemeAResoudre.X == expectedPrimals,
               boost::test_tools::tolerance(tolerance) << boost::test_tools::per_element());
    BOOST_TEST(problemeAResoudre.CoutsReduits == expectedReducedCosts,
               boost::test_tools::tolerance(tolerance) << boost::test_tools::per_element());
    BOOST_TEST(primals[0] == 0.25, boost::test_tools::tolerance(tolerance));
    BOOST_TEST(reducedCosts[0] == 0, boost::test_tools::tolerance(tolerance));
    BOOST_CHECK_EQUAL(unusedPrimal, 42);
    BOOST_CHECK_EQUAL(unusedReducedCost, 42);
}

BOOST_AUTO_TEST_CASE(undersized_value_result_buffer_is_rejected)
{
    addVar("x", 0, 1, -0.5, 1);
    prepareProblem();
    problemeAResoudre.X.clear();

    BOOST_CHECK_EXCEPTION(SolveQuadraticProblemWithOrtools(options,
                                                           &problemeAResoudre,
                                                           makeArgsForAdequacyPatch(options)),
                          std::invalid_argument,
                          containsMessage(
                            "Expected destination to be at least as large as origin"));
}

BOOST_AUTO_TEST_CASE(undersized_pointer_result_buffer_is_rejected)
{
    addVar("x", 0, 1, -0.5, 1);
    prepareProblem();
    problemeAResoudre.AdresseOuPlacerLaValeurDesVariablesOptimisees.clear();

    BOOST_CHECK_EXCEPTION(SolveQuadraticProblemWithOrtools(options,
                                                           &problemeAResoudre,
                                                           makeArgsForAdequacyPatch(options)),
                          std::invalid_argument,
                          containsMessage(
                            "Expected destination to be at least as large as origin"));
}

class CaptureStdout
{
public:
    CaptureStdout(std::ostringstream& output):
        previous_(std::cout.rdbuf(output.rdbuf()))
    {
    }

    ~CaptureStdout()
    {
        std::cout.rdbuf(previous_);
    }

private:
    std::streambuf* previous_;
};

BOOST_AUTO_TEST_CASE(input_params_are_applied_while_solving_a_QP_with_mathopt)
{
    // Test strategy : capture the solvers logs, and find trace proving that parameters were
    // applied.
    // -------------

    std::string solverParameters = "threads: 2 enable_output: true";
    options.solverParameters = Antares::Optimization::extractQPparams(solverParameters);
    addVar("x", 0, 1, -0.5, 1);
    addVar("y", 0, 1, -0.5, 1);

    std::ostringstream out;
    CaptureStdout capture(out); // Will redirect std::cout into out until end of this scope
    solve();
    std::string output = out.str();

    // We're not interested in the correct resolution of the QP, we want to check
    // that the solver parameters were applied.
    BOOST_REQUIRE_EQUAL(OUI_PI, problemeAResoudre.ExistenceDUneSolution);
    BOOST_CHECK(output.find("\nnum_threads: 2\n") != std::string::npos);
}

BOOST_AUTO_TEST_CASE(wrapper_uses_explicit_arguments)
{
    options.solverParameters = Antares::Optimization::extractQPparams("threads: 2");
    auto args = makeArgsForAdequacyPatch(options);
    args.parameters.threads = 1;
    args.parameters.enable_output = true;
    addVar("x", 0, 1, -0.5, 1);
    prepareProblem();

    std::ostringstream out;
    CaptureStdout capture(out);
    SolveQuadraticProblemWithOrtools(options, &problemeAResoudre, args);

    BOOST_REQUIRE_EQUAL(OUI_PI, problemeAResoudre.ExistenceDUneSolution);
    BOOST_CHECK(out.str().find("\nnum_threads: 1\n") != std::string::npos);
}

BOOST_AUTO_TEST_CASE(simple_qp_one_var_fixed)
{
    // minimize(x * x - 0.5 * x)
    // such that 0.24 <= x <= 0.2408
    // although optimal value of x would be 0.25, the wrapper's handling of case VARIABLE_FIXE
    // would set lb = ub = 0.5 * (0.24 + 0.2408) = 0.2404
    addVar("x", 0.24, 0.2408, -0.5, 1);
    solve();
    BOOST_CHECK_EQUAL(OUI_PI, problemeAResoudre.ExistenceDUneSolution);
    checkPrimalSolution({0.2404});
}

BOOST_AUTO_TEST_CASE(simple_qp_two_vars_1)
{
    // Primal:
    //   min  2x_0^2 + 0.5x_1^2 - x_0 - x_1 + 5
    //   s.t. -inf <= x_0 + x_1 <= 1
    //         1 <= x_0 <= 2
    //        -2 <= x_1 <= 4
    //
    // Optimal solution: x* = (1, 0).
    //
    // Dual :
    //   max  -2x_0^2 - 0.5x_1^2 + y_0 + min{r_0, 2r_0} + min{-2r_1, 4r_1} + 5
    //   s.t. y_0 + r_0 = 4x_0 - 1
    //        y_0 + r_1 = x_1 - 1
    //        y_0 <= 0
    //
    //  Optimal solution: x* = (1, 0), y* = (-1), r* = (4, 0).
    addVar("x0", 1, 2, -1, 2);
    addVar("x1", -2, 4, -1, 0.5);
    addConstr("c1", -std::numeric_limits<double>::infinity(), 1, {0, 1}, {1, 1});
    solve();
    BOOST_CHECK_EQUAL(OUI_PI, problemeAResoudre.ExistenceDUneSolution);
    checkPrimalSolution({1, 0});
    checkDualSolution({-1});
    checkReducedCosts({4, 0});
}

BOOST_AUTO_TEST_CASE(simple_qp_two_vars_2)
{
    // Primal:
    //   min  0.5x_0^2 + 0.5x_1^2 - 3x_0 - x_1
    //   s.t. 2 <= x_0 - x_1 <= 2
    //        0 <= x_0 <= inf
    //        0 <= x_1 <= inf
    //
    // Optimal solution: x* = (3, 1).
    //
    // Dual (go/mathopt-qp-dual):
    //   max  -0.5x_0^2 - 0.5x_1^2 + 2y_0
    //   s.t.  y_0 + r_0 = x_0 - 3
    //        -y_0 + r_1 = x_1 - 1
    //        r_0 >= 0
    //        r_1 >= 0
    //
    //  Optimal solution: x* = (3, 1), y* = (0), r* = (0, 0).
    addVar("x0", 0, std::numeric_limits<double>::infinity(), -3, 0.5);
    addVar("x1", 0, std::numeric_limits<double>::infinity(), -1, 0.5);
    addConstr("c1", 2, 2, {0, 1}, {1, -1});
    solve();
    BOOST_CHECK_EQUAL(OUI_PI, problemeAResoudre.ExistenceDUneSolution);
    checkPrimalSolution({3, 1});
    checkDualSolution({0});
    checkReducedCosts({0, 0});
}

BOOST_AUTO_TEST_CASE(infeasible_qp)
{
    // minimize(x * x - 0.5 * x)
    // such that -inf <= x <= 1
    //       and      x >= 3
    addVar("x", -std::numeric_limits<double>::infinity(), 1, -0.5, 1);
    addConstr("c1", 3, std::numeric_limits<double>::infinity(), {0}, {1});
    solve();
    BOOST_CHECK_EQUAL(NON_PI, problemeAResoudre.ExistenceDUneSolution);
    checkAllNan(problemeAResoudre.X);
    checkAllNan(primals);
    checkAllNan(problemeAResoudre.CoutsMarginauxDesContraintes);
    checkAllNan(duals);
    checkAllNan(problemeAResoudre.CoutsReduits);
    checkAllNan(reducedCosts);
}

BOOST_AUTO_TEST_CASE(unbounded_qp)
{
    // minimize(x)
    // such that -inf <= x <= inf
    addVar("x",
           -std::numeric_limits<double>::infinity(),
           std::numeric_limits<double>::infinity(),
           1,
           0);
    solve();
    BOOST_CHECK_EQUAL(NON_PI, problemeAResoudre.ExistenceDUneSolution);
    checkAllNan(problemeAResoudre.X);
    checkAllNan(primals);
    checkAllNan(problemeAResoudre.CoutsMarginauxDesContraintes);
    checkAllNan(duals);
    checkAllNan(problemeAResoudre.CoutsReduits);
    checkAllNan(reducedCosts);
}

BOOST_AUTO_TEST_CASE(invalid_variable_type)
{
    addVar("x", -std::numeric_limits<double>::infinity(), 1, -0.5, 1);
    problemeAResoudre.TypeDeVariable[0] = 15;
    BOOST_CHECK_EXCEPTION(solve(),
                          std::invalid_argument,
                          containsMessage("Unknown variable type: 15"));
}

BOOST_AUTO_TEST_CASE(invalid_constraint_sense)
{
    addVar("x", -std::numeric_limits<double>::infinity(), 1, -0.5, 1);
    addConstr("c1", 3, std::numeric_limits<double>::infinity(), {0}, {1});
    problemeAResoudre.Sens = "+";
    BOOST_CHECK_EXCEPTION(solve(),
                          std::invalid_argument,
                          containsMessage(
                            "Expected constraint sense to be =, <, or >, but was: +"));
}

BOOST_AUTO_TEST_SUITE_END()
