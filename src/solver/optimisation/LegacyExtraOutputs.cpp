// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/optimisation/LegacyExtraOutputs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include <antares/utils/utils.h>
#include "antares/io/outputs/SimulationTableGenerator.h"
#include "antares/solver/optimisation/HebdoAreaPriceProvider.h"
#include "antares/solver/optimisation/opt_rename_problem.h"
#include "antares/solver/optimisation/opt_structure_probleme_a_resoudre.h"
#include "antares/solver/optimisation/variables/VariableManagerUtils.h"
#include "antares/solver/simulation/sim_structure_probleme_economique.h"
#include "antares/study/InactiveComponentsAnalyzer.h"

using Antares::IO::Outputs::BlockOrigin;
using Antares::IO::Outputs::SimulationTable;
using Antares::IO::Outputs::toTimeBlock;
using Antares::LinearProblem::Api::FillContext;

namespace Antares::Optimization
{

using Data::InactiveComponentsAnalyzer;

namespace
{
// Emission extra-output IDs, ordered to match Antares::Data::Pollutant::PollutantEnum
// so each pollutant's factor (read by ordinal from the cluster data) maps to its row.
constexpr std::array<const char*, Data::Pollutant::POLLUTANT_MAX> emissionOutputNames = {
  "co2_emissions",
  "nh3_emissions",
  "so2_emissions",
  "nox_emissions",
  "pm2_5_emissions",
  "pm5_emissions",
  "pm10_emissions",
  "nmvoc_emissions",
  "op1_emissions",
  "op2_emissions",
  "op3_emissions",
  "op4_emissions",
  "op5_emissions"};

class LegacyExtraOutputEmitter
{
public:
    LegacyExtraOutputEmitter(SimulationTable& simulationTable,
                             PROBLEME_HEBDO& problemeHebdo,
                             const LegacySolution& solution,
                             const FillContext& fillContext,
                             const BlockOrigin& blockOrigin,
                             const InactiveComponentsAnalyzer* inactiveComponents):
        table_(simulationTable),
        problemeHebdo_(problemeHebdo),
        problem_(*problemeHebdo.ProblemeAResoudre),
        primal_(solution.primal),
        duals_(solution.duals),
        variableManager_(VariableManagerFromProblemHebdo(&problemeHebdo)),
        fillContext_(fillContext),
        blockOrigin_(blockOrigin),
        inactiveComponents_(inactiveComponents)
    {
        // Component names are used for every time step of the week: build them
        // once instead of re-concatenating them on each hourly call.
        areaNames_.reserve(problemeHebdo.NombreDePays);
        hydroStorageNames_.reserve(problemeHebdo.NombreDePays);
        thermalNames_.reserve(problemeHebdo.NombreDePays);
        for (uint32_t pays = 0; pays < problemeHebdo.NombreDePays; ++pays)
        {
            const std::string area = Antares::SanitizeId(problemeHebdo.NomsDesPays[pays]);
            areaNames_.push_back(area);
            hydroStorageNames_.push_back(area + "_hydro_storage");

            const PALIERS_THERMIQUES& paliers = problemeHebdo.PaliersThermiquesDuPays[pays];
            auto& clusterNames = thermalNames_.emplace_back();
            clusterNames.reserve(paliers.NombreDePaliersThermiques);
            for (int index = 0; index < paliers.NombreDePaliersThermiques; ++index)
            {
                clusterNames.push_back(
                  area + "_thermal_"
                  + Antares::SanitizeId(paliers.NomsDesPaliersThermiques[index]));
            }
        }

        linkNames_.reserve(problemeHebdo.NombreDInterconnexions);
        for (uint32_t interco = 0; interco < problemeHebdo.NombreDInterconnexions; ++interco)
        {
            const std::string o = problemeHebdo.NomsDesPays
                                    [problemeHebdo.PaysOrigineDeLInterconnexion[interco]];
            const std::string d = problemeHebdo.NomsDesPays
                                    [problemeHebdo.PaysExtremiteDeLInterconnexion[interco]];
            linkNames_.push_back(BuildLinkComponentId(o, d));
        }
    }

