// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <memory>

#include <boost/test/unit_test.hpp>

#include "antares/solver/optimisation/LegacyExtraOutputs.h"
#include "antares/solver/optimisation/LegacySimulationTableSnapshot.h"
#include "antares/solver/simulation/sim_structure_probleme_economique.h"
#include "antares/study/InactiveComponentsAnalyzer.h"

using Antares::IO::Outputs::BlockOrigin;
using Antares::IO::Outputs::SimulationTable;
using Antares::LinearProblem::Api::FillContext;
using Antares::Optimization::AddLegacyExtraOutputs;
using Antares::Optimization::DumpSimulationTableAfterPostProcess;
using Antares::Optimization::LegacyBlockOrigin;
using Antares::Optimization::LegacyNameMapper;
using Antares::Optimization::LegacyVariableInfo;

namespace
{
// Column order: block, component, output, absolute_time_index,
// block_time_index, scenario_index, value, basis_status.
struct Row
{
    explicit Row(const SimulationTable& table, size_t rowIndex):
        block(table.columns()[0]->toString(rowIndex)),
        component(table.columns()[1]->toString(rowIndex)),
        output(table.columns()[2]->toString(rowIndex)),
        absoluteTimeIndex(table.columns()[3]->toString(rowIndex)),
        blockTimeIndex(table.columns()[4]->toString(rowIndex)),
        scenarioIndex(table.columns()[5]->toString(rowIndex)),
        value(std::stod(table.columns()[6]->toString(rowIndex))),
        basisStatus(table.columns()[7]->toString(rowIndex))
    {
    }

    std::string block;
    std::string component;
    std::string output;
    std::string absoluteTimeIndex;
    std::string blockTimeIndex;
    std::string scenarioIndex;
    double value;
    std::string basisStatus;
};

std::vector<Row> RowsForOutput(const SimulationTable& table, const std::string& output)
{
    std::vector<Row> rows;
    const auto& cols = table.columns();
    for (size_t i = 0; i < table.rowCount(); ++i)
    {
        if (cols[2]->toString(i) == output)
        {
            rows.emplace_back(table, i);
        }
    }
    return rows;
}

std::optional<Row> FindRow(const SimulationTable& table,
                           const std::string& output,
                           const std::string& component)
{
    for (const auto& row: RowsForOutput(table, output))
    {
        if (row.component == component)
        {
            return row;
        }
    }
    return std::nullopt;
}

std::optional<Row> FindRowAt(const SimulationTable& table,
                             const std::string& output,
                             const std::string& component,
                             const std::string& absoluteTimeIndex)
{
    for (const auto& row: RowsForOutput(table, output))
    {
        if (row.component == component && row.absoluteTimeIndex == absoluteTimeIndex)
        {
            return row;
        }
    }
    return std::nullopt;
}

// Per-hour layout of the solved problem's variables. The correspondence
// tables below and the X / CoutLineaire vectors are built from the same
// offsets, so each test reads its operands the way AddLegacyExtraOutputs
// does: by index.
enum VarOffset : int
{
    dispatchableProduction = 0, // cluster1 (area1): X 3600, cost 35.0005
                                // (user market bid 35 + noise)
    unsuppliedArea1 = 1,        // X 52,  cost 10000.0005 (user cost 10000 + noise)
    spillageArea1 = 2,          // X 7,   cost 4.0005 (user cost 4 + noise)
    unsuppliedArea2 = 3,        // X 13,  cost 20000
    spillageArea2 = 4,          // X 0,   cost 1
    nodu = 5,                   // cluster1: X 2.3, cost 100 (fixed cost)
    directFlowLink0 = 6,        // area1$$area2: X 120
    positiveDirectLink0 = 7,    // X 120, cost 0.5 (direct hurdle cost)
    positiveIndirectLink0 = 8,  // X 0,   cost 0.7 (indirect hurdle cost)
    unsuppliedArea3 = 9,        // X 0.2, cost 9000
    spillageArea3 = 10,         // X 0,   cost 1
    directFlowLink1 = 11,       // area2$$area3: X -30
    hydroLevelArea1 = 12,       // X 4000
    numberStarting = 13,        // cluster1: X 1, cost 5000 (startup cost)
    stsInjection = 14,          // battery1 (area2): X 40
    stsWithdrawal = 15,         // battery1 (area2): X 100
    hydProdArea1 = 16,          // X 700
    pumpingArea1 = 17,          // X 100

