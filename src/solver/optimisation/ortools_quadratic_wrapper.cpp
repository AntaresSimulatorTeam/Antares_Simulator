// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <memory>
#include <ortools/math_opt/cpp/math_opt.h>
#include <pi_constantes_externes.h>
#include <vector>

#include <antares/logs/logs.h>
#include <antares/solver/optimisation/ortools_quadratic_wrapper.h>
#include <antares/solver/utils/ortools_utils.h>

using Antares::Optimization::QuadraticOptimOptions;
using namespace operations_research::math_opt;

constexpr double infinity = std::numeric_limits<double>::infinity();

void BuildVariablesAndObjective(PROBLEME_ANTARES_A_RESOUDRE* ProblemeAResoudre, Model& model);
void BuildConstraints(PROBLEME_ANTARES_A_RESOUDRE* ProblemeAResoudre, Model& model);

// TODO: interpret the following lines sent to sirius & adapt them to mathopt if needed
//     Probleme->UtiliserLaToleranceDAdmissibiliteParDefaut = OUI_PI;
//     Probleme->UtiliserLaToleranceDeStationnariteParDefaut = OUI_PI;
//     Probleme->UtiliserLaToleranceDeComplementariteParDefaut = OUI_PI;

void ProcessSolveResult(PROBLEME_ANTARES_A_RESOUDRE* ProblemeAResoudre,
                        Model& model,
                        absl::StatusOr<SolveResult> resultStatus);

std::unique_ptr<Model> makeQuadraticProblem(PROBLEME_ANTARES_A_RESOUDRE* ProblemeAResoudre)
{
    auto model = std::make_unique<Model>("Quadratic problem");
    BuildVariablesAndObjective(ProblemeAResoudre, *model);
    BuildConstraints(ProblemeAResoudre, *model);
    return model;
}

namespace
{
std::optional<Emphasis> toMathOptEmphasis(
  const std::optional<Antares::Optimization::SolverParamEmphasis>& emphasis)
{
    using Antares::Optimization::SolverParamEmphasis;
    if (!emphasis)
    {
        return std::nullopt;
    }
    switch (*emphasis)
    {
    case SolverParamEmphasis::OFF:
        return Emphasis::kOff;
    case SolverParamEmphasis::LOW:
        return Emphasis::kLow;
    case SolverParamEmphasis::MEDIUM:
        return Emphasis::kMedium;
    case SolverParamEmphasis::HIGH:
        return Emphasis::kHigh;
    case SolverParamEmphasis::VERY_HIGH:
        return Emphasis::kVeryHigh;
    }
    throw std::invalid_argument("Invalid quadratic solver parameter emphasis");
}
} // namespace

SolveArguments makeArgsForFlowsRecalculation(const QuadraticOptimOptions& options)
{
    if (!options.solverParameters.empty())
    {
        Antares::logs.warning() << "Flows recalculation Quadratic : solver parameters are not "
                                   "supported yet; they will be ignored.";
    }

    SolveArguments args;
    args.parameters.enable_output = options.solverLogs;
    return args;
}

SolveArguments makeArgsForAdequacyPatch(const QuadraticOptimOptions& options)
{
    SolveArguments args;
    const auto& parameters = options.solverParameters;
    args.parameters.enable_output = options.solverLogs;
    args.parameters.iteration_limit = parameters.iteration_limit;
    args.parameters.node_limit = parameters.node_limit;
    args.parameters.cutoff_limit = parameters.cutoff_limit;
    args.parameters.objective_limit = parameters.objective_limit;
    args.parameters.best_bound_limit = parameters.best_bound_limit;
    args.parameters.solution_limit = parameters.solution_limit;
    args.parameters.threads = parameters.threads;
    args.parameters.random_seed = parameters.random_seed;
    args.parameters.absolute_gap_tolerance = parameters.absolute_gap_tolerance;
    args.parameters.relative_gap_tolerance = parameters.relative_gap_tolerance;
    args.parameters.solution_pool_size = parameters.solution_pool_size;
    args.parameters.presolve = toMathOptEmphasis(parameters.presolve);
    args.parameters.cuts = toMathOptEmphasis(parameters.cuts);
    args.parameters.heuristics = toMathOptEmphasis(parameters.heuristics);
    args.parameters.scaling = toMathOptEmphasis(parameters.scaling);
    return args;
}