    void areaOutputs(uint32_t pays, int pdt);
    void linkOutputs(uint32_t interco, int pdt);
    void thermalOutputs(uint32_t pays, int index, int pdt);
    void shortTermStorageOutputs(uint32_t pays, int pdt);
    void inputGenerationOutputs(uint32_t pays, int pdt) const;
    void mustRunThermalOutputs(uint32_t pays, int pdt) const;
    void weeklyHydroOutputs(uint32_t pays);
    void emitReserveHydroParticipations(uint32_t pays,
                                        int pdt,
                                        const CAPACITY_RESERVATION& reserve,
                                        std::string reserveParticipationOutput);
    void emitReserveSTSParticipation(int pdt,
                                     const std::string& area,
                                     const CAPACITY_RESERVATION& reserve,
                                     std::string reserveParticipationOutput);
    void emitReserveThermalParticipation(int pdt,
                                         const std::string& area,
                                         const CAPACITY_RESERVATION& reserve,
                                         std::string reserveParticipationOutput);
    void emitReserveImbalance(int pdt,
                              const std::string& node,
                              const CAPACITY_RESERVATION& reserve);
    void reserveOutputs(uint32_t pays, int pdt);

private:
    void emit(const std::string& output, const std::string& component, int pdt, double value) const;

    // Not const: the variable manager's index accessors are not const.
    [[nodiscard]] double numberOfUnitsOn(uint32_t pays, int index, int pdt);
    [[nodiscard]] std::pair<double, double> unitCommitmentCosts(uint32_t pays, int index, int pdt);
    // True when `componentName` (an InputGenerationOfArea entry name, e.g.
    // "{area}_wind") is flagged all-zero across the whole study by the
    // precomputed analyzer, and its rows should therefore be suppressed.
    [[nodiscard]] bool inputGenerationIsSuppressed(uint32_t pays,
                                                   const std::string& componentName) const;

    [[nodiscard]] double x(int variableIndex) const
    {
        return primal_[static_cast<std::size_t>(variableIndex)];
    }

    // CoutLineaire is static problem input, not part of the solution, so it is
    // read straight from the problem rather than through the solution view.
    [[nodiscard]] double cost(int variableIndex) const
    {
        return problem_.CoutLineaire[static_cast<std::size_t>(variableIndex)];
    }

    [[nodiscard]] double dual(int constraintIndex) const
    {
        return duals_[static_cast<std::size_t>(constraintIndex)];
    }

    [[nodiscard]] double areaPrice(uint32_t pays, int pdt) const
    {
        return legacyAreaPrice(problemeHebdo_,
                               pays,
                               static_cast<unsigned>(pdt),
                               [this](int constraintIndex) { return dual(constraintIndex); });
    }

    SimulationTable& table_;
    PROBLEME_HEBDO& problemeHebdo_;
    const PROBLEME_ANTARES_A_RESOUDRE& problem_;
    const std::vector<double>& primal_;
    const std::vector<double>& duals_;
    VariableManagement::VariableManager variableManager_;
    const FillContext& fillContext_;
    BlockOrigin blockOrigin_;
    const InactiveComponentsAnalyzer* inactiveComponents_;