    // Reserve variables, constructed only in not-fast mode (they follow the
    // optim-variable construction site opt_construction_variables_optimisees_lineaire.cpp).
    // area1 reserves "Res_1" (UP) with one thermal cluster ("cluster1") and one
    // hydro participation; area2 reserve "Res_Down" (DOWN) with one short-term
    // storage ("battery1") participation.
    reserveExcessArea1 = 18,      // X 15,  cost 200 (reserve.spillageCost)
    reserveUnsatisfiedArea1 = 19, // X 5,   cost 8000 (reserve.unsuppliedCost)
    reserveThermalOn = 20,        // X 20,  cost 10 (running units, participationCost)
    reserveThermalOff = 21,       // X 10,  cost 15 (off units, participationCostOff)
    reserveHydroStore = 22,       // X 3,   cost 5 (hydro store participation)
    reserveHydroRelease = 23,     // X 4,   cost 5 (hydro release participation)
    reserveExcessArea2 = 24,      // X 2,   cost 150 (reserve.spillageCost)
    reserveUnsatisfiedArea2 = 25, // X 6,   cost 9000 (reserve.unsuppliedCost)
    reserveSTSStore = 26,         // X 5,   cost 25 (battery1 store participation)
    reserveSTSRelease = 27,       // X 8,   cost 25 (battery1 release participation)
    variablesPerHour = 28
};

// Per-hour layout of the constraints, followed by one weekly
// FinalStockExpression constraint for area1 (dual 42) at index
// nbPdt * constraintsPerHour.
enum ConstraintOffset : int
{
    balanceArea1 = 0,          // dual -10000
    balanceArea2 = 1,          // dual -50
    balanceArea3 = 2,          // dual -75
    flowDissociationLink0 = 3, // dual -3
    constraintsPerHour = 4
};

struct Fixture
{
    // A minimal solved weekly problem: three areas, one thermal cluster
    // ("cluster1" in "area1", with reservoir hydro and accurate water value),
    // link 0 "area1$$area2" managed with hurdle costs, link 1 "area2$$area3"
    // without. One hour by default; the week starts at absolute hour 168
    // (weekInTheYear = 1), matching the block window of fillContext.
    explicit Fixture(int nbPdt = 1)
    {
        problem.weekInTheYear = 1;
        problem.HeureDansLAnnee = 168;
        problem.NombreDePasDeTemps = nbPdt;
        problem.NombreDePasDeTempsPourUneOptimisation = nbPdt;
        problem.OptimisationNotFastMode = true;

        problem.NombreDePays = 3;
        problem.NomsDesPays = {"area1", "area2", "area3"};

        problem.NombreDInterconnexions = 2;
        problem.PaysOrigineDeLInterconnexion = {0, 1};
        problem.PaysExtremiteDeLInterconnexion = {1, 2};
        problem.CoutDeTransport.resize(2);
        problem.CoutDeTransport[0].IntercoGereeAvecDesCouts = true;
        problem.CoutDeTransport[1].IntercoGereeAvecDesCouts = false;

        // User-provided imbalance costs; the CoutLineaire entries for the
        // unsupplied/spillage variables below are deliberately different
        // (they carry the optimisation noise).
        problem.CoutDeDefaillancePositiveSansBruit = {10000., 10000., 10000.};
        problem.CoutDeDefaillanceNegativeSansBruit = {4., 4., 4.};

        problem.ConsommationsAbattues.resize(nbPdt);
        problem.AllMustRunGeneration.resize(nbPdt);
        problem.ValeursDeNTC.resize(nbPdt);

        problem.CaracteristiquesHydrauliques.resize(3);
        auto& hydroArea1 = problem.CaracteristiquesHydrauliques[0];
        hydroArea1.TailleReservoir = 5000.;
        hydroArea1.ApportNaturelHoraire.assign(nbPdt, 123.4);
        hydroArea1.AccurateWaterValue = true;
        problem.CaracteristiquesHydrauliques[1].AccurateWaterValue = false;
        problem.CaracteristiquesHydrauliques[2].AccurateWaterValue = false;

        problem.PaliersThermiquesDuPays.resize(3);
        auto& paliers = problem.PaliersThermiquesDuPays[0];
        paliers.NombreDePaliersThermiques = 1;
        paliers.NomsDesPaliersThermiques = {"cluster1"};
        paliers.NumeroDuPalierDansLEnsembleDesPaliersThermiques = {0};
        paliers.TailleUnitaireDUnGroupeDuPalierThermique = {900.};
        paliers.PminDuPalierThermiquePendantUneHeure = {300.};
        paliers.pminDUnGroupeDuPalierThermique = {300.};
        // Unit-commitment costs as cluster data. A real problem carries them as
        // the objective coefficients of the NODU / starting-units variables
        // (100. and 5000. below); they are deliberately different here so the
        // tests pin which of the two sources each mode reads.
        paliers.CoutFixeDeMarcheDUnGroupeDuPalierThermique = {120.};
        paliers.CoutDeDemarrageDUnGroupeDuPalierThermique = {6000.};
        paliers.emissionFactors.resize(1); // value-initialized: all factors 0
        paliers.emissionFactors[0][Antares::Data::Pollutant::CO2] = 0.5;
        paliers.emissionFactors[0][Antares::Data::Pollutant::NOX] = 0.01;
        paliers.emissionFactors[0][Antares::Data::Pollutant::OP5] = 2.;
        paliers.PuissanceDisponibleEtCout.resize(1);
        // User-provided market bid cost; the CoutLineaire entry for the
        // production variable below is deliberately different (it carries the
        // thermal noise).
        paliers.PuissanceDisponibleEtCout[0].PuissanceDisponibleDuPalierThermique.assign(nbPdt,
                                                                                         4000.);
        paliers.PuissanceDisponibleEtCout[0].PuissanceMinDuPalierThermique.assign(nbPdt, 500.);
        paliers.PuissanceDisponibleEtCout[0]
          .CoutHoraireDeProductionDuPalierThermiqueSansBruit.assign(nbPdt, 30.);
        paliers.PuissanceDisponibleEtCout[0].CoutMarginalDeProductionDuPalierThermique.assign(nbPdt,
                                                                                              40.);
        problem.PaliersThermiquesDuPays[1].NombreDePaliersThermiques = 0;
        problem.PaliersThermiquesDuPays[2].NombreDePaliersThermiques = 0;

        // One short-term storage, "battery1" in area2.
        problem.ShortTermStorage.resize(3);
        auto& storage = problem.ShortTermStorage[1].emplace_back();
        storage.name = "battery1";
        storage.clusterGlobalIndex = 0;

        // Reserves: area1 has an UP reserve served by cluster1 and the hydro
        // reservoir; area2 has a DOWN reserve served by battery1. The structs
        // carry the un-noised user costs (as importCapacityReservations fills
        // them in sim_calcul_economique.cpp); the reserve variable indices are
        // wired below into CorrespondanceVarNativesVarOptim.reservesIndices.
        problem.allReserves = std::vector<AREA_RESERVES_VECTOR>(3);
        TimeSeriesNumbers tsnum;
        tsnum.reset(1);
        tsnum[0] = 0;
        TimeSeries reserveNeed(tsnum);
        {
            auto& area1Reserve = problem.allReserves->at(0).areaCapacityReservations.emplace_back(
              reserveNeed);
            area1Reserve.reserveName = "Res_1";
            area1Reserve.reserveID = "Res_1";
            area1Reserve.globalReserveIndex = 0;
            area1Reserve.type = ReserveType::UP;
            area1Reserve.spillageCost = 200.;
            area1Reserve.unsuppliedCost = 8000.;

            auto& thermalPart = area1Reserve.AllThermalReservesParticipation[0];
            thermalPart.participationCost = 10.;
            thermalPart.participationCostOff = 15.;
            thermalPart.globalIndexClusterParticipation = 0;
            thermalPart.clusterName = "cluster1";

            auto& hydroPart = area1Reserve.AllHydroReservesParticipation.emplace_back();
            hydroPart.participationCost = 5.;
            hydroPart.globalIndexClusterParticipation = 0;
            hydroPart.clusterName = "Hydro";
        }
        {
            auto& area2Reserve = problem.allReserves->at(1).areaCapacityReservations.emplace_back(
              reserveNeed);
            area2Reserve.reserveName = "Res_Down";
            area2Reserve.reserveID = "Res_Down";
            area2Reserve.globalReserveIndex = 1;
            area2Reserve.type = ReserveType::DOWN;
            area2Reserve.spillageCost = 150.;
            area2Reserve.unsuppliedCost = 9000.;

            auto& stsPart = area2Reserve.AllSTStorageReservesParticipation[0];
            stsPart.participationCost = 25.;
            stsPart.globalIndexClusterParticipation = 0;
            stsPart.clusterName = "battery1";
        }

        // Input-only generation series for area1: aggregated wind and one
        // misc-gen entry, as filled by SIM_RenseignementProblemeHebdo.
        problem.InputGenerationOfArea.resize(3);
        problem.InputGenerationOfArea[0].push_back(
          {.componentName = "area1_wind", .availablePower = std::vector<double>(nbPdt, 320.)});
        problem.InputGenerationOfArea[0].push_back(
          {.componentName = "area1_combined_heat_power",
           .availablePower = std::vector<double>(nbPdt, 12.5)});

        problem.CoutDeDefaillancePositiveSansBruit = {9500., 19000., 8500.};
        problem.CoutDeDefaillanceNegativeSansBruit = {3., 0.5, 0.5};

        // ResultatsHoraires: the new adequacy-patch emit() calls in
        // areaOutputs() access ValeursHorairesDENS and
        // ValeursHorairesLmrViolations for every area; initialise them to 0
        // so the basic fill() tests don't segfault.
        problem.ResultatsHoraires.resize(3);
        for (auto& hr: problem.ResultatsHoraires)
        {
            hr.ValeursHorairesDENS.assign(nbPdt, 0.);
            hr.ValeursHorairesLmrViolations.assign(nbPdt, 0);
        }

        problem.CorrespondanceVarNativesVarOptim.resize(nbPdt);
        problem.CorrespondanceCntNativesCntOptim.resize(nbPdt);
        auto& solved = *problem.ProblemeAResoudre;
        for (int pdt = 0; pdt < nbPdt; ++pdt)
        {
            problem.ConsommationsAbattues[pdt].ConsommationAbattueDuPays = {790., 500., 280.};
            problem.AllMustRunGeneration[pdt].AllMustRunGenerationOfArea = {10., 0., 20.};
            auto& ntc = problem.ValeursDeNTC[pdt];
            ntc.ValeurDeNTCOrigineVersExtremite = {200., 200.};
            ntc.ValeurDeNTCExtremiteVersOrigine = {200., 200.};
            ntc.ValeurDeLoopFlowOrigineVersExtremite = {15., -8.};

            const int base = pdt * variablesPerHour;
            auto& vars = problem.CorrespondanceVarNativesVarOptim[pdt];
            vars.NumeroDeVariableDuPalierThermique = {base + dispatchableProduction};
            vars.NumeroDeVariableDefaillancePositive = {base + unsuppliedArea1,
                                                        base + unsuppliedArea2,
                                                        base + unsuppliedArea3};
            vars.NumeroDeVariableDefaillanceNegative = {base + spillageArea1,
                                                        base + spillageArea2,
                                                        base + spillageArea3};
            vars.NumeroDeVariableDuNombreDeGroupesEnMarcheDuPalierThermique = {base + nodu};
            vars.NumeroDeVariableDuNombreDeGroupesQuiDemarrentDuPalierThermique = {
              base + numberStarting};
            vars.NumeroDeVariableDuFluxDirect = {base + directFlowLink0, base + directFlowLink1};
            vars.NumeroDeVariableDuFluxDirectPositif = {base + positiveDirectLink0, -1};
            vars.NumeroDeVariableDuFluxIndirectPositif = {base + positiveIndirectLink0, -1};
            // Only area1 manages a reservoir; -1 is the "no variable" sentinel
            // written by the construction site.
            vars.NumeroDeVariablesDeNiveau = {base + hydroLevelArea1, -1, -1};
            vars.NumeroDeVariablesDeLaProdHyd = {base + hydProdArea1, -1, -1};
            vars.NumeroDeVariablesDePompage = {base + pumpingArea1, -1, -1};
            vars.SIM_ShortTermStorage.InjectionVariable = {base + stsInjection};
            vars.SIM_ShortTermStorage.WithdrawalVariable = {base + stsWithdrawal};

            auto& reserves = vars.reservesIndices.emplace();
            reserves.internalUnsatisfied = {base + reserveUnsatisfiedArea1,
                                            base + reserveUnsatisfiedArea2};
            reserves.internalExcess = {base + reserveExcessArea1, base + reserveExcessArea2};
            reserves.runningThermalClusterParticipation = {base + reserveThermalOn};
            reserves.offThermalClusterParticipation = {base + reserveThermalOff};
            reserves.STStorageStoreClusterParticipation = {base + reserveSTSStore};
            reserves.STStorageReleaseClusterParticipation = {base + reserveSTSRelease};
            reserves.HydroStoreParticipation = {base + reserveHydroStore};
            reserves.HydroReleaseParticipation = {base + reserveHydroRelease};
            // The directional reserve variables are the published result
            // addresses consumed by derived reserve-cost outputs.
            reserves.STStorageClusterParticipation.down = {base + reserveSTSStore};
            reserves.HydroParticipation.up = {base + reserveHydroStore};

            const int cntBase = pdt * constraintsPerHour;
            auto& constraints = problem.CorrespondanceCntNativesCntOptim[pdt];
            constraints.NumeroDeContrainteDesBilansPays = {cntBase + balanceArea1,
                                                           cntBase + balanceArea2,
                                                           cntBase + balanceArea3};
            constraints.NumeroDeContrainteDeDissociationDeFlux = {cntBase + flowDissociationLink0,
                                                                  -1};

            solved.X.insert(solved.X.end(),
                            {3600., 52.,  7.,    13., 0.,  2.3,  120., 120., 0.,  0.2,
                             0.,    -30., 4000., 1.,  40., 100., 700., 100., 15., 5.,
                             20.,   10.,  3.,    4.,  2.,  6.,   5.,   8.});
            solved.CoutLineaire.insert(solved.CoutLineaire.end(),
                                       {35.0005, 10000.0005, 4.0005, 20000., 1.,    100.,  0.,
                                        0.5,     0.7,        9000.,  1.,     0.,    0.,    5000.,
                                        0.,      0.,         0.,     0.,     200.,  8000., 10.,
                                        15.,     0.,         0.,     150.,   9000., 0.,    0.});
            solved.CoutsMarginauxDesContraintes.insert(solved.CoutsMarginauxDesContraintes.end(),
                                                       {-10000., -50., -75., -3.});
        }
        problem.NumeroDeContrainteExpressionStockFinal = {nbPdt * constraintsPerHour, 0, 0};
        solved.CoutsMarginauxDesContraintes.push_back(42.);

        // Two weekly LayerStorage variables for area1 (accurate water value),
        // appended after the hourly variables: X 500 / 250, cost -20 / -10
        // (the construction site writes -WaterLayerValues as the coefficient).
        const int firstLayerVariable = nbPdt * variablesPerHour;
        problem.NumeroDeVariableDeTrancheDeStock = {{firstLayerVariable, firstLayerVariable + 1},
                                                    {},
                                                    {}};
        solved.X.insert(solved.X.end(), {500., 250.});
        solved.CoutLineaire.insert(solved.CoutLineaire.end(), {-20., -10.});

        solved.NombreDeVariables = nbPdt * variablesPerHour + 2;
        solved.NombreDeContraintes = nbPdt * constraintsPerHour + 1;
    }

    void fill()
    {
        const auto& solved = *problem.ProblemeAResoudre;
        AddLegacyExtraOutputs(table,
                              problem,
                              {solved.X, solved.CoutsMarginauxDesContraintes},
                              fillContext,
                              blockOrigin,
                              inactiveComponents.get());
    }

