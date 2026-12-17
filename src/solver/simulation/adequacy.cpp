// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/simulation/adequacy.h"

#include <algorithm>
#include <optional>

#include <antares/exception/AssertionError.hpp>
#include <antares/exception/UnfeasibleProblemError.hpp>
#include "antares/io/outputs/OptimisationsSimulationTable.h"
#include "antares/solver/modeler/ModelerData.h"
#include "antares/solver/optimisation/LegacySimulationTableSnapshot.h"
#include "antares/solver/simulation/solver_utils.h"
#include "antares/study/InactiveComponentsAnalyzerBuilder.h"
#include "antares/writer/LegacySimulationTablesWriter.h"

using namespace Yuni;
using Constants::nbHoursInAWeek;
using namespace Antares::Writer;
using namespace Antares::IO::Outputs;

namespace Antares::Solver::Simulation
{

Adequacy::Adequacy(Study& study,
                   IResultWriter& resultWriter,
                   ISimulationObserver& simulationObserver):
    study(study),
    resultWriter(resultWriter),
    simulationObserver_(simulationObserver)
{
}

void Adequacy::initializeVariables()
{
    variables = std::make_unique<Variable::Adequacy::AllVariables>();
}

Benchmarking::OptimizationInfo Adequacy::getOptimizationInfo() const
{
    const uint numSpace = 0;
    const auto& Pb = pProblemesHebdo[numSpace].ProblemeAResoudre;
    Benchmarking::OptimizationInfo optInfo;

    optInfo.nbVariables = Pb->NombreDeVariables;
    optInfo.nbConstraints = Pb->NombreDeContraintes;
    return optInfo;
}

void Adequacy::setNbPerformedYearsInParallel(uint nbMaxPerformedYearsInParallel)
{
    pNbMaxPerformedYearsInParallel = nbMaxPerformedYearsInParallel;
}

void Adequacy::initializeState(Variable::State& state, uint numSpace)
{
    state.problemeHebdo = &pProblemesHebdo[numSpace];
    state.resSpilled.reset(study.areas.size(), (uint)nbHoursInAWeek);
    state.numSpace = numSpace;
}

// valGen maybe_unused to match simulationBegin() declaration in economy.cpp
bool Adequacy::simulationBegin()
{
    if (!preproOnly)
    {
        pProblemesHebdo.resize(pNbMaxPerformedYearsInParallel);

        if (study.parameters.writeSimulationTable())
        {
            inactiveComponents_ = Antares::Data::BuildInactiveComponentsAnalyzer(study);
        }

        for (uint numSpace = 0; numSpace < pNbMaxPerformedYearsInParallel; numSpace++)
        {
            SIM_InitialisationProblemeHebdo(study,
                                            pProblemesHebdo[numSpace],
                                            nbHoursInAWeek,
                                            numSpace);
            if (study.parameters.include.reserves)
            {
                buildReserveIndexMaps(study, pProblemesHebdo[numSpace]);
            }
        }
    }

    pStartTime = study.calendar.days[study.parameters.simulationDays.first].hours.first;
    pNbWeeks = study.parameters.simulationDays.numberOfWeeks();
    return true;
}

bool Adequacy::simplexIsRequired(uint hourInTheYear,
                                 uint numSpace,
                                 const HYDRO_VENTILATION_RESULTS& hydroVentilationResults) const
{
    uint areaCount = study.areas.size();
    uint indx = hourInTheYear;

    for (uint j = 0; j != nbHoursInAWeek; ++j, ++indx)
    {
        uint dayInTheYear = study.calendar.hours[indx].dayYear;

        for (uint areaIdx = 0; areaIdx != areaCount; ++areaIdx)
        {
            auto& hydroVentilation = hydroVentilationResults[areaIdx];

            double quantity = pProblemesHebdo[numSpace]
                                .ConsommationsAbattues[j]
                                .ConsommationAbattueDuPays[areaIdx]
                              - hydroVentilation.HydrauliqueModulableQuotidien[dayInTheYear] / 24.;

            if (quantity > 0.)
            {
                return true; // Call to the solver is required to find an optimal solution
            }
        }
    }

    return false; // No need to call the solver to exhibit an optimal solution
}

bool Adequacy::year(Variable::State& state,
                    uint numSpace,
                    yearRandomNumbers& randomForYear,
                    std::list<uint>& failedWeekList,
                    const HYDRO_VENTILATION_RESULTS& hydroVentilationResults,
                    OptimizationStatisticsWriter& optWriter,
                    Benchmarking::DurationCollector& durationCollector,
                    const Area::ScratchMap& scratchmap)
{
    // No failed week at year start
    failedWeekList.clear();
    auto& currentProblem = pProblemesHebdo[numSpace];
    currentProblem.year = state.year;
    const auto* modelerData = currentProblem.modelerData;
    const bool hasModelerLinkCapacity = modelerData && modelerData->system
                                        && std::ranges::any_of(
                                          modelerData->system->Components(),
                                          [](const auto& component) {
                                              return !component.portToLinkCapacityConnections()
                                                        .empty();
                                          });

    PrepareRandomNumbers(study, currentProblem, randomForYear);
    SetInitialHydroLevel(study, currentProblem, hydroVentilationResults);

    state.startANewYear();

    int hourInTheYear = pStartTime;

    // In order to avoid slight differences in parallel/sequential, we clear the basis at the start
    // of each year
    currentProblem.ProblemeAResoudre->clearBasis();

    std::unique_ptr<IO::Outputs::OptimisationsSimulationTable> simulationTables;
    if (study.parameters.writeSimulationTable())
    {
        simulationTables = std::make_unique<IO::Outputs::OptimisationsSimulationTable>(
          inactiveComponents_);
        simulationTables->selectStages(study.parameters.simulationTableStages);
    }

    // Tables are appended to their file at the end of each week and cleared, so that only
    // one week of rows is held in memory per parallel year
    std::optional<LegacySimulationTablesWriter> legacyWriter;
    if (simulationTables && !study.folderOutput.empty())
    {
        legacyWriter.emplace(study.folderOutput, state.year, study.parameters.simuTableFormat);
    }

    for (uint w = 0; w != pNbWeeks; ++w)
    {
        state.hourInTheYear = hourInTheYear;
        currentProblem.weekInTheYear = state.weekInTheYear = w;
        currentProblem.HeureDansLAnnee = hourInTheYear;

        SIM_RenseignementProblemeHebdo(study,
                                       currentProblem,
                                       state.weekInTheYear,
                                       hourInTheYear,
                                       hydroVentilationResults,
                                       scratchmap);

        BuildThermalPartOfWeeklyProblem(study,
                                        currentProblem,
                                        hourInTheYear,
                                        randomForYear.pThermalNoisesByArea,
                                        state.year);

        // Call to Solver is mandatory for the first week and optional otherwise.
        // The legacy demand check cannot determine this week's modeler link capacities, so
        // modeler studies solve every week (guarded by the link_capacity cucumber scenario
        // "adequacy solves weeks without residual legacy demand").
        state.simplexRunNeeded = (w == 0) || hasModelerLinkCapacity
                                 || simplexIsRequired(hourInTheYear,
                                                      numSpace,
                                                      hydroVentilationResults);
        if (state.simplexRunNeeded)
        {
            uint nbAreas = study.areas.size();
            for (uint ar = 0; ar != nbAreas; ++ar)
            {
                auto& area = *(study.areas.byIndex[ar]);
                for (uint hw = 0; hw != nbHoursInAWeek; ++hw)
                {
                    double& conso = currentProblem.ConsommationsAbattues[hw]
                                      .ConsommationAbattueDuPays[ar];
                    double stratReserve = area.reserves[fhrStrategicReserve][hw + hourInTheYear];
                    assert(ar < state.resSpilled.width());
                    assert(hw < state.resSpilled.height());

                    if (conso < -stratReserve)
                    {
                        conso += stratReserve;
                        state.resSpilled[ar][hw] = stratReserve;
                    }
                    else
                    {
                        if (conso < 0.)
                        {
                            state.resSpilled[ar][hw] = -conso;
                            conso = 0.;
                        }
                        else
                        {
                            state.resSpilled[ar][hw] = 0.;
                        }
                    }
                }
            }

            try
            {
                OPT_OptimisationHebdomadaireLineaire(study.parameters.optOptions,
                                                     &currentProblem,
                                                     resultWriter,
                                                     simulationObserver_.get(),
                                                     simulationTables.get());

                RemixHydroForAllAreas(study.areas,
                                      currentProblem,
                                      study.parameters,
                                      numSpace,
                                      hourInTheYear,
                                      resultWriter);

                // Adequacy runs its post-treatment inline instead of through a
                // post-process command list, so the stage dump that
                // DumpSimulationTablePostProcessCmd performs in economy mode is
                // done here. Inside the simplexRunNeeded branch on purpose: with
                // no solve this week, the solution to publish would be the
                // previous week's.
                Antares::Optimization::DumpSimulationTableStage(
                  simulationTables.get(),
                  Antares::IO::Outputs::Stage::peakShaving,
                  currentProblem);
            }
            catch (AssertionError& ex)
            {
                // Indicate failed week list (first week of the year is "week number one" for the
                // user but w=0 for the loop)
                failedWeekList.push_back(w + 1);

                // Stop simulation
                logs.error(fmt::format(
                  fmt::runtime(
                    "Assertion error for MC year {}, week {} simulation is stopped : {}"),
                  state.year + 1,
                  w + 1,
                  ex.what()));
                return false;
            }
            catch (UnfeasibleProblemError&)
            {
                // Indicate failed week list (first week of the year is "week number one" for the
                // user but w=0 for the loop)
                failedWeekList.push_back(w + 1);

                // Define if simulation must be stopped
                if (stopSimulation(study.parameters.include.unfeasibleProblemBehavior))
                {
                    return false;
                }
            }
        }
        else
        {
            state.resSpilled.zero();

            auto nbAreas = study.areas.size();
            auto& runtime = study.runtime;

            for (uint i = 0; i != nbHoursInAWeek; ++i)
            {
                auto& varduales = currentProblem.VariablesDualesDesContraintesDeNTC[i];
                for (uint lnkindex = 0; lnkindex != runtime.interconnectionsCount(); ++lnkindex)
                {
                    varduales.VariableDualeParInterconnexion[lnkindex] = 0.;
                }
            }

            for (uint hw = 0; hw != nbHoursInAWeek; ++hw)
            {
                auto& ntc = currentProblem.ValeursDeNTC[hw];
                ntc.ValeurDuFlux.resize(runtime.interconnectionsCount(), 0);
            }

            for (uint ar = 0; ar != nbAreas; ++ar)
            {
                auto& hourlyResults = currentProblem.ResultatsHoraires[ar];

                std::fill(hourlyResults.ValeursHorairesDeDefaillancePositive.begin(),
                          hourlyResults.ValeursHorairesDeDefaillancePositive.end(),
                          0);

                std::fill(hourlyResults.ValeursHorairesDeDefaillanceNegative.begin(),
                          hourlyResults.ValeursHorairesDeDefaillanceNegative.end(),
                          0);

                std::fill(hourlyResults.CoutsMarginauxHoraires.begin(),
                          hourlyResults.CoutsMarginauxHoraires.end(),
                          0);

                std::fill(hourlyResults.PompageHoraire.begin(),
                          hourlyResults.PompageHoraire.end(),
                          0);

                std::fill(hourlyResults.debordementsHoraires.begin(),
                          hourlyResults.debordementsHoraires.end(),
                          0);

                std::fill(hourlyResults.niveauxHoraires.begin(),
                          hourlyResults.niveauxHoraires.end(),
                          0);
            }

            uint indx = hourInTheYear;

            for (uint j = 0; j != nbHoursInAWeek; ++j, ++indx)
            {
                uint dayInTheYear = study.calendar.hours[indx].dayYear;

                for (uint k = 0; k != nbAreas; ++k)
                {
                    assert(k < state.resSpilled.width());
                    assert(j < state.resSpilled.height());
                    auto& hydroVentilation = hydroVentilationResults[k];
                    auto& hourlyResults = currentProblem.ResultatsHoraires[k];

                    hourlyResults.TurbinageHoraire[j] = hydroVentilation
                                                          .HydrauliqueModulableQuotidien
                                                            [dayInTheYear]
                                                        / 24.;

                    state.resSpilled[k][j] = +hydroVentilation
                                                 .HydrauliqueModulableQuotidien[dayInTheYear]
                                               / 24.
                                             - currentProblem.ConsommationsAbattues[j]
                                                 .ConsommationAbattueDuPays[k];
                }
            }
        }

        interpolateWaterValue(study.areas, currentProblem, study.calendar, hourInTheYear);

        updatingWeeklyFinalHydroLevel(study.areas, currentProblem);

        if (variables)
        {
            variables->weekBegin(state);
            uint previousHourInTheYear = state.hourInTheYear;

            for (uint hw = 0; hw != nbHoursInAWeek;
                 ++hw, ++state.hourInTheYear, ++state.hourInTheSimulation)
            {
                state.hourInTheWeek = hw;

                state.ntc = currentProblem.ValeursDeNTC[hw];

                variables->hourBegin(state.hourInTheYear);

                variables->hourForEachArea(state, numSpace);

                variables->hourEnd(state, state.hourInTheYear);
            }

            state.hourInTheYear = previousHourInTheYear;
            variables->weekForEachArea(state, numSpace);
            variables->weekEnd(state);
        }

        if (legacyWriter)
        {
            legacyWriter->flush(*simulationTables);
        }

        hourInTheYear += nbHoursInAWeek;
        optWriter.addTime(w, currentProblem.timeMeasure);
        addTimeMeasure(durationCollector, currentProblem.timeMeasure);
    }

    if (legacyWriter)
    {
        legacyWriter->finish(*simulationTables);
    }

    optWriter.finalize();
    finalizeOptimizationStatistics(currentProblem, state);

    return true;
}

// Retrieve weighted average balance for each area
static std::vector<AvgExchangeResults*> retrieveBalance(const Study& study,
                                                        Variable::Adequacy::AllVariables& variables)
{
    const uint nbAreas = study.areas.size();
    std::vector<AvgExchangeResults*> balance(nbAreas, nullptr);
    for (uint areaIndex = 0; areaIndex < nbAreas; ++areaIndex)
    {
        const Area* area = study.areas.byIndex[areaIndex];
        variables.retrieveResultsForArea<Variable::Economy::VCardBalance>(&balance[areaIndex],
                                                                          area);
    }
    return balance;
}

void Adequacy::simulationEnd()
{
    if (variables && !preproOnly && study.runtime.interconnectionsCount() > 0)
    {
        auto balance = retrieveBalance(study, *variables);
        ComputeFlowQuad(study, pProblemesHebdo[0], balance, pNbWeeks);
    }
}

// Single definition of ISimulation<Adequacy> for the whole build; every other TU
// uses the extern-template declaration in adequacy.h.
template class ISimulation<Adequacy>;

} // namespace Antares::Solver::Simulation