SolveArguments extractSolverArgs(const QuadraticOptimOptions& options,
                                 QPsolvingContext solvingContext)
{
    if (solvingContext == QPsolvingContext::RecalculateFlows)
    {
        return makeArgsForFlowsRecalculation(options);
    }
    return makeArgsForAdequacyPatch(options);
}

void SolveQuadraticProblemWithOrtools(const QuadraticOptimOptions& options,
                                      PROBLEME_ANTARES_A_RESOUDRE* ProblemeAResoudre,
                                      QPsolvingContext solvingContext)
{
    auto model = makeQuadraticProblem(ProblemeAResoudre);
    SolveArguments args = extractSolverArgs(options, solvingContext);
    auto solverType = OrtoolsUtils::mathoptSolverMap.at(options.solverName);

    auto resultStatus = Solve(*model, solverType, args);

    ProcessSolveResult(ProblemeAResoudre, *model, resultStatus);
}

void BuildVariablesAndObjective(PROBLEME_ANTARES_A_RESOUDRE* ProblemeAResoudre, Model& model)
{
    QuadraticExpression objective(0);
    for (int i = 0; i < ProblemeAResoudre->NombreDeVariables; ++i)
    {
        double lb, ub;
        switch (ProblemeAResoudre->TypeDeVariable[i])
        {
        case VARIABLE_FIXE:
            lb = ub = 0.5 * (ProblemeAResoudre->Xmax[i] + ProblemeAResoudre->Xmin[i]);
            break;
        case VARIABLE_BORNEE_DES_DEUX_COTES:
            lb = ProblemeAResoudre->Xmin[i];
            ub = ProblemeAResoudre->Xmax[i];
            break;
        case VARIABLE_BORNEE_INFERIEUREMENT:
            lb = ProblemeAResoudre->Xmin[i];
            ub = infinity;
            break;
        case VARIABLE_BORNEE_SUPERIEUREMENT:
            lb = -infinity;
            ub = ProblemeAResoudre->Xmax[i];
            break;
        case VARIABLE_NON_BORNEE:
            lb = -infinity;
            ub = infinity;
            break;
        default:
            throw std::invalid_argument("Unknown variable type: "
                                        + std::to_string(ProblemeAResoudre->TypeDeVariable[i]));
        }
        std::string name = ProblemeAResoudre->NomDesVariables[i].empty()
                             ? "C" + std::to_string(i)
                             : ProblemeAResoudre->NomDesVariables[i];
        auto var = model.AddVariable(lb, ub, ProblemeAResoudre->VariablesEntieres[i], name);
        objective += QuadraticExpression(
          {QuadraticTerm(var, var, ProblemeAResoudre->CoutQuadratique[i])},
          {LinearTerm(var, ProblemeAResoudre->CoutLineaire[i])},
          0.0);
    }
    model.SetObjective(objective, false);
}

void BuildConstraints(PROBLEME_ANTARES_A_RESOUDRE* ProblemeAResoudre, Model& model)
{
    for (auto iCt = 0; iCt < ProblemeAResoudre->NombreDeContraintes; ++iCt)
    {
        LinearExpression linear_expression(0);
        for (auto iCoef = 0; iCoef < ProblemeAResoudre->NombreDeTermesDesLignes[iCt]; ++iCoef)
        {
            int iVar = ProblemeAResoudre
                         ->IndicesColonnes[ProblemeAResoudre->IndicesDebutDeLigne[iCt] + iCoef];
            auto coef = ProblemeAResoudre->CoefficientsDeLaMatriceDesContraintes
                          [ProblemeAResoudre->IndicesDebutDeLigne[iCt] + iCoef];
            linear_expression += model.variable(iVar) * coef;
        }
        double lb = -infinity;
        double ub = infinity;
        switch (ProblemeAResoudre->Sens[iCt])
        {
        case '=':
            lb = ub = ProblemeAResoudre->SecondMembre[iCt];
            break;
        case '<':
            ub = ProblemeAResoudre->SecondMembre[iCt];
            break;
        case '>':
            lb = ProblemeAResoudre->SecondMembre[iCt];
            break;
        default:
            throw std::invalid_argument("Expected constraint sense to be =, <, or >, but was: "
                                        + ProblemeAResoudre->Sens.substr(iCt, 1));
        }
        BoundedLinearExpression bounded_linear_expression(std::move(linear_expression), lb, ub);
        std::string name = ProblemeAResoudre->NomDesContraintes[iCt].empty()
                             ? "R" + std::to_string(iCt)
                             : ProblemeAResoudre->NomDesContraintes[iCt];
        model.AddLinearConstraint(bounded_linear_expression, name);
    }
}