    PROBLEME_HEBDO problem;
    // Block covering timesteps [168, 335], year 2.
    FillContext fillContext{0, 167, 168, 335, 2};
    BlockOrigin blockOrigin{.block = 1, .firstTimeStep = 168};
    SimulationTable table;
    std::shared_ptr<const Antares::Data::InactiveComponentsAnalyzer> inactiveComponents;
};

// Weekly inputs are read at the week-relative index: size them for a whole week.
void padWeeklyInputs(PROBLEME_HEBDO& problem)
{
    problem.ConsommationsAbattues.resize(168, problem.ConsommationsAbattues[0]);
    problem.AllMustRunGeneration.resize(168, problem.AllMustRunGeneration[0]);
    problem.CaracteristiquesHydrauliques[0].ApportNaturelHoraire.resize(168, 222.);
    for (auto& results: problem.ResultatsHoraires)
    {
        results.ValeursHorairesDENS.resize(168, 42.);
        results.ValeursHorairesLmrViolations.resize(168, 0);
    }
    for (auto& entries: problem.InputGenerationOfArea)
    {
        for (auto& entry: entries)
        {
            entry.availablePower.resize(168, 75.);
        }
    }
    auto& thermal = problem.PaliersThermiquesDuPays[0].PuissanceDisponibleEtCout[0];
    thermal.CoutMarginalDeProductionDuPalierThermique.resize(168, 0.);
    thermal.CoutHoraireDeProductionDuPalierThermiqueSansBruit.resize(168, 0.);
    thermal.PuissanceDisponibleDuPalierThermique.resize(168, 4500.);
    thermal.PuissanceMinDuPalierThermique.resize(168, 500.);
    problem.ValeursDeNTC.resize(168, problem.ValeursDeNTC[0]);
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(test_legacy_extra_outputs, Fixture)

BOOST_AUTO_TEST_CASE(daily_optimisation_rows_are_one_block_per_day)
{
    // Third day (interval 2) of week 1: pdt is local to the day, the day is the block.
    problem.OptimisationAuPasHebdomadaire = false;
    problem.weekInTheYear = 1;
    problem.HeureDansLAnnee = 168;
    fillContext = FillContext{0, 23, 168 + 48, 168 + 71, 2};
    blockOrigin = LegacyBlockOrigin(problem, 2);
    padWeeklyInputs(problem);
    fill();

    const auto row = FindRow(table, "prop_cost", "area1_thermal_cluster1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_EQUAL(row->block, "9"); // 7 * 1 + 2
    BOOST_CHECK_EQUAL(row->absoluteTimeIndex, "216");
    BOOST_CHECK_EQUAL(row->blockTimeIndex, "0");
}

BOOST_AUTO_TEST_CASE(thermal_prop_cost_is_market_bid_cost_times_generation_power)
{
    fill();

    const auto row = FindRow(table, "prop_cost", "area1_thermal_cluster1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 40. * 3600., 1e-9);
}

BOOST_AUTO_TEST_CASE(extra_output_entries_carry_block_time_and_scenario)
{
    fill();

    const auto row = FindRow(table, "prop_cost", "area1_thermal_cluster1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_EQUAL(row->block, "1");               // blockOrigin.block, same as raw rows
    BOOST_CHECK_EQUAL(row->absoluteTimeIndex, "168"); // HeureDansLAnnee + pdt
    BOOST_CHECK_EQUAL(row->blockTimeIndex, "0");      // first timestep of the block
    BOOST_CHECK_EQUAL(row->scenarioIndex, "2");
    BOOST_CHECK_EQUAL(row->basisStatus, "None");
}

BOOST_AUTO_TEST_CASE(imbalance_cost_combines_unsupplied_and_spilled_energy)
{
    fill();

    const auto rows = RowsForOutput(table, "imbalance_cost");
    BOOST_REQUIRE_EQUAL(rows.size(), 3);
    BOOST_CHECK_EQUAL(rows[0].component, "area1");
    BOOST_CHECK_CLOSE(rows[0].value, 9500. * 52. + 3. * 7., 1e-9);
}

BOOST_AUTO_TEST_CASE(is_significant_loss_of_load_is_one_above_threshold_and_zero_below)
{
    fill();

    const auto rows = RowsForOutput(table, "is_significant_loss_of_load");
    BOOST_REQUIRE_EQUAL(rows.size(), 3);
    BOOST_CHECK_EQUAL(FindRow(table, "is_significant_loss_of_load", "area1")->value, 1.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_significant_loss_of_load", "area2")->value, 1.);
    // 0.2 MW of unsupplied energy is below the 0.5 MW threshold.
    BOOST_CHECK_EQUAL(FindRow(table, "is_significant_loss_of_load", "area3")->value, 0.);
}

BOOST_AUTO_TEST_CASE(is_significant_loss_of_load_is_zero_exactly_at_threshold)
{
    // The threshold check is strict (> 0.5), so exactly 0.5 MW must not count
    // as significant loss of load.
    problem.ProblemeAResoudre->X[unsuppliedArea3] = 0.5;
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "is_significant_loss_of_load", "area3")->value, 0.);
}

BOOST_AUTO_TEST_CASE(is_loss_of_load_is_one_for_any_positive_unsupplied_energy)
{
    fill();

    const auto rows = RowsForOutput(table, "is_loss_of_load");
    BOOST_REQUIRE_EQUAL(rows.size(), 3);
    BOOST_CHECK_EQUAL(FindRow(table, "is_loss_of_load", "area1")->value, 1.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_loss_of_load", "area2")->value, 1.);
    // Strict > 0: even 0.2 MW below the significance threshold counts.
    BOOST_CHECK_EQUAL(FindRow(table, "is_loss_of_load", "area3")->value, 1.);
}

BOOST_AUTO_TEST_CASE(is_loss_of_load_is_zero_without_unsupplied_energy)
{
    problem.ProblemeAResoudre->X[unsuppliedArea3] = 0.;
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "is_loss_of_load", "area3")->value, 0.);
}

BOOST_AUTO_TEST_CASE(actual_load_is_the_residual_load_plus_must_run_generation)
{
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "actual_load", "area1_load")->value, 790. + 10.);
    BOOST_CHECK_EQUAL(FindRow(table, "actual_load", "area2_load")->value, 500. + 0.);
    BOOST_CHECK_EQUAL(FindRow(table, "actual_load", "area3_load")->value, 280. + 20.);
}

BOOST_AUTO_TEST_CASE(price_is_minus_the_area_balance_dual)
{
    fill();

    const auto rows = RowsForOutput(table, "price");
    BOOST_REQUIRE_EQUAL(rows.size(), 3);
    BOOST_CHECK_EQUAL(FindRow(table, "price", "area1")->value, 10000.);
    BOOST_CHECK_EQUAL(FindRow(table, "price", "area2")->value, 50.);
    BOOST_CHECK_EQUAL(FindRow(table, "price", "area3")->value, 75.);
}

BOOST_AUTO_TEST_CASE(is_near_loss_of_load_compares_price_to_unsupplied_cost)
{
    fill();

    // area1: price 10000 > 9500 - 5; area2: 50 <= 19000 - 5; area3: 75 <= 8500 - 5.
    BOOST_CHECK_EQUAL(FindRow(table, "is_near_loss_of_load", "area1")->value, 1.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_near_loss_of_load", "area2")->value, 0.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_near_loss_of_load", "area3")->value, 0.);
}

BOOST_AUTO_TEST_CASE(is_near_loss_of_load_uses_strict_numerical_tolerance)
{
    problem.CoutDeDefaillancePositiveSansBruit = {100., 100., 100.};
    problem.ProblemeAResoudre->CoutsMarginauxDesContraintes[balanceArea1] = -95.;
    problem.ProblemeAResoudre->CoutsMarginauxDesContraintes[balanceArea2] = -95.01;
    problem.ProblemeAResoudre->CoutsMarginauxDesContraintes[balanceArea3] = -95.02;
    fill();
    BOOST_CHECK_EQUAL(FindRow(table, "is_near_loss_of_load", "area1")->value, 0.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_near_loss_of_load", "area2")->value, 0.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_near_loss_of_load", "area3")->value, 1.);
}

BOOST_AUTO_TEST_CASE(level_percentage_is_hydro_level_over_reservoir_capacity)
{
    fill();

    const auto rows = RowsForOutput(table, "level_percentage");
    BOOST_REQUIRE_EQUAL(rows.size(), 1);
    BOOST_CHECK_EQUAL(rows[0].component, "area1_hydro_storage");
    BOOST_CHECK_CLOSE(rows[0].value, 4000. / 5000. * 100., 1e-9);
}

BOOST_AUTO_TEST_CASE(level_percentage_is_skipped_when_capacity_is_non_positive)
{
    problem.CaracteristiquesHydrauliques[0].TailleReservoir = 0.;
    fill();

    BOOST_CHECK(RowsForOutput(table, "level_percentage").empty());
    // The inflows do not depend on the reservoir capacity.
    BOOST_CHECK(!RowsForOutput(table, "actual_inflows").empty());
}

BOOST_AUTO_TEST_CASE(hydro_outputs_are_skipped_without_a_hydro_level_variable)
{
    // -1 is the sentinel written by the construction site for areas whose
    // reservoir is not managed.
    problem.CorrespondanceVarNativesVarOptim[0].NumeroDeVariablesDeNiveau[0] = -1;
    fill();

    BOOST_CHECK(RowsForOutput(table, "level_percentage").empty());
    BOOST_CHECK(RowsForOutput(table, "actual_inflows").empty());
}

BOOST_AUTO_TEST_CASE(actual_inflows_is_the_rounded_inflow_series)
{
    fill();

    const auto rows = RowsForOutput(table, "actual_inflows");
    BOOST_REQUIRE_EQUAL(rows.size(), 1);
    BOOST_CHECK_EQUAL(rows[0].component, "area1_hydro_storage");
    BOOST_CHECK_EQUAL(rows[0].value, 123.); // round(123.4)
}

BOOST_AUTO_TEST_CASE(actual_inflows_is_skipped_without_an_inflow_series)
{
    problem.CaracteristiquesHydrauliques[0].ApportNaturelHoraire.clear();
    fill();

    BOOST_CHECK(RowsForOutput(table, "actual_inflows").empty());
}

BOOST_AUTO_TEST_CASE(abs_flow_is_absolute_value_of_signed_flow)
{
    fill();

    const auto rows = RowsForOutput(table, "abs_flow");
    BOOST_REQUIRE_EQUAL(rows.size(), 2);
    BOOST_CHECK_EQUAL(FindRow(table, "abs_flow", "area1_area2")->value, 120.);
    BOOST_CHECK_EQUAL(FindRow(table, "abs_flow", "area2_area3")->value, 30.); // |-30|
}