    // Component names, precomputed once per week (see constructor).
    std::vector<std::string> areaNames_;
    std::vector<std::string> hydroStorageNames_;
    std::vector<std::vector<std::string>> thermalNames_;
    std::vector<std::string> linkNames_;
};

void LegacyExtraOutputEmitter::emit(const std::string& output,
                                    const std::string& component,
                                    int pdt,
                                    double value) const
{
    const auto time = toTimeBlock(fillContext_, blockOrigin_, static_cast<unsigned>(pdt));
    table_.addEntry({.block = time.block,
                     .component = component,
                     .output = output,
                     .absolute_time_index = time.absoluteTimeIndex,
                     .block_time_index = time.blockTimeIndex,
                     .scenario_index = fillContext_.getYear(),
                     .value = value,
                     .status = std::nullopt});
}

double LegacyExtraOutputEmitter::numberOfUnitsOn(uint32_t pays, int index, int pdt)
{
    const PALIERS_THERMIQUES& paliers = problemeHebdo_.PaliersThermiquesDuPays[pays];
    const int palier = paliers.NumeroDuPalierDansLEnsembleDesPaliersThermiques[index];

    if (problemeHebdo_.OptimisationNotFastMode)
    {
        // Relaxed unless the problem is solved as a MILP, hence the rounding up
        // of a possibly fractional count.
        return std::ceil(x(variableManager_.NumberOfDispatchableUnits(palier, pdt)));
    }

    // Fast mode has no unit-commitment variable: rebuild the count the way the
    // legacy year-end smoothing does (`State::yearEndBuildThermalClusterData`,
    // `ucHeuristicFast`), from the dispatched power and the lower bound of the
    // production variable. That bound is the min stable power of one unit times
    // the number of units the MUT/MDT heuristic keeps running
    // (`OPT_CalculerLesPminThermiquesEnFonctionDeMUTetMDT`), so dividing it back
    // gives that number; it is capped by the units the availability can carry,
    // and never falls below the units the generation itself requires.
    const double unitSize = paliers.TailleUnitaireDUnGroupeDuPalierThermique[index];
    const double generation = x(variableManager_.DispatchableProduction(palier, pdt));
    if (unitSize <= 0. || generation <= 0.)
    {
        return 0.;
    }

    const double unitsCarryingTheGeneration = Utils::ceil(generation / unitSize);

    const double minPowerOfAUnit = paliers.pminDUnGroupeDuPalierThermique[index];
    if (minPowerOfAUnit <= 0.)
    {
        return unitsCarryingTheGeneration;
    }

    const auto& disp = paliers.PuissanceDisponibleEtCout[index];
    const double committedUnits = Utils::floor(disp.PuissanceMinDuPalierThermique[pdt]
                                               / minPowerOfAUnit);
    const double availableUnits = std::ceil(disp.PuissanceDisponibleDuPalierThermique[pdt]
                                            / unitSize);
    return std::clamp(committedUnits, unitsCarryingTheGeneration, availableUnits);
}

std::pair<double, double> LegacyExtraOutputEmitter::unitCommitmentCosts(uint32_t pays,
                                                                        int index,
                                                                        int pdt)
{
    const PALIERS_THERMIQUES& paliers = problemeHebdo_.PaliersThermiquesDuPays[pays];

    // In fast mode there is no unit-commitment variable to read the objective
    // coefficients from; they are taken from the cluster data the not-fast mode
    // builds those coefficients from (OPT_InitialiserLesCoutsLineaireCoutsDeDemarrage).
    if (!problemeHebdo_.OptimisationNotFastMode)
    {
        return {paliers.CoutFixeDeMarcheDUnGroupeDuPalierThermique[index],
                paliers.CoutDeDemarrageDUnGroupeDuPalierThermique[index]};
    }

    const int palier = paliers.NumeroDuPalierDansLEnsembleDesPaliersThermiques[index];
    return {cost(variableManager_.NumberOfDispatchableUnits(palier, pdt)),
            cost(variableManager_.NumberStartingDispatchableUnits(palier, pdt))};
}

bool LegacyExtraOutputEmitter::inputGenerationIsSuppressed(uint32_t pays,
                                                           const std::string& componentName) const
{
    if (!inactiveComponents_)
    {
        return false;
    }
    const auto& analyzer = *inactiveComponents_;
    if (componentName.ends_with("_wind"))
    {
        return analyzer.windIsAllZero(pays);
    }
    if (componentName.ends_with("_solar"))
    {
        return analyzer.solarIsAllZero(pays);
    }
    if (componentName.ends_with("_run_of_river"))
    {
        return analyzer.rorIsAllZero(pays);
    }
    for (unsigned column = 0; column < Data::fhhMax; ++column)
    {
        if (componentName.ends_with(
              Data::miscGenComponentSuffix(static_cast<Data::MiscGenIndex>(column))))
        {
            return analyzer.miscGenColumnIsAllZero(pays, column);
        }
    }
    return false;
}

void LegacyExtraOutputEmitter::areaOutputs(uint32_t pays, int pdt)
{
    const std::string& area = areaNames_[pays];

    const int unsupplied = variableManager_.UnsuppliedEnergy(pays, pdt);
    const int spillage = variableManager_.Spillage(pays, pdt);

    // Use the user-provided costs, not the noised ones fed to the optimisation
    emit("imbalance_cost",
         area,
         pdt,
         problemeHebdo_.CoutDeDefaillanceNegativeSansBruit[pays] * x(spillage)
           + problemeHebdo_.CoutDeDefaillancePositiveSansBruit[pays] * x(unsupplied));

    constexpr double significantLossOfLoadThreshold = 0.5;
    emit("is_significant_loss_of_load",
         area,
         pdt,
         x(unsupplied) > significantLossOfLoadThreshold ? 1. : 0.);
    emit("is_loss_of_load", area, pdt, x(unsupplied) > 0. ? 1. : 0.);

    const double rawLoad = problemeHebdo_.ConsommationsAbattues[pdt].ConsommationAbattueDuPays[pays]
                           + problemeHebdo_.AllMustRunGeneration[pdt]
                               .AllMustRunGenerationOfArea[pays];
    const bool loadIsSuppressed = inactiveComponents_ && inactiveComponents_->loadIsAllZero(pays);
    if (!loadIsSuppressed)
    {
        emit("actual_load", fmt::format("{}_load", problemeHebdo_.NomsDesPays[pays]), pdt, rawLoad);
    }

    const double price = areaPrice(pays, pdt);
    emit("price", area, pdt, price);
    emit("balance_port.price", area, pdt, price);

    // 5 MW threshold for near LoL detection
    // Use the user-provided cost, not the noised one fed to the optimisation
    constexpr double nearLossOfLoadCutoff = 5.;
    constexpr double nearLossOfLoadTolerance = 0.01;
    emit("is_near_loss_of_load",
         area,
         pdt,
         price > problemeHebdo_.CoutDeDefaillancePositiveSansBruit[pays] - nearLossOfLoadCutoff
                   + nearLossOfLoadTolerance
           ? 1.
           : 0.);

    emit("domestic_unsupplied_energy",
         area,
         pdt,
         problemeHebdo_.ResultatsHoraires[pays].ValeursHorairesDENS[pdt]);
    emit("is_local_matching_rule_violated",
         area,
         pdt,
         static_cast<double>(
           problemeHebdo_.ResultatsHoraires[pays].ValeursHorairesLmrViolations[pdt]));

    // Port fields of the load and long_term_storage models, emitted on their
    // own components ({area}_load, {area}_hydro_storage) so their balance_port.flow
    // rows cannot collide with each other on the area name.
    if (!loadIsSuppressed)
    {
        emit("balance_port.flow",
             fmt::format("{}_load", problemeHebdo_.NomsDesPays[pays]),
             pdt,
             -rawLoad);
    }

    const int hydProd = variableManager_.HydProd(pays, pdt);
    // Suppressed only when BOTH the reservoir is unmanaged AND its inflow is
    // entirely zero: an unmanaged reservoir can still have legitimate
    // turbine generation, so reservoirManagement alone is not enough (unlike
    // level_percentage/actual_inflows above, which are already guarded by
    // the HydroLevel variable's existence).
    const bool hydroBalancePortIsSuppressed = !problemeHebdo_.CaracteristiquesHydrauliques[pays]
                                                 .SuiviNiveauHoraire
                                              && inactiveComponents_
                                              && inactiveComponents_->hydroInflowIsAllZero(pays);
    if (hydProd >= 0 && !hydroBalancePortIsSuppressed)
    {
        const int pumping = variableManager_.Pumping(pays, pdt);
        const double netWithdrawal = x(hydProd) - (pumping >= 0 ? x(pumping) : 0.);
        emit("balance_port.flow", hydroStorageNames_[pays], pdt, netWithdrawal);
    }

    const int hydroLevel = variableManager_.HydroLevel(pays, pdt);
    if (hydroLevel < 0)
    {
        return;
    }
    const auto& hydro = problemeHebdo_.CaracteristiquesHydrauliques[pays];
    const std::string& hydroComponent = hydroStorageNames_[pays];
    if (hydro.TailleReservoir > 0.)
    {
        emit("level_percentage", hydroComponent, pdt, x(hydroLevel) / hydro.TailleReservoir * 100.);
    }
    if (static_cast<std::size_t>(pdt) < hydro.ApportNaturelHoraire.size())
    {
        emit("actual_inflows", hydroComponent, pdt, std::round(hydro.ApportNaturelHoraire[pdt]));
    }
}

void LegacyExtraOutputEmitter::linkOutputs(uint32_t interco, int pdt)
{
    if (inactiveComponents_ && inactiveComponents_->linkIsAllZero(interco))
    {
        return;
    }

    const uint32_t origin = problemeHebdo_.PaysOrigineDeLInterconnexion[interco];
    const uint32_t destination = problemeHebdo_.PaysExtremiteDeLInterconnexion[interco];
    const std::string& link = linkNames_[interco];

    const double flow = x(variableManager_.DirectFlow(interco, pdt));
    emit("abs_flow", link, pdt, std::abs(flow));
    emit("minus_flow", link, pdt, -flow);
    emit("out_port.flow", link, pdt, flow);
    emit("in_port.flow", link, pdt, -flow);

    const auto& ntc = problemeHebdo_.ValeursDeNTC[pdt];
    emit("actual_loop_flow", link, pdt, ntc.ValeurDeLoopFlowOrigineVersExtremite[interco]);

    constexpr double saturationEpsilon = 1e-5;
    emit("is_directly_congested",
         link,
         pdt,
         flow >= ntc.ValeurDeNTCOrigineVersExtremite[interco] - saturationEpsilon ? 1. : 0.);
    emit("is_indirectly_congested",
         link,
         pdt,
         -flow >= ntc.ValeurDeNTCExtremiteVersOrigine[interco] - saturationEpsilon ? 1. : 0.);

    const double priceDelta = areaPrice(destination, pdt) - areaPrice(origin, pdt);
    emit("abs_congestion_fee", link, pdt, std::abs(flow) * std::abs(priceDelta));
    emit("alg_congestion_fee", link, pdt, flow * priceDelta);

    if (!problemeHebdo_.CoutDeTransport[interco].IntercoGereeAvecDesCouts)
    {
        return;
    }

    const int positiveDirect = variableManager_.PositiveDirectFlow(interco, pdt);
    const int positiveIndirect = variableManager_.PositiveIndirectFlow(interco, pdt);
    emit("prop_cost",
         link,
         pdt,
         cost(positiveDirect) * x(positiveDirect) + cost(positiveIndirect) * x(positiveIndirect));

    const int dissociation = problemeHebdo_.CorrespondanceCntNativesCntOptim[pdt]
                               .NumeroDeContrainteDeDissociationDeFlux[interco];
    emit("capacity_shadow_price", link, pdt, std::abs(dual(dissociation)));
}

void LegacyExtraOutputEmitter::thermalOutputs(uint32_t pays, int index, int pdt)
{
    const PALIERS_THERMIQUES& paliers = problemeHebdo_.PaliersThermiquesDuPays[pays];
    const std::string& cluster = thermalNames_[pays][static_cast<std::size_t>(index)];
    const int palier = paliers.NumeroDuPalierDansLEnsembleDesPaliersThermiques[index];

    const int production = variableManager_.DispatchableProduction(palier, pdt);
    const double generation = x(production);

    // Use the user-provided market bid cost, not the noised marginal cost
    // fed to the optimisation
    emit("prop_cost",
         cluster,
         pdt,
         paliers.PuissanceDisponibleEtCout[index].CoutMarginalDeProductionDuPalierThermique[pdt]
           * generation);
    emit("balance_port.flow", cluster, pdt, generation);

    for (std::size_t pollutant = 0; pollutant < emissionOutputNames.size(); ++pollutant)
    {
        emit(emissionOutputNames[pollutant],
             cluster,
             pdt,
             generation * paliers.emissionFactors[index][pollutant]);
    }

    const auto& disp = paliers.PuissanceDisponibleEtCout[index];
    const auto& availabilitySeries = disp.PuissanceDisponibleDuPalierThermique;
    const auto& minGenSeries = disp.PuissanceMinDuPalierThermique;
    const double available = availabilitySeries[pdt];
    const double minGen = minGenSeries[pdt];
    const double unitSize = paliers.TailleUnitaireDUnGroupeDuPalierThermique[index];
    const double minStablePower = paliers.PminDuPalierThermiquePendantUneHeure[index];

    double unitFloor = 0.;
    if (unitSize > 0.)
    {
        unitFloor = minStablePower * std::ceil(available / unitSize);
    }
    const double clusterAvailability = std::max(available, unitFloor);

    emit("cluster_availability", cluster, pdt, clusterAvailability);
    emit("up_margin", cluster, pdt, clusterAvailability - generation);
    emit("min_gen_power", cluster, pdt, std::min(generation, minGen));
    emit("down_margin", cluster, pdt, generation - std::min(clusterAvailability, minGen));

    // Use the user-provided market bid cost, not the noised marginal cost
    // fed to the optimisation
    const double marketBidCost = disp.CoutHoraireDeProductionDuPalierThermiqueSansBruit[pdt];
    const double profit = (areaPrice(pays, pdt) - marketBidCost)
                          * std::max(generation - minGen, 0.);
    emit("profit", cluster, pdt, profit);

    const double unitsOn = numberOfUnitsOn(pays, index, pdt);
    emit("actual_num_units_on", cluster, pdt, unitsOn);

    double startedUnits = 0.;
    if (pdt > 0)
    {
        startedUnits = std::max(0., unitsOn - numberOfUnitsOn(pays, index, pdt - 1));
    }
    const auto [fixedCost, startupCost] = unitCommitmentCosts(pays, index, pdt);
    emit("non_prop_cost", cluster, pdt, startupCost * startedUnits + fixedCost * unitsOn);
}

void LegacyExtraOutputEmitter::shortTermStorageOutputs(uint32_t pays, int pdt)
{
    const double price = areaPrice(pays, pdt);
    for (const auto& storage: problemeHebdo_.ShortTermStorage[pays])
    {
        const double withdrawal = x(
          variableManager_.ShortTermStorageWithdrawal(storage.clusterGlobalIndex, pdt));
        const double injection = x(
          variableManager_.ShortTermStorageInjection(storage.clusterGlobalIndex, pdt));
        const std::string component = fmt::format("{}_short_term_storage_{}",
                                                  Antares::SanitizeId(
                                                    problemeHebdo_.NomsDesPays[pays]),
                                                  Antares::SanitizeId(storage.name));
        emit("profit", component, pdt, std::floor((withdrawal - injection) * price + 0.5));
        emit("balance_port.flow", component, pdt, withdrawal - injection);
    }
}

void LegacyExtraOutputEmitter::inputGenerationOutputs(uint32_t pays, int pdt) const
{
    // Sized by SIM_RenseignementProblemeHebdo; empty when the caller did not
    // provide the input series (e.g. problems built outside the simulation).
    if (pays >= problemeHebdo_.InputGenerationOfArea.size())
    {
        return;
    }
    for (const auto& entry: problemeHebdo_.InputGenerationOfArea[pays])
    {
        if (inputGenerationIsSuppressed(pays, entry.componentName))
        {
            continue;
        }
        const double power = entry.availablePower[pdt];
        emit("generation_power", entry.componentName, pdt, power);
        emit("minus_generation", entry.componentName, pdt, -power);
        emit("balance_port.flow", entry.componentName, pdt, power);
    }
}

void LegacyExtraOutputEmitter::mustRunThermalOutputs(uint32_t pays, int pdt) const
{
    if (pays >= problemeHebdo_.MustRunThermalOfArea.size())
    {
        return;
    }
    for (const auto& entry: problemeHebdo_.MustRunThermalOfArea[pays])
    {
        const auto hour = fillContext_.getGlobalFirstTimeStep() - problemeHebdo_.HeureDansLAnnee
                          + pdt - fillContext_.getLocalFirstTimeStep();
        const double generation = entry.generation[hour];
        emit("generation_power", entry.componentName, pdt, generation);
        emit("minus_generation", entry.componentName, pdt, -generation);
        emit("balance_port.flow", entry.componentName, pdt, generation);
        emit("prop_cost", entry.componentName, pdt, generation * entry.operatingCost[hour]);
        emit("actual_num_units_on", entry.componentName, pdt, entry.unitsOn[hour]);
        emit("non_prop_cost", entry.componentName, pdt, entry.nonPropCost[hour]);
        emit("profit",
             entry.componentName,
             pdt,
             generation * (areaPrice(pays, pdt) - entry.marginalCost[hour]));
        for (std::size_t pollutant = 0; pollutant < emissionOutputNames.size(); ++pollutant)
        {
            emit(emissionOutputNames[pollutant],
                 entry.componentName,
                 pdt,
                 generation * entry.emissionFactors[pollutant]);
        }
    }
}

void LegacyExtraOutputEmitter::weeklyHydroOutputs(uint32_t pays)
{
    if (!problemeHebdo_.CaracteristiquesHydrauliques[pays].AccurateWaterValue)
    {
        return;
    }
    const int pdt = problemeHebdo_.NombreDePasDeTempsPourUneOptimisation - 1;
    emit("hydro_shadow_price",
         hydroStorageNames_[pays],
         pdt,
         -dual(problemeHebdo_.NumeroDeContrainteExpressionStockFinal[pays]));

    const std::size_t layerCount = problemeHebdo_.NumeroDeVariableDeTrancheDeStock[pays].size();
    double bellmanValue = 0.;
    for (std::size_t layer = 0; layer < layerCount; ++layer)
    {
        const int layerStorage = variableManager_.LayerStorage(pays, layer);
        bellmanValue -= cost(layerStorage) * x(layerStorage);
    }
    emit("bellman_value", problemeHebdo_.NomsDesPays[pays], pdt, bellmanValue);
}

void LegacyExtraOutputEmitter::emitReserveHydroParticipations(
  uint32_t pays,
  int pdt,
  const CAPACITY_RESERVATION& reserve,
  const std::string reserveParticipationOutput)
{
    for (const auto& hydroPart: reserve.AllHydroReservesParticipation)
    {
        const int participationVar = variableManager_.HydroReserveParticipation(
          reserve.type,
          hydroPart.globalIndexClusterParticipation,
          pdt);
        emit(reserveParticipationOutput,
             hydroStorageNames_[pays],
             pdt,
             hydroPart.participationCost * x(participationVar));
    }
}

void LegacyExtraOutputEmitter::emitReserveSTSParticipation(
  int pdt,
  const std::string& area,
  const CAPACITY_RESERVATION& reserve,
  const std::string reserveParticipationOutput)
{
    for (const auto& stsPart: reserve.AllSTStorageReservesParticipation | std::views::values)
    {
        const int participationVar = variableManager_.STStorageClusterReserveParticipation(
          reserve.type,
          stsPart.globalIndexClusterParticipation,
          pdt);
        emit(reserveParticipationOutput,
             Antares::SanitizeId(area) + "_short_term_storage_"
               + Antares::SanitizeId(stsPart.clusterName),
             pdt,
             stsPart.participationCost * x(participationVar));
    }
}

void LegacyExtraOutputEmitter::emitReserveThermalParticipation(
  int pdt,
  const std::string& area,
  const CAPACITY_RESERVATION& reserve,
  const std::string reserveParticipationOutput)
{
    for (const auto& thermalPart: reserve.AllThermalReservesParticipation | std::views::values)
    {
        const int runningVar = variableManager_.RunningThermalClusterReserveParticipation(
          thermalPart.globalIndexClusterParticipation,
          pdt);
        double val = thermalPart.participationCost * x(runningVar);

        if (reserve.type == ReserveType::UP)
        {
            const int offVar = variableManager_.OffThermalClusterReserveParticipation(
              thermalPart.globalIndexClusterParticipation,
              pdt);
            val += thermalPart.participationCostOff * x(offVar);
        }
        emit(Antares::SanitizeId(reserveParticipationOutput),
             area + "_thermal_" + Antares::SanitizeId(thermalPart.clusterName),
             pdt,
             val);
    }
}

void LegacyExtraOutputEmitter::emitReserveImbalance(int pdt,
                                                    const std::string& node,
                                                    const CAPACITY_RESERVATION& reserve)
{
    const std::string reserveImbalanceOutput = fmt::format("reserve_imbalance_cost_{}",
                                                           reserve.reserveID);
    const int excess = variableManager_.InternalExcessReserve(reserve.globalReserveIndex, pdt);
    const int unsatisfied = variableManager_.InternalUnsatisfiedReserve(reserve.globalReserveIndex,
                                                                        pdt);
    emit(reserveImbalanceOutput,
         node,
         pdt,
         reserve.spillageCost * x(excess) + reserve.unsuppliedCost * x(unsatisfied));
}

void LegacyExtraOutputEmitter::reserveOutputs(uint32_t pays, int pdt)
{
    if (!problemeHebdo_.allReserves || !problemeHebdo_.OptimisationNotFastMode)
    {
        return;
    }

    const std::string& node = areaNames_[pays];
    const std::string& area = problemeHebdo_.NomsDesPays[pays];
    const auto& areaReserves = problemeHebdo_.allReserves->at(pays).areaCapacityReservations;

    for (const auto& reserve: areaReserves)
    {
        const std::string reserveParticipationOutput = fmt::format("reserve_participation_cost_{}",
                                                                   reserve.reserveID);

        emitReserveImbalance(pdt, node, reserve);

        emitReserveThermalParticipation(pdt, area, reserve, reserveParticipationOutput);

        emitReserveSTSParticipation(pdt, area, reserve, reserveParticipationOutput);

        emitReserveHydroParticipations(pays, pdt, reserve, reserveParticipationOutput);
    }
}

} // namespace

void AddLegacyExtraOutputs(SimulationTable& simulationTable,
                           PROBLEME_HEBDO& problemeHebdo,
                           const LegacySolution& solution,
                           const FillContext& fillContext,
                           const BlockOrigin& blockOrigin,
                           const InactiveComponentsAnalyzer* inactiveComponents)
{
    LegacyExtraOutputEmitter emitter(simulationTable,
                                     problemeHebdo,
                                     solution,
                                     fillContext,
                                     blockOrigin,
                                     inactiveComponents);

    for (int pdt = 0; pdt < problemeHebdo.NombreDePasDeTempsPourUneOptimisation; ++pdt)
    {
        for (uint32_t pays = 0; pays < problemeHebdo.NombreDePays; ++pays)
        {
            emitter.areaOutputs(pays, pdt);
            emitter.shortTermStorageOutputs(pays, pdt);
            emitter.inputGenerationOutputs(pays, pdt);
            emitter.mustRunThermalOutputs(pays, pdt);
            emitter.reserveOutputs(pays, pdt);

            const PALIERS_THERMIQUES& paliers = problemeHebdo.PaliersThermiquesDuPays[pays];
            for (int index = 0; index < paliers.NombreDePaliersThermiques; ++index)
            {
                emitter.thermalOutputs(pays, index, pdt);
            }
        }

        for (uint32_t interco = 0; interco < problemeHebdo.NombreDInterconnexions; ++interco)
        {
            emitter.linkOutputs(interco, pdt);
        }
    }

    for (uint32_t pays = 0; pays < problemeHebdo.NombreDePays; ++pays)
    {
        emitter.weeklyHydroOutputs(pays);
    }
}

} // namespace Antares::Optimization