void FillWithValues(std::vector<double>& destination, const std::vector<double>& origin)
{
    if (destination.size() != origin.size())
    {
        throw std::invalid_argument("Expected destination and origin to have the same size");
    }
    for (unsigned i = 0; i < destination.size(); ++i)
    {
        destination[i] = origin[i];
    }
}

void FillWithValues(std::vector<double*>& destination, const std::vector<double>& origin)
{
    if (destination.size() != origin.size())
    {
        throw std::invalid_argument("Expected destination and origin to have the same size");
    }
    for (unsigned i = 0; i < destination.size(); ++i)
    {
        double* pt = destination[i];
        if (pt)
        {
            *pt = origin[i];
        }
    }
}

void FillWithNaN(std::vector<double>& vector)
{
    for (unsigned i = 0; i < vector.size(); ++i)
    {
        vector[i] = std::numeric_limits<double>::quiet_NaN();
    }
}

void FillWithNaN(std::vector<double*>& vector)
{
    for (unsigned i = 0; i < vector.size(); ++i)
    {
        double* pt = vector[i];
        if (pt)
        {
            *pt = std::numeric_limits<double>::quiet_NaN();
        }
    }
}

void ProcessSolveResult(PROBLEME_ANTARES_A_RESOUDRE* ProblemeAResoudre,
                        Model& model,
                        absl::StatusOr<SolveResult> resultStatus)
{
    // Store results (status, primals, duals, reduced costs) in problem structure
    if (resultStatus.ok() && resultStatus.value().has_primal_feasible_solution())
    {
        ProblemeAResoudre->ExistenceDUneSolution = OUI_PI;
        std::vector<double> primals;
        primals.reserve(ProblemeAResoudre->NombreDeVariables);
        std::vector<double> reducedCosts;
        reducedCosts.reserve(ProblemeAResoudre->NombreDeVariables);
        for (int i = 0; i < ProblemeAResoudre->NombreDeVariables; ++i)
        {
            auto var = model.variable(i);
            primals.emplace_back(
              resultStatus.value().best_primal_solution().variable_values.at(var));
            reducedCosts.emplace_back(resultStatus.value().reduced_costs().at(var));
        }
        FillWithValues(ProblemeAResoudre->X, primals);
        FillWithValues(ProblemeAResoudre->AdresseOuPlacerLaValeurDesVariablesOptimisees, primals);
        FillWithValues(ProblemeAResoudre->CoutsReduits, reducedCosts);
        FillWithValues(ProblemeAResoudre->AdresseOuPlacerLaValeurDesCoutsReduits, reducedCosts);

        // Dual values
        if (resultStatus.value().has_dual_feasible_solution())
        {
            std::vector<double> duals;
            duals.reserve(ProblemeAResoudre->NombreDeContraintes);
            for (int i = 0; i < ProblemeAResoudre->NombreDeContraintes; ++i)
            {
                duals.emplace_back(
                  resultStatus.value().dual_values().at(model.linear_constraint(i)));
            }
            FillWithValues(ProblemeAResoudre->CoutsMarginauxDesContraintes, duals);
            FillWithValues(ProblemeAResoudre->AdresseOuPlacerLaValeurDesCoutsMarginaux, duals);
        }
    }
    else
    {
        Antares::logs.warning() << "Quadratic optimization failed: "
                                << resultStatus.status().ToString();
        ProblemeAResoudre->ExistenceDUneSolution = NON_PI;
        FillWithNaN(ProblemeAResoudre->X);
        FillWithNaN(ProblemeAResoudre->AdresseOuPlacerLaValeurDesVariablesOptimisees);
        FillWithNaN(ProblemeAResoudre->CoutsMarginauxDesContraintes);
        FillWithNaN(ProblemeAResoudre->AdresseOuPlacerLaValeurDesCoutsMarginaux);
        FillWithNaN(ProblemeAResoudre->CoutsReduits);
        FillWithNaN(ProblemeAResoudre->AdresseOuPlacerLaValeurDesCoutsReduits);
    }
}