BOOST_AUTO_TEST_CASE(minus_flow_is_the_negated_signed_flow)
{
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "minus_flow", "area1_area2")->value, -120.);
    BOOST_CHECK_EQUAL(FindRow(table, "minus_flow", "area2_area3")->value, 30.); // -(-30)
}

BOOST_AUTO_TEST_CASE(actual_loop_flow_reads_the_link_loop_flow_series)
{
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "actual_loop_flow", "area1_area2")->value, 15.);
    BOOST_CHECK_EQUAL(FindRow(table, "actual_loop_flow", "area2_area3")->value, -8.);
}

BOOST_AUTO_TEST_CASE(is_directly_congested_is_one_at_capacity_and_zero_below)
{
    // Link 0 carries flow 120 (direct direction), link 1 carries -30 (indirect
    // direction). With direct capacities 120 and 100 respectively, only link 0
    // is saturated in the direct direction.
    problem.ValeursDeNTC[0].ValeurDeNTCOrigineVersExtremite = {120., 100.};
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "is_directly_congested", "area1_area2")->value, 1.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_directly_congested", "area2_area3")->value, 0.);
}

BOOST_AUTO_TEST_CASE(is_indirectly_congested_compares_minus_flow_to_indirect_capacity)
{
    // Link 1's flow is -30: it saturates the indirect direction when the
    // indirect capacity is also 30. Link 0's flow is +120: it never saturates
    // the indirect direction.
    problem.ValeursDeNTC[0].ValeurDeNTCExtremiteVersOrigine = {200., 30.};
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "is_indirectly_congested", "area1_area2")->value, 0.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_indirectly_congested", "area2_area3")->value, 1.);
}

BOOST_AUTO_TEST_CASE(daily_snapshot_aligns_raw_and_derived_rows_with_weekly_inputs)
{
    problem.NombreDePasDeTemps = 168;
    problem.HeureDansLAnnee = 168;
    constexpr int dayTwo = 24;
    fillContext = FillContext{0, 0, 192, 192, 2};
    problem.OptimisationAuPasHebdomadaire = false;
    problem.weekInTheYear = 1;
    blockOrigin = LegacyBlockOrigin(problem, 1);

    problem.ConsommationsAbattues.resize(168, problem.ConsommationsAbattues[0]);
    problem.AllMustRunGeneration.resize(168, problem.AllMustRunGeneration[0]);
    problem.ConsommationsAbattues[dayTwo].ConsommationAbattueDuPays[0] = 900.;
    problem.AllMustRunGeneration[dayTwo].AllMustRunGenerationOfArea[0] = 100.;
    problem.CaracteristiquesHydrauliques[0].ApportNaturelHoraire.resize(168, 222.);
    for (auto& results: problem.ResultatsHoraires)
    {
        results.ValeursHorairesDENS.resize(168, 42.);
        results.ValeursHorairesDENS[0] = 1.; // read at the day-two index, not at pdt
        results.ValeursHorairesLmrViolations.resize(168, 0);
    }
    for (auto& entries: problem.InputGenerationOfArea)
    {
        for (auto& entry: entries)
        {
            entry.availablePower.resize(168, 75.);
            entry.availablePower[0] = 10.;
        }
    }
    auto& thermal = problem.PaliersThermiquesDuPays[0].PuissanceDisponibleEtCout[0];
    thermal.CoutMarginalDeProductionDuPalierThermique.resize(168, 0.);
    thermal.CoutMarginalDeProductionDuPalierThermique[dayTwo] = 40.;
    thermal.CoutMarginalDeProductionDuPalierThermique[0] = 1.;
    thermal.CoutHoraireDeProductionDuPalierThermiqueSansBruit.resize(168, 0.);
    thermal.CoutHoraireDeProductionDuPalierThermiqueSansBruit[dayTwo] = 20.;
    thermal.PuissanceDisponibleDuPalierThermique.resize(168, 4500.);
    thermal.PuissanceMinDuPalierThermique.resize(168, 500.);
    thermal.PuissanceMinDuPalierThermique[dayTwo] = 400.;

    problem.ValeursDeNTC.resize(168, problem.ValeursDeNTC[0]);
    problem.ValeursDeNTC[0].CapaciteEffectiveOrigineVersExtremite = {200., 200.};
    problem.ValeursDeNTC[0].CapaciteEffectiveExtremiteVersOrigine = {200., 200.};
    auto& ntc = problem.ValeursDeNTC[dayTwo];
    ntc.CapaciteEffectiveOrigineVersExtremite = {120., 200.};
    ntc.CapaciteEffectiveExtremiteVersOrigine = {200., 30.};
    ntc.ValeurDeLoopFlowOrigineVersExtremite = {25., -18.};

    auto& solved = *problem.ProblemeAResoudre;
    solved.LegacyVariablesInfo.resize(solved.NombreDeVariables);
    solved.LegacyVariablesInfo[directFlowLink0] = LegacyVariableInfo{.name = "DirectFlow",
                                                                     .component = "area1_area2",
                                                                     .timeIndex = 168};
    FillLegacySimulationTable(table,
                              problem,
                              {solved.X, solved.CoutsMarginauxDesContraintes},
                              fillContext,
                              LegacyNameMapper{},
                              blockOrigin);

    BOOST_CHECK_EQUAL(FindRow(table, "is_directly_congested", "area1_area2")->value, 1.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_indirectly_congested", "area2_area3")->value, 1.);
    BOOST_CHECK_EQUAL(FindRow(table, "actual_loop_flow", "area1_area2")->value, 25.);
    BOOST_CHECK_EQUAL(FindRow(table, "actual_loop_flow", "area2_area3")->value, -18.);
    for (const auto* output: {"flow", "abs_flow"})
    {
        const auto row = FindRow(table, output, "area1_area2");
        BOOST_REQUIRE(row.has_value());
        BOOST_CHECK_EQUAL(row->value, 120.);
        BOOST_CHECK_EQUAL(row->absoluteTimeIndex, "192");
        BOOST_CHECK_EQUAL(row->blockTimeIndex, "0");
    }
    BOOST_CHECK_EQUAL(FindRow(table, "actual_load", "area1_load")->value, 1000.);
    BOOST_CHECK_EQUAL(FindRow(table, "domestic_unsupplied_energy", "area1")->value, 42.);
    BOOST_CHECK_EQUAL(FindRow(table, "actual_inflows", "area1_hydro_storage")->value, 222.);
    BOOST_CHECK_EQUAL(FindRow(table, "generation_power", "area1_wind")->value, 75.);
    BOOST_CHECK_EQUAL(FindRow(table, "cluster_availability", "area1_thermal_cluster1")->value,
                      4500.);
    BOOST_CHECK_CLOSE(FindRow(table, "prop_cost", "area1_thermal_cluster1")->value,
                      40. * 3600.,
                      1e-9);
    // min_gen_power = min(3600, 400); profit = (10000 - 20) * (3600 - 400)
    BOOST_CHECK_CLOSE(FindRow(table, "min_gen_power", "area1_thermal_cluster1")->value, 400., 1e-9);
    BOOST_CHECK_CLOSE(FindRow(table, "profit", "area1_thermal_cluster1")->value,
                      9980. * 3200.,
                      1e-9);
}

BOOST_AUTO_TEST_CASE(congestion_fees_use_the_endpoint_area_prices)
{
    // Link 0: flow 120, price_in = area1 = 10000, price_out = area2 = 50,
    // delta = -9950. Link 1: flow -30, delta = 75 - 50 = 25.
    fill();

    BOOST_CHECK_CLOSE(FindRow(table, "abs_congestion_fee", "area1_area2")->value,
                      120. * 9950.,
                      1e-9);
    BOOST_CHECK_CLOSE(FindRow(table, "alg_congestion_fee", "area1_area2")->value,
                      120. * -9950.,
                      1e-9);
    BOOST_CHECK_CLOSE(FindRow(table, "abs_congestion_fee", "area2_area3")->value, 30. * 25., 1e-9);
    BOOST_CHECK_CLOSE(FindRow(table, "alg_congestion_fee", "area2_area3")->value, -30. * 25., 1e-9);
}

BOOST_AUTO_TEST_CASE(link_prop_cost_sums_direct_and_indirect_hurdle_costs)
{
    fill();

    const auto row = FindRow(table, "prop_cost", "area1_area2");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 0.5 * 120. + 0.7 * 0., 1e-9);
}

BOOST_AUTO_TEST_CASE(is_near_loss_of_load_is_skipped_without_unsupplied_variable)
{
    fill();

    // "area4" has a balance constraint but no UnsuppliedEnergy variable, so
    // its unsupplied energy cost is unknown: price only, no nearness flag.
    BOOST_CHECK_EQUAL(RowsForOutput(table, "is_near_loss_of_load").size(), 3);
    BOOST_CHECK(!FindRow(table, "is_near_loss_of_load", "area4").has_value());
}

BOOST_AUTO_TEST_CASE(capacity_shadow_price_is_the_absolute_flow_dissociation_dual)
{
    fill();

    const auto rows = RowsForOutput(table, "capacity_shadow_price");
    BOOST_REQUIRE_EQUAL(rows.size(), 1);
    BOOST_CHECK_EQUAL(rows[0].component, "area1_area2");
    BOOST_CHECK_EQUAL(rows[0].value, 3.); // |-3|
}

BOOST_AUTO_TEST_CASE(hurdle_cost_outputs_are_skipped_for_links_without_hurdle_costs)
{
    fill();

    // Link 1 is not managed with hurdle costs: no flow decomposition
    // variables, no FlowDissociation constraint.
    BOOST_CHECK(!FindRow(table, "prop_cost", "area2_area3").has_value());
    BOOST_CHECK(!FindRow(table, "capacity_shadow_price", "area2_area3").has_value());
}

// --- Suppression of the entire row set for a link flagged all-zero (both
// NTC directions zero across the whole study, point 3) by the precomputed
// analyzer.

BOOST_AUTO_TEST_CASE(link_outputs_are_entirely_suppressed_when_flagged_all_zero)
{
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setLinkAllZero(0, true); // area1_area2
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(!FindRow(table, "abs_flow", "area1_area2").has_value());
    BOOST_CHECK(!FindRow(table, "minus_flow", "area1_area2").has_value());
    BOOST_CHECK(!FindRow(table, "out_port.flow", "area1_area2").has_value());
    BOOST_CHECK(!FindRow(table, "in_port.flow", "area1_area2").has_value());
    BOOST_CHECK(!FindRow(table, "prop_cost", "area1_area2").has_value());
    BOOST_CHECK(!FindRow(table, "capacity_shadow_price", "area1_area2").has_value());
    // The other link (index 1) is unaffected.
    BOOST_CHECK(FindRow(table, "abs_flow", "area2_area3").has_value());
}

BOOST_AUTO_TEST_CASE(link_outputs_are_kept_when_the_all_zero_flag_is_false)
{
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setLinkAllZero(0, false);
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(FindRow(table, "abs_flow", "area1_area2").has_value());
}

BOOST_AUTO_TEST_CASE(hydro_shadow_price_is_the_final_stock_expression_dual)
{
    fill();

    const auto rows = RowsForOutput(table, "hydro_shadow_price");
    BOOST_REQUIRE_EQUAL(rows.size(), 1);
    BOOST_CHECK_EQUAL(rows[0].component, "area1_hydro_storage");
    BOOST_CHECK_EQUAL(rows[0].value, -42.);
    // Anchored on the last hour of the interval.
    BOOST_CHECK_EQUAL(rows[0].absoluteTimeIndex, "168");
}

BOOST_AUTO_TEST_CASE(hydro_shadow_price_is_skipped_without_accurate_water_value)
{
    problem.CaracteristiquesHydrauliques[0].AccurateWaterValue = false;
    fill();

    BOOST_CHECK(RowsForOutput(table, "hydro_shadow_price").empty());
}

BOOST_AUTO_TEST_CASE(bellman_value_is_the_negated_layer_costs_times_layer_storages)
{
    fill();

    const auto rows = RowsForOutput(table, "bellman_value");
    BOOST_REQUIRE_EQUAL(rows.size(), 1);
    BOOST_CHECK_EQUAL(rows[0].component, "area1");
    // -(-20 * 500 + -10 * 250) = 12500, the objective coefficients being
    // -WaterLayerValues.
    BOOST_CHECK_EQUAL(rows[0].value, 12500.);
    // Anchored on the last hour of the interval, like hydro_shadow_price.
    BOOST_CHECK_EQUAL(rows[0].absoluteTimeIndex, "168");
}

BOOST_AUTO_TEST_CASE(bellman_value_is_skipped_without_accurate_water_value)
{
    problem.CaracteristiquesHydrauliques[0].AccurateWaterValue = false;
    fill();

    BOOST_CHECK(RowsForOutput(table, "bellman_value").empty());
}

BOOST_AUTO_TEST_CASE(port_field_balance_price_mirrors_the_area_price)
{
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.price", "area1")->value, 10000.);
    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.price", "area2")->value, 50.);
    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.price", "area3")->value, 75.);
}

BOOST_AUTO_TEST_CASE(port_field_load_flow_is_minus_the_raw_load)
{
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.flow", "area1_load")->value, -(790. + 10.));
    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.flow", "area2_load")->value, -(500. + 0.));
    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.flow", "area3_load")->value, -(280. + 20.));
}

BOOST_AUTO_TEST_CASE(port_field_hydro_flow_is_generation_minus_pumping)
{
    fill();

    // Only area1 has hydro production variables: 700 generated, 100 pumped.
    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.flow", "area1_hydro_storage")->value, 600.);
    BOOST_CHECK(!FindRow(table, "balance_port.flow", "area2_hydro_storage").has_value());
    BOOST_CHECK(!FindRow(table, "balance_port.flow", "area3_hydro_storage").has_value());
}

BOOST_AUTO_TEST_CASE(port_field_hydro_flow_ignores_pumping_when_absent)
{
    for (auto& vars: problem.CorrespondanceVarNativesVarOptim)
    {
        vars.NumeroDeVariablesDePompage[0] = -1;
    }
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.flow", "area1_hydro_storage")->value, 700.);
}

// --- Suppression of the hydro balance_port.flow row when the reservoir is
// unmanaged AND its inflow series is entirely zero (point 2). Unlike
// level_percentage/actual_inflows (guarded by the HydroLevel variable, i.e.
// reservoirManagement alone), this row is anchored on HydProd, which exists
// independently of reservoir management: suppressing it needs both
// conditions, since a non-managed reservoir can still have legitimate
// turbine generation.

BOOST_AUTO_TEST_CASE(
  hydro_balance_port_flow_is_suppressed_when_reservoir_unmanaged_and_inflow_all_zero)
{
    problem.CaracteristiquesHydrauliques[0].SuiviNiveauHoraire = false;
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setHydroInflowAllZero(0, true);
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(!FindRow(table, "balance_port.flow", "area1_hydro_storage").has_value());
}

BOOST_AUTO_TEST_CASE(hydro_balance_port_flow_is_kept_when_reservoir_unmanaged_but_inflow_nonzero)
{
    problem.CaracteristiquesHydrauliques[0].SuiviNiveauHoraire = false;
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setHydroInflowAllZero(0, false);
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(FindRow(table, "balance_port.flow", "area1_hydro_storage").has_value());
}

BOOST_AUTO_TEST_CASE(hydro_balance_port_flow_is_kept_when_reservoir_managed_even_if_inflow_all_zero)
{
    problem.CaracteristiquesHydrauliques[0].SuiviNiveauHoraire = true;
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setHydroInflowAllZero(0, true);
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(FindRow(table, "balance_port.flow", "area1_hydro_storage").has_value());
}

BOOST_AUTO_TEST_CASE(port_field_link_flows_are_the_signed_flow_and_its_negation)
{
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "out_port.flow", "area1_area2")->value, 120.);
    BOOST_CHECK_EQUAL(FindRow(table, "in_port.flow", "area1_area2")->value, -120.);
    BOOST_CHECK_EQUAL(FindRow(table, "out_port.flow", "area2_area3")->value, -30.);
    BOOST_CHECK_EQUAL(FindRow(table, "in_port.flow", "area2_area3")->value, 30.);
}

BOOST_AUTO_TEST_CASE(port_field_flows_cover_thermal_storage_and_input_generation)
{
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.flow", "area1_thermal_cluster1")->value, 3600.);
    BOOST_CHECK_EQUAL(
      FindRow(table, "balance_port.flow", "area2_short_term_storage_battery1")->value,
      100. - 40.);
    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.flow", "area1_wind")->value, 320.);
    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.flow", "area1_combined_heat_power")->value,
                      12.5);
}

BOOST_AUTO_TEST_CASE(input_generation_emits_power_and_its_negation_per_component)
{
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "generation_power", "area1_wind")->value, 320.);
    BOOST_CHECK_EQUAL(FindRow(table, "minus_generation", "area1_wind")->value, -320.);
    BOOST_CHECK_EQUAL(FindRow(table, "generation_power", "area1_combined_heat_power")->value, 12.5);
    BOOST_CHECK_EQUAL(FindRow(table, "minus_generation", "area1_combined_heat_power")->value,
                      -12.5);
    // Areas without input series produce no rows.
    BOOST_CHECK_EQUAL(RowsForOutput(table, "generation_power").size(), 2);
}

BOOST_AUTO_TEST_CASE(input_generation_is_skipped_when_the_series_are_absent)
{
    problem.InputGenerationOfArea.clear();
    fill();

    BOOST_CHECK(RowsForOutput(table, "generation_power").empty());
    BOOST_CHECK(RowsForOutput(table, "minus_generation").empty());
}

// --- Suppression of rows for structurally inactive load / ROR / solar /
// wind / misc-gen components, driven by a study-wide, once-only precomputed
// InactiveComponentsAnalyzer (see docs/architecture/legacy-extra-outputs.md).
// The analyzer is null by default in this fixture: every test above keeps
// emitting every row unaffected, which is the regression this suite locks
// in for callers/fixtures that never pass an analyzer to AddLegacyExtraOutputs.

BOOST_AUTO_TEST_CASE(actual_load_and_load_balance_port_are_skipped_when_load_series_is_all_zero)
{
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setLoadAllZero(0, true); // area1
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(!FindRow(table, "actual_load", "area1_load").has_value());
    BOOST_CHECK(!FindRow(table, "balance_port.flow", "area1_load").has_value());
    // Only area1 is flagged: area2/area3 are unaffected.
    BOOST_CHECK(FindRow(table, "actual_load", "area2_load").has_value());
    BOOST_CHECK(FindRow(table, "actual_load", "area3_load").has_value());
}

BOOST_AUTO_TEST_CASE(actual_load_is_kept_when_the_all_zero_flag_is_false)
{
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setLoadAllZero(0, false); // explicit, same as the default
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(FindRow(table, "actual_load", "area1_load").has_value());
    BOOST_CHECK(FindRow(table, "balance_port.flow", "area1_load").has_value());
}

BOOST_AUTO_TEST_CASE(ror_generation_rows_are_skipped_when_ror_series_is_all_zero)
{
    problem.InputGenerationOfArea[0].push_back(
      {.componentName = "area1_run_of_river", .availablePower = {0.}});
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setRorAllZero(0, true);
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(!FindRow(table, "generation_power", "area1_run_of_river").has_value());
    BOOST_CHECK(!FindRow(table, "minus_generation", "area1_run_of_river").has_value());
    BOOST_CHECK(!FindRow(table, "balance_port.flow", "area1_run_of_river").has_value());
    // Unrelated components in the same area are unaffected.
    BOOST_CHECK(FindRow(table, "balance_port.flow", "area1_wind").has_value());
}

BOOST_AUTO_TEST_CASE(solar_generation_rows_are_skipped_when_solar_series_is_all_zero)
{
    problem.InputGenerationOfArea[0].push_back(
      {.componentName = "area1_solar", .availablePower = {0.}});
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setSolarAllZero(0, true);
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(!FindRow(table, "generation_power", "area1_solar").has_value());
    BOOST_CHECK(!FindRow(table, "minus_generation", "area1_solar").has_value());
    BOOST_CHECK(!FindRow(table, "balance_port.flow", "area1_solar").has_value());
}

BOOST_AUTO_TEST_CASE(wind_generation_rows_are_skipped_when_wind_series_is_all_zero)
{
    // The fixture already carries an "area1_wind" input-generation entry.
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setWindAllZero(0, true);
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(!FindRow(table, "generation_power", "area1_wind").has_value());
    BOOST_CHECK(!FindRow(table, "minus_generation", "area1_wind").has_value());
    BOOST_CHECK(!FindRow(table, "balance_port.flow", "area1_wind").has_value());
    // The sibling misc-gen entry ("area1_combined_heat_power") is unaffected.
    BOOST_CHECK(FindRow(table, "generation_power", "area1_combined_heat_power").has_value());
}

BOOST_AUTO_TEST_CASE(misc_gen_component_is_skipped_when_its_own_column_series_is_all_zero)
{
    // The fixture already carries one misc-gen entry, "area1_combined_heat_power",
    // conventionally column 0.
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setMiscGenColumnAllZero(0, 0, true);
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(!FindRow(table, "generation_power", "area1_combined_heat_power").has_value());
    BOOST_CHECK(!FindRow(table, "minus_generation", "area1_combined_heat_power").has_value());
    BOOST_CHECK(!FindRow(table, "balance_port.flow", "area1_combined_heat_power").has_value());
}

BOOST_AUTO_TEST_CASE(misc_gen_columns_are_suppressed_independently_of_each_other)
{
    // A second misc-gen entry, conventionally column 1 ("area1_biomass"),
    // stays active while column 0 is flagged all-zero: each of the 8
    // misc-gen sub-components is suppressed independently.
    problem.InputGenerationOfArea[0].push_back(
      {.componentName = "area1_biomass", .availablePower = {42.}});
    auto analyzer = std::make_shared<Antares::Data::InactiveComponentsAnalyzer>();
    analyzer->setMiscGenColumnAllZero(0, 0, true); // combined_heat_power only
    inactiveComponents = analyzer;
    fill();

    BOOST_CHECK(!FindRow(table, "generation_power", "area1_combined_heat_power").has_value());
    BOOST_CHECK(FindRow(table, "generation_power", "area1_biomass").has_value());
}

BOOST_AUTO_TEST_CASE(storage_profit_is_net_withdrawal_times_area_price)
{
    fill();

    // battery1 is in area2 (price 50): floor((100 - 40) * 50 + 0.5) = 3000.
    const auto row = FindRow(table, "profit", "area2_short_term_storage_battery1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_EQUAL(row->value, 3000.);
}

BOOST_AUTO_TEST_CASE(storage_profit_is_rounded_to_the_nearest_integer)
{
    // (100.01 - 40) * 50 = 3000.5, rounded up by the floor(x + 0.5) formula.
    problem.ProblemeAResoudre->X[stsWithdrawal] = 100.01;
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "profit", "area2_short_term_storage_battery1")->value, 3001.);
}

BOOST_AUTO_TEST_CASE(storage_profit_is_negative_when_injecting_at_positive_price)
{
    problem.ProblemeAResoudre->X[stsWithdrawal] = 10.;
    fill();

    // floor((10 - 40) * 50 + 0.5) = -1500.
    BOOST_CHECK_EQUAL(FindRow(table, "profit", "area2_short_term_storage_battery1")->value, -1500.);
}

BOOST_AUTO_TEST_CASE(emissions_are_generation_power_times_each_factor)
{
    fill();

    // generation_power = 3600.
    BOOST_CHECK_CLOSE(FindRow(table, "co2_emissions", "area1_thermal_cluster1")->value,
                      3600. * 0.5,
                      1e-9);
    BOOST_CHECK_CLOSE(FindRow(table, "nox_emissions", "area1_thermal_cluster1")->value,
                      3600. * 0.01,
                      1e-9);
    BOOST_CHECK_CLOSE(FindRow(table, "op5_emissions", "area1_thermal_cluster1")->value,
                      3600. * 2.,
                      1e-9);
    // A pollutant with a zero factor still gets a row, valued 0.
    const auto so2 = FindRow(table, "so2_emissions", "area1_thermal_cluster1");
    BOOST_REQUIRE(so2.has_value());
    BOOST_CHECK_EQUAL(so2->value, 0.);
}

BOOST_AUTO_TEST_CASE(emissions_emit_one_row_per_pollutant)
{
    fill();

    // One row per pollutant in Pollutant::PollutantEnum, all on "cluster1".
    BOOST_CHECK_EQUAL(RowsForOutput(table, "co2_emissions").size(), 1);
    std::size_t emissionRows = 0;
    const auto& cols = table.columns();
    for (size_t i = 0; i < table.rowCount(); ++i)
    {
        const auto out = cols[2]->toString(i);
        if (out.size() > 10 && out.substr(out.size() - 10) == "_emissions")
        {
            ++emissionRows;
        }
    }
    BOOST_CHECK_EQUAL(emissionRows,
                      static_cast<std::size_t>(Antares::Data::Pollutant::POLLUTANT_MAX));
}

BOOST_AUTO_TEST_CASE(thermal_margins_are_derived_from_availability_and_generation)
{
    // availability=4000, unitSize=900, minStablePower=300, minGenPower=500,
    // generation_power = 3600.
    // cluster_availability = max(4000, 300*ceil(4000/900)=300*5=1500) = 4000.
    fill();

    BOOST_CHECK_CLOSE(FindRow(table, "cluster_availability", "area1_thermal_cluster1")->value,
                      4000.,
                      1e-9);
    BOOST_CHECK_CLOSE(FindRow(table, "up_margin", "area1_thermal_cluster1")->value,
                      4000. - 3600.,
                      1e-9);
    BOOST_CHECK_CLOSE(FindRow(table, "min_gen_power", "area1_thermal_cluster1")->value,
                      500.,
                      1e-9); // min(3600, 500)
    BOOST_CHECK_CLOSE(FindRow(table, "down_margin", "area1_thermal_cluster1")->value,
                      3600. - 500.,
                      1e-9);
}

BOOST_AUTO_TEST_CASE(cluster_availability_takes_the_unit_floor_when_it_dominates)
{
    // availability=250, unitSize=100, minStablePower=200:
    // cluster_availability = max(250, 200*ceil(250/100)=200*3=600) = 600.
    auto& paliers = problem.PaliersThermiquesDuPays[0];
    paliers.PuissanceDisponibleEtCout[0].PuissanceDisponibleDuPalierThermique = {250.};
    paliers.TailleUnitaireDUnGroupeDuPalierThermique = {100.};
    paliers.PminDuPalierThermiquePendantUneHeure = {200.};
    fill();

    BOOST_CHECK_CLOSE(FindRow(table, "cluster_availability", "area1_thermal_cluster1")->value,
                      600.,
                      1e-9);
}

BOOST_AUTO_TEST_CASE(cluster_availability_ignores_the_unit_floor_when_unit_size_is_zero)
{
    // A zero unit size would divide by zero in the floor term; it is treated as
    // no floor, so cluster_availability is just the availability.
    auto& paliers = problem.PaliersThermiquesDuPays[0];
    paliers.PuissanceDisponibleEtCout[0].PuissanceDisponibleDuPalierThermique = {250.};
    paliers.TailleUnitaireDUnGroupeDuPalierThermique = {0.};
    paliers.PminDuPalierThermiquePendantUneHeure = {200.};
    fill();

    BOOST_CHECK_CLOSE(FindRow(table, "cluster_availability", "area1_thermal_cluster1")->value,
                      250.,
                      1e-9);
}

BOOST_AUTO_TEST_CASE(profit_is_margin_price_times_generation_above_the_min_gen_floor)
{
    // area1 price = -(-10000) = 10000; unperturbed market bid cost = 30;
    // generation_power = 3600; min_gen_power floor = 500.
    // profit = (10000 - 30) * max(3600 - 500, 0) = 9970 * 3100.
    fill();

    const auto row = FindRow(table, "profit", "area1_thermal_cluster1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 9970. * 3100., 1e-9);
}

BOOST_AUTO_TEST_CASE(profit_is_zero_when_generation_does_not_exceed_the_floor)
{
    // A floor above the generation clamps the dispatchable quantity to zero.
    problem.PaliersThermiquesDuPays[0].PuissanceDisponibleEtCout[0].PuissanceMinDuPalierThermique
      = {5000.};
    fill();

    const auto row = FindRow(table, "profit", "area1_thermal_cluster1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_EQUAL(row->value, 0.);
}

BOOST_AUTO_TEST_CASE(actual_num_units_on_is_ceil_of_nodu)
{
    fill();

    const auto rows = RowsForOutput(table, "actual_num_units_on");
    BOOST_REQUIRE_EQUAL(rows.size(), 1);
    BOOST_CHECK_EQUAL(rows[0].component, "area1_thermal_cluster1");
    BOOST_CHECK_EQUAL(rows[0].value, 3.); // ceil(2.3)
}

BOOST_AUTO_TEST_CASE(non_prop_cost_has_no_startup_term_at_the_first_hour)
{
    // At the first hour of the interval the previous NODU is not part of this
    // solution, so the start-up term is dropped:
    // non_prop_cost = fixed_cost * ceil(NODU) = 100 * 3.
    fill();

    const auto row = FindRow(table, "non_prop_cost", "area1_thermal_cluster1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 100. * 3., 1e-9);
}

BOOST_AUTO_TEST_CASE(fast_mode_rebuilds_num_units_on_from_generation_and_the_min_gen_bound)
{
    // The NODU variables only exist in "not fast" mode; the count is rebuilt
    // from the dispatched power and the lower bound of the production variable:
    // max(min(floor(min_gen / pmin_of_a_unit), ceil(available / unit_size)),
    //     ceil(generation / unit_size))
    // = max(min(floor(500 / 300), ceil(4000 / 900)), ceil(3600 / 900))
    // = max(min(1, 5), 4) = 4.
    problem.OptimisationNotFastMode = false;
    fill();

    const auto rows = RowsForOutput(table, "actual_num_units_on");
    BOOST_REQUIRE_EQUAL(rows.size(), 1);
    BOOST_CHECK_EQUAL(rows[0].component, "area1_thermal_cluster1");
    BOOST_CHECK_EQUAL(rows[0].value, 4.);
}

BOOST_AUTO_TEST_CASE(reserve_imbalance_cost_is_emitted)
{
    // area1 "Res_1": spillageCost(200) * excess(15) + unsuppliedCost(8000)
    // * unsatisfied(5) = 3000 + 40000.
    fill();

    const auto area1 = FindRow(table, "reserve_imbalance_cost_Res_1", "area1");
    BOOST_REQUIRE(area1.has_value());
    BOOST_CHECK_CLOSE(area1->value, 200. * 15. + 8000. * 5., 1e-9);

    // area2 "Res_Down": spillageCost(150) * excess(2) + unsuppliedCost(9000)
    // * unsatisfied(6) = 300 + 54000.
    const auto area2 = FindRow(table, "reserve_imbalance_cost_Res_Down", "area2");
    BOOST_REQUIRE(area2.has_value());
    BOOST_CHECK_CLOSE(area2->value, 150. * 2. + 9000. * 6., 1e-9);
}

BOOST_AUTO_TEST_CASE(reserve_participation_cost_thermal_up_includes_the_off_term)
{
    // "Res_1" is an UP reserve so the off-units term applies: participationCost
    // (10) * running(20) + participationCostOff(15) * off(10) = 350.
    fill();

    const auto row = FindRow(table, "reserve_participation_cost_Res_1", "area1_thermal_cluster1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 10. * 20. + 15. * 10., 1e-9);
}

BOOST_AUTO_TEST_CASE(reserve_participation_cost_hydro_is_emitted_on_the_hydro_storage)
{
    // "Res_1" hydro participation uses the published directional quantity.
    fill();

    const auto row = FindRow(table, "reserve_participation_cost_Res_1", "area1_hydro_storage");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 5. * 3., 1e-9);
}

BOOST_AUTO_TEST_CASE(reserve_participation_cost_storage_down_drops_the_off_term)
{
    // "Res_Down" is a DOWN reserve served by battery1. The directional
    // published quantity is used, and DOWN reserves have no off-units term.
    fill();

    const auto row = FindRow(table,
                             "reserve_participation_cost_Res_Down",
                             "area2_short_term_storage_battery1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 25. * 5., 1e-9);
}

BOOST_AUTO_TEST_CASE(fast_mode_num_units_on_follows_the_min_gen_bound_when_it_is_the_binding_one)
{
    // A min-generation bound of 2700 MW keeps 9 units on, more than the 4 the
    // generation alone requires, but the availability only carries 5.
    problem.OptimisationNotFastMode = false;
    problem.PaliersThermiquesDuPays[0].PuissanceDisponibleEtCout[0].PuissanceMinDuPalierThermique
      = {2700.};
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "actual_num_units_on", "area1_thermal_cluster1")->value, 5.);
}

BOOST_AUTO_TEST_CASE(fast_mode_num_units_on_is_zero_without_generation)
{
    problem.OptimisationNotFastMode = false;
    problem.ProblemeAResoudre->X[dispatchableProduction] = 0.;
    fill();

    BOOST_CHECK_EQUAL(FindRow(table, "actual_num_units_on", "area1_thermal_cluster1")->value, 0.);
}

BOOST_AUTO_TEST_CASE(fast_mode_non_prop_cost_uses_the_cluster_unit_commitment_costs)
{
    // No NODU variable to read the objective coefficients from: the fixed cost
    // comes from the cluster data. non_prop_cost = 120 * 4 at the first hour,
    // where the start-up term is dropped.
    problem.OptimisationNotFastMode = false;
    fill();

    const auto row = FindRow(table, "non_prop_cost", "area1_thermal_cluster1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 120. * 4., 1e-9);
}

BOOST_AUTO_TEST_CASE(no_other_rows_are_emitted)
{
    fill();

    // Areas: 3 x (imbalance_cost, is_significant_loss_of_load,
    //             is_loss_of_load, actual_load, price,
    //             is_near_loss_of_load, domestic_unsupplied_energy,
    //             is_local_matching_rule_violated) + area1's
    //             level_percentage and actual_inflows              = 26
    // Thermal: prop_cost + 13 emissions + 4 margins + profit
    //          + actual_num_units_on + non_prop_cost              = 21
    // Links: link 0 (abs_flow, minus_flow, actual_loop_flow, 2 congestion
    //        indicators, 2 congestion fees, prop_cost,
    //        capacity_shadow_price) = 9; link 1 without the hurdle-cost
    //        outputs = 7                                          = 16
    // Short-term storage: battery1's profit                       = 1
    // Input generation: 2 area1 components x (generation_power,
    //                    minus_generation, balance_port.flow)      = 6
    // Port fields: 3 balance_port.price + 3 {area}_load flows
    //              + area1_hydro_storage flow + 2 links x
    //              (out_port.flow, in_port.flow) + cluster1 and
    //              battery1 flows                                  = 13
    // Weekly: area1's hydro_shadow_price and bellman_value        = 2
    // Reserves: area1 "Res_1" (imbalance_cost + thermal participation
    //           + hydro participation) and area2 "Res_Down"
    //           (imbalance_cost + battery1 participation)         = 5
    BOOST_CHECK_EQUAL(table.rowCount(), 26 + 21 + 16 + 1 + 6 + 13 + 2 + 5);
}

// Wires the result addresses the way OPT_InitialiserLesBornesDesVariablesDuProblemeLineaire
// does for the quantities post-processing moves, so the fixture can be mutated
// the way remix hydro / the adequacy patch mutate a solved week.
void wireResultAddresses(PROBLEME_HEBDO& problem)
{
    problem.OptimisationAuPasHebdomadaire = true;
    problem.HeureDansLAnnee = 168;

    auto& solved = *problem.ProblemeAResoudre;
    solved.LegacyVariablesInfo.assign(solved.NombreDeVariables, std::nullopt);
    solved.AdresseOuPlacerLaValeurDesVariablesOptimisees.assign(solved.NombreDeVariables, nullptr);
    solved.AdresseOuPlacerLaValeurDesCoutsMarginaux.assign(solved.NombreDeContraintes, nullptr);

    problem.ResultatsHoraires.resize(problem.NombreDePays);
    for (auto& hourlyResults: problem.ResultatsHoraires)
    {
        hourlyResults.ValeursHorairesDeDefaillancePositive.assign(1, 0.);
        hourlyResults.CoutsMarginauxHoraires.assign(1, 0.);
    }

    for (auto& hourlyResults: problem.ResultatsHoraires)
    {
        hourlyResults.ValeursHorairesDeDefaillancePositive.assign(1, 0.);
        hourlyResults.CoutsMarginauxHoraires.assign(1, 0.);
        hourlyResults.ValeursHorairesDENS.assign(1, 0.);
        hourlyResults.ValeursHorairesLmrViolations.assign(1, 0);
    }

    problem.ResultatsHoraires[0].HydroUsage.resize(1);
    problem.ResultatsHoraires[0].HydroUsage[0].reserveParticipationOfCluster = {0.};
    problem.ResultatsHoraires[1].ShortTermStorageReserves = std::vector<RESULTSRESERVES>(1);
    problem.ResultatsHoraires[1].ShortTermStorageReserves->at(0).reserveParticipationOfCluster = {
      0.};
    problem.ValeursDeNTC[0].ValeurDuFlux.assign(problem.NombreDInterconnexions, 0.);

    solved.AdresseOuPlacerLaValeurDesVariablesOptimisees[unsuppliedArea1]
      = &problem.ResultatsHoraires[0].ValeursHorairesDeDefaillancePositive[0];
    solved.AdresseOuPlacerLaValeurDesVariablesOptimisees[reserveHydroStore]
      = &problem.ResultatsHoraires[0].HydroUsage[0].reserveParticipationOfCluster->at(0);
    solved.AdresseOuPlacerLaValeurDesVariablesOptimisees[reserveSTSStore]
      = &problem.ResultatsHoraires[1]
           .ShortTermStorageReserves->at(0)
           .reserveParticipationOfCluster->at(0);
    solved.AdresseOuPlacerLaValeurDesVariablesOptimisees[directFlowLink0] = &problem.ValeursDeNTC[0]
                                                                               .ValeurDuFlux[0];
    solved.AdresseOuPlacerLaValeurDesCoutsMarginaux[balanceArea1] = &problem.ResultatsHoraires[0]
                                                                       .CoutsMarginauxHoraires[0];

    // Publish the solved values, as OPT_AppelDuSimplexe does right after the solve.
    problem.ResultatsHoraires[0].ValeursHorairesDeDefaillancePositive[0] = solved
                                                                             .X[unsuppliedArea1];
    problem.ValeursDeNTC[0].ValeurDuFlux[0] = solved.X[directFlowLink0];
    problem.ResultatsHoraires[0].CoutsMarginauxHoraires[0] = solved.CoutsMarginauxDesContraintes
                                                               [balanceArea1];

    solved.LegacyVariablesInfo[unsuppliedArea1] = LegacyVariableInfo{.name = "UnsuppliedEnergy",
                                                                     .component = "area1",
                                                                     .timeIndex = 168};
}

BOOST_AUTO_TEST_CASE(post_process_dump_reads_results_mutated_after_the_solve)
{
    wireResultAddresses(problem);

    // Remix hydro shaves the peak: 32 MW of the shortfall are served by storage.
    problem.ResultatsHoraires[0].ValeursHorairesDeDefaillancePositive[0] = 20.;
    // The adequacy patch reprices the hour at the area's unsupplied energy cost.
    problem.ResultatsHoraires[0].CoutsMarginauxHoraires[0] = -9500.;

    DumpSimulationTableAfterPostProcess(table, problem, fillContext, blockOrigin);

    // Raw row: the recorded variable now carries the post-processed value, not X.
    const auto raw = FindRow(table, "unsupplied_energy", "area1");
    BOOST_REQUIRE(raw.has_value());
    BOOST_CHECK_CLOSE(raw->value, 20., 1e-9);

    // Derived rows are recomputed from the refreshed solution: imbalance_cost is
    // spillCost * spilled + unsuppliedCost * unsupplied.
    const auto imbalance = FindRow(table, "imbalance_cost", "area1");
    BOOST_REQUIRE(imbalance.has_value());
    BOOST_CHECK_CLOSE(imbalance->value, 3. * 7. + 9500. * 20., 1e-9);

    // ... and price follows the repriced dual, negated.
    const auto price = FindRow(table, "price", "area1");
    BOOST_REQUIRE(price.has_value());
    BOOST_CHECK_CLOSE(price->value, 9500., 1e-9);
}

BOOST_AUTO_TEST_CASE(post_process_dump_reflects_threshold_zeroed_ens_and_restored_price)
{
    wireResultAddresses(problem);
    problem.ResultatsHoraires[0].ValeursHorairesDeDefaillancePositive[0] = 0.;
    problem.ResultatsHoraires[0].CoutsMarginauxHoraires[0] = -40.;
    DumpSimulationTableAfterPostProcess(table, problem, fillContext, blockOrigin);
    BOOST_CHECK_EQUAL(FindRow(table, "unsupplied_energy", "area1")->value, 0.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_loss_of_load", "area1")->value, 0.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_significant_loss_of_load", "area1")->value, 0.);
    BOOST_CHECK_EQUAL(FindRow(table, "is_near_loss_of_load", "area1")->value, 0.);
    BOOST_CHECK_EQUAL(FindRow(table, "imbalance_cost", "area1")->value, 3. * 7.);
    BOOST_CHECK_EQUAL(FindRow(table, "price", "area1")->value, 40.);
    BOOST_CHECK_EQUAL(FindRow(table, "balance_port.price", "area1")->value, 40.);
}

BOOST_AUTO_TEST_CASE(post_process_dump_uses_published_reserve_participation)
{
    wireResultAddresses(problem);

    problem.ResultatsHoraires[0].HydroUsage[0].reserveParticipationOfCluster->at(0) = 11.;
    problem.ResultatsHoraires[1].ShortTermStorageReserves->at(0).reserveParticipationOfCluster->at(
      0)
      = 13.;

    DumpSimulationTableAfterPostProcess(table, problem, fillContext, blockOrigin);

    const auto hydro = FindRow(table, "reserve_participation_cost_Res_1", "area1_hydro_storage");
    BOOST_REQUIRE(hydro.has_value());
    BOOST_CHECK_CLOSE(hydro->value, 5. * 11., 1e-9);

    const auto storage = FindRow(table,
                                 "reserve_participation_cost_Res_Down",
                                 "area2_short_term_storage_battery1");
    BOOST_REQUIRE(storage.has_value());
    BOOST_CHECK_CLOSE(storage->value, 25. * 13., 1e-9);
}

BOOST_AUTO_TEST_CASE(adequacy_patch_domestic_unsupplied_energy_emits_zero_by_default)
{
    fill();

    const auto rows = RowsForOutput(table, "domestic_unsupplied_energy");
    BOOST_REQUIRE_EQUAL(rows.size(), 3u); // one per area
    for (const auto& row: rows)
    {
        BOOST_CHECK_CLOSE(row.value, 0., 1e-9);
    }
}

BOOST_AUTO_TEST_CASE(adequacy_patch_lmr_violation_emits_zero_by_default)
{
    fill();

    const auto rows = RowsForOutput(table, "is_local_matching_rule_violated");
    BOOST_REQUIRE_EQUAL(rows.size(), 3u); // one per area
    for (const auto& row: rows)
    {
        BOOST_CHECK_CLOSE(row.value, 0., 1e-9);
    }
}

BOOST_AUTO_TEST_CASE(adequacy_patch_outputs_reflect_nonzero_values)
{
    // Set non-zero values for area1 (index 0)
    problem.ResultatsHoraires[0].ValeursHorairesDENS[0] = 42.5;
    problem.ResultatsHoraires[0].ValeursHorairesLmrViolations[0] = 1;

    fill();

    const auto dens = FindRow(table, "domestic_unsupplied_energy", "area1");
    BOOST_REQUIRE(dens.has_value());
    BOOST_CHECK_CLOSE(dens->value, 42.5, 1e-9);

    const auto lmr = FindRow(table, "is_local_matching_rule_violated", "area1");
    BOOST_REQUIRE(lmr.has_value());
    BOOST_CHECK_CLOSE(lmr->value, 1., 1e-9);

    // area2 remains zero
    const auto dens2 = FindRow(table, "domestic_unsupplied_energy", "area2");
    BOOST_REQUIRE(dens2.has_value());
    BOOST_CHECK_CLOSE(dens2->value, 0., 1e-9);
}

BOOST_AUTO_TEST_CASE(post_process_dump_leaves_the_solver_state_untouched)
{
    wireResultAddresses(problem);
    const auto& solved = *problem.ProblemeAResoudre;
    const std::vector<double> xBefore = solved.X;
    const std::vector<double> dualsBefore = solved.CoutsMarginauxDesContraintes;

    problem.ResultatsHoraires[0].ValeursHorairesDeDefaillancePositive[0] = 20.;
    problem.ResultatsHoraires[0].CoutsMarginauxHoraires[0] = -9500.;

    DumpSimulationTableAfterPostProcess(table, problem, fillContext, blockOrigin);

    BOOST_CHECK(solved.X == xBefore);
    BOOST_CHECK(solved.CoutsMarginauxDesContraintes == dualsBefore);
    // Specifically, the refreshed entries are back to what the optimizer left.
    BOOST_CHECK_CLOSE(solved.X[unsuppliedArea1], 52., 1e-9);
    BOOST_CHECK_CLOSE(solved.CoutsMarginauxDesContraintes[balanceArea1], -10000., 1e-9);
}

BOOST_AUTO_TEST_CASE(post_process_dump_is_skipped_when_the_optimization_range_is_daily)
{
    wireResultAddresses(problem);
    problem.OptimisationAuPasHebdomadaire = false;
    problem.ResultatsHoraires[0].ValeursHorairesDeDefaillancePositive[0] = 20.;

    DumpSimulationTableAfterPostProcess(table, problem, fillContext, blockOrigin);

    BOOST_CHECK_EQUAL(table.rowCount(), 0u);
}

BOOST_AUTO_TEST_CASE(weekly_block_origin_is_the_week_counter_and_its_first_hour)
{
    // simulation.start = 8: the first simulated week starts at hour 168.
    problem.OptimisationAuPasHebdomadaire = true;
    problem.weekInTheYear = 0;
    problem.HeureDansLAnnee = 168;
    const auto origin = LegacyBlockOrigin(problem, 0);
    BOOST_CHECK_EQUAL(origin.block, 0u);
    BOOST_CHECK_EQUAL(origin.firstTimeStep, 168u);

    problem.weekInTheYear = 3;
    problem.HeureDansLAnnee = 3 * 168 + 24;
    BOOST_CHECK_EQUAL(LegacyBlockOrigin(problem, 0).block, 3u);
    BOOST_CHECK_EQUAL(LegacyBlockOrigin(problem, 0).firstTimeStep, 3u * 168 + 24);
}

BOOST_AUTO_TEST_CASE(daily_block_origin_is_a_distinct_block_for_each_day)
{
    problem.OptimisationAuPasHebdomadaire = false;
    problem.weekInTheYear = 2;
    problem.HeureDansLAnnee = 2 * 168;
    for (int day = 0; day < 7; ++day)
    {
        const auto origin = LegacyBlockOrigin(problem, day);
        BOOST_CHECK_EQUAL(origin.block, 14u + static_cast<unsigned>(day));
        BOOST_CHECK_EQUAL(origin.firstTimeStep, 2u * 168 + 24u * static_cast<unsigned>(day));
    }
}

BOOST_AUTO_TEST_CASE(rows_use_the_real_hour_when_the_simulation_does_not_start_on_day_one)
{
    // simulation.start = 8: first simulated week (w = 0) starts at real hour 168.
    wireResultAddresses(problem);
    problem.weekInTheYear = 0;
    problem.ProblemeAResoudre->LegacyVariablesInfo[unsuppliedArea1]->timeIndex = 0; // 168 w + pdt
    blockOrigin = LegacyBlockOrigin(problem, 0);

    DumpSimulationTableAfterPostProcess(table, problem, fillContext, blockOrigin);

    for (const auto* output: {"unsupplied_energy", "imbalance_cost"})
    {
        const auto row = FindRow(table, output, "area1");
        BOOST_REQUIRE(row.has_value());
        BOOST_CHECK_EQUAL(row->block, "0");
        BOOST_CHECK_EQUAL(row->blockTimeIndex, "0");
        BOOST_CHECK_EQUAL(row->absoluteTimeIndex, "168");
    }
}

BOOST_AUTO_TEST_CASE(raw_rows_recover_the_step_of_a_later_week)
{
    // Week w = 3 of a simulation starting on day 1: hour 504 is its first hour, and the
    // variable name carries 168 w + pdt, here pdt = 5.
    wireResultAddresses(problem);
    problem.weekInTheYear = 3;
    problem.HeureDansLAnnee = 3 * 168;
    problem.ProblemeAResoudre->LegacyVariablesInfo[unsuppliedArea1]->timeIndex = 3 * 168 + 5;
    fillContext = FillContext{0, 167, 3 * 168, 4 * 168 - 1, 2};
    blockOrigin = LegacyBlockOrigin(problem, 0);

    DumpSimulationTableAfterPostProcess(table, problem, fillContext, blockOrigin);

    const auto row = FindRow(table, "unsupplied_energy", "area1");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_EQUAL(row->block, "3");
    BOOST_CHECK_EQUAL(row->blockTimeIndex, "5");
    BOOST_CHECK_EQUAL(row->absoluteTimeIndex, "509");
}

BOOST_AUTO_TEST_SUITE_END()

// Two-hour problem: the second hour exercises the cross-hour startup term of
// non_prop_cost.
BOOST_AUTO_TEST_CASE(non_prop_cost_adds_startup_cost_for_units_started_since_t_minus_one)
{
    Fixture fixture(/*nbPdt=*/2);
    // Hour 0: ceil(2.3) = 3 units on. Hour 1: ceil(4.2) = 5 units on, so 2
    // units started, each at startup cost 5000; fixed cost 100 per unit on.
    fixture.problem.ProblemeAResoudre->X[variablesPerHour + nodu] = 4.2;
    fixture.fill();

    const auto row = FindRowAt(fixture.table, "non_prop_cost", "area1_thermal_cluster1", "169");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 5000. * 2. + 100. * 5., 1e-9);
}

BOOST_AUTO_TEST_CASE(fast_mode_non_prop_cost_compares_the_rebuilt_counts_of_both_hours)
{
    Fixture fixture(/*nbPdt=*/2);
    fixture.problem.OptimisationNotFastMode = false;
    // Hour 0: ceil(3600 / 900) = 4 units on. Hour 1: ceil(4000 / 900) = 5, so
    // one unit started at the cluster's startup cost 6000; fixed cost 120 per
    // unit on.
    fixture.problem.ProblemeAResoudre->X[variablesPerHour + dispatchableProduction] = 4000.;
    fixture.fill();

    const auto row = FindRowAt(fixture.table, "non_prop_cost", "area1_thermal_cluster1", "169");
    BOOST_REQUIRE(row.has_value());
    BOOST_CHECK_CLOSE(row->value, 6000. * 1. + 120. * 5., 1e-9);
}
