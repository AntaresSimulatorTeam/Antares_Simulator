// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#ifndef __SOLVER_SIMULATION_SOLVER_HXX__
#define __SOLVER_SIMULATION_SOLVER_HXX__
#include <memory>

#include <yuni/io/file.h>

#include <antares/antares/fatal-error.h>
#include <antares/date/date.h>
#include <antares/exception/InitializationError.hpp>
#include <antares/logs/logs.h>
#include "antares/concurrency/concurrency.h"
#include "antares/io/outputs/SimulationTable.h"
#include "antares/solver/hydro/management/HydroInputsChecker.h"
#include "antares/solver/hydro/management/management.h"
#include "antares/solver/simulation/common-eco-adq.h"
#include "antares/solver/simulation/numspace_manager.h"
#include "antares/solver/simulation/opt_time_writer.h"
#include "antares/solver/simulation/random.h"
#include "antares/solver/simulation/regenerate_timeseries.h"
#include "antares/solver/simulation/timeseries-numbers.h"
#include "antares/solver/ts-generator/generator.h"

namespace Antares::Solver::Simulation
{

// Forward declaration: solver.hxx and common-eco-adq.h include each other, so
// depending on the entry point common-eco-adq.h's own declaration may not yet be
// visible when the template body below is parsed. Declaring it here makes the
// dependent call resolvable at the template definition context regardless of
// include order (needed for the explicit ISimulation<> instantiations).
void prepareClustersInMustRunMode(Data::Study& study,
                                  Data::Area::ScratchMap& scratchmap,
                                  uint year,
                                  Data::SimulationMode mode);

template<class Impl>
class yearJob
{
public:
    yearJob(ISimulation<Impl>* simulation,
            unsigned int pY,
            std::map<uint, bool>& pYearsFailed,
            NumSpaceManager& numspaceManager,
            randomNumbers& pRandomForParallelYears,
            Data::Study& pStudy,
            std::vector<Variable::State>& pStates,
            bool pYearByYear,
            Benchmarking::DurationCollector& durationCollector,
            IResultWriter& resultWriter,
            ISimulationObserver& simulationObserver,
            std::mutex& aggregationMutex):
        simulation_(simulation),
        y(pY),
        yearsFailed(pYearsFailed),
        numspaceManager(numspaceManager),
        randomForParallelYears(pRandomForParallelYears),
        study(pStudy),
        states(pStates),
        yearByYear(pYearByYear),
        pDurationCollector(durationCollector),
        pResultWriter(resultWriter),
        simulationObserver_(simulationObserver),
        hydroManagement(study.areas, study.parameters, study.calendar, resultWriter),
        aggregationMutex(aggregationMutex)
    {
    }

    yearJob(const yearJob&) = delete;
    yearJob& operator=(const yearJob&) = delete;
    ~yearJob() = default;

private:
    ISimulation<Impl>* simulation_;
    unsigned int y;
    std::map<uint, bool>& yearsFailed;
    NumSpaceManager& numspaceManager;
    randomNumbers& randomForParallelYears;
    Data::Study& study;
    std::vector<Variable::State>& states;
    bool yearByYear;
    Benchmarking::DurationCollector& pDurationCollector;
    IResultWriter& pResultWriter;
    ISimulationObserver& simulationObserver_;
    HydroManagement hydroManagement;
    std::mutex& aggregationMutex;

private:
    /*
    ** \brief Log failed week
    **
    ** \param y     MC Year
    ** \param study The Antares study
    ** \param failedWeek List of failing week
    */
    void logFailedWeek(int y, const Data::Study& study, const std::list<uint>& failedWeekList)
    {
        if (!failedWeekList.empty())
        {
            std::stringstream failedWeekStr;
            std::ranges::copy(failedWeekList, std::ostream_iterator<int>(failedWeekStr, " "));

            std::string s = failedWeekStr.str();
            s = s.substr(0, s.length() - 1); // get rid of the trailing space

            std::string failedStr = failedWeekList.size() != 1 ? " failed at weeks "
                                                               : " failed at week ";

            logs.info(); // empty line

            if (Data::stopSimulation(study.parameters.include.unfeasibleProblemBehavior))
            {
                logs.fatal() << "Year " << y + 1 << failedStr << s << ".";
            }
            else
            {
                logs.warning() << "Year " << y + 1 << failedStr << s << ".";
            }
        }
    }

public:
    void operator()()
    {
        // Index of the current year in the list of structures
        uint indexYear = randomForParallelYears.yearNumberToIndex[y];

        // Getting random tables for this year
        yearRandomNumbers& randomForCurrentYear = randomForParallelYears.pYears[indexYear];

        // 1 - Applying random levels for current year
        const std::vector<double>& randomReservoirLevel = randomForCurrentYear.pReservoirLevels;

        // 2 - Getting the numpspace and scratchMap associated to the current year
        unsigned numSpace = numspaceManager.getAvailableNumSpace();

        struct SlotGuard
        {
            NumSpaceManager& manager;
            unsigned slot;

            ~SlotGuard()
            {
                manager.freeNumSpace(slot);
            }
        } slotGuard{numspaceManager, numSpace};

        Antares::Logs::threadNumber() = numSpace;
        logs.info() << "Year " << y + 1 << " started";

        Antares::Data::Area::ScratchMap scratchmap = study.areas.buildScratchMap(numSpace);

        // 3 - Preparing data related to Clusters in 'must-run' mode
        prepareClustersInMustRunMode(study, scratchmap, y, Impl::mode);

        // 4 - Hydraulic ventilation
        pDurationCollector("hydro_ventilation") << [this, &scratchmap, &randomReservoirLevel]
        { hydroManagement.makeVentilation(randomReservoirLevel, y, scratchmap); };

        // Updating the state
        auto& state = states[numSpace];
        state.year = y;

        // 5 - Resetting all variables for the output
        if (simulation_->variables)
        {
            simulation_->variables->yearBegin(y, numSpace);
        }

        // 6 - The Solver itself
        std::list<uint> failedWeekList;

        OptimizationStatisticsWriter optWriter(pResultWriter, y);
        bool yearFailed = !simulation_->year(state,
                                             numSpace,
                                             randomForCurrentYear,
                                             failedWeekList,
                                             hydroManagement.ventilationResults(),
                                             optWriter,
                                             pDurationCollector,
                                             scratchmap);

        // Log failing weeks
        logFailedWeek(y, study, failedWeekList);

        if (simulation_->variables)
        {
            simulation_->variables->buildThermalClusterYearEndResults(state, y, numSpace);
        }

        // 7 - End of the year, this is the last stade where the variables can retrieve
        // their data for this year.
        if (simulation_->variables)
        {
            simulation_->variables->yearEnd(y, numSpace);
        }

        // 8 - Spatial clusters
        // Notifying all variables to perform spatial aggregates.
        // This must be done only when all variables have finished to compute their
        // data for the year.
        if (simulation_->variables)
        {
            simulation_->variables->yearEndSpatialAggregates(*simulation_->variables, y, numSpace);
        }

        // 9 - Write results for the current year
        if (yearByYear)
        {
            pDurationCollector("yby_export") << [this, &numSpace]
            {
                // Before writing, some variable may require minor modifications
                if (simulation_->variables)
                {
                    simulation_->variables->beforeYearByYearExport(y, numSpace);
                }
                // writing the results for the current year into the output
                simulation_->writeResults(false, y, numSpace); // false for synthesis
            };
        }

        // 10 - Synthesis results
        // Computing the summary : adding the contribution of MC years
        // previously computed in parallel
        std::lock_guard lock(aggregationMutex);

        yearsFailed[y] = yearFailed;

        pDurationCollector("synthesis_compute") << [this, &numSpace, &state]
        {
            if (simulation_->variables)
            {
                simulation_->variables->computeSummary(y, numSpace);
            }

            // Computing summary of spatial aggregations
            if (simulation_->variables)
            {
                simulation_->variables->computeSpatialAggregatesSummary(*simulation_->variables,
                                                                        y,
                                                                        numSpace);
            }

            // Annual system-cost statistics are produced by the legacy output variables.
            if (study.parameters.writeMonteCarloResults())
            {
                simulation_->computeAnnualCostsStatistics(state);
            }
        };

        logs.debug() << "year " << y + 1 << " ended and returned numSpace " << numSpace;
    } // End of onExecute() method
};

template<class ImplementationType>
inline ISimulation<ImplementationType>::ISimulation(
  Data::Study& study,
  const ::Settings& settings,
  Benchmarking::DurationCollector& duration_collector,
  IResultWriter& resultWriter,
  Simulation::ISimulationObserver& simulationObserver):
    ImplementationType(study, resultWriter, simulationObserver),
    study(study),
    settings(settings),
    pNbMaxPerformedYearsInParallel(0),
    pYearByYear(study.parameters.yearByYear),
    pDurationCollector(duration_collector),
    pQueueService(std::make_shared<Concurrency::ThreadPool>(study.maxNbYearsInParallel)),
    pResultWriter(resultWriter),
    simulationObserver_(simulationObserver)
{
    // Running !
    logs.info();
    logs.checkpoint() << "Running the simulation (" << ImplementationType::Name() << ')';
    logs.info() << "Allocating resources...";

    if (pYearByYear && (settings.tsGeneratorsOnly || !study.parameters.writeMonteCarloResults()))
    {
        pYearByYear = false;
    }
}

template<class ImplementationType>
inline void ISimulation<ImplementationType>::checkWriter() const
{
    // The zip writer needs a queue service (async mutexed write)
    if (!pQueueService && pResultWriter.needsTheJobQueue())
    {
        throw Solver::Initialization::Error::NoQueueService();
    }
}

template<class ImplementationType>
inline ISimulation<ImplementationType>::~ISimulation() = default;

template<class ImplementationType>
void ISimulation<ImplementationType>::run()
{
    pNbMaxPerformedYearsInParallel = study.maxNbYearsInParallel;

    // Initialize legacy output data only when Monte-Carlo results are requested.
    if (!settings.tsGeneratorsOnly && study.parameters.writeMonteCarloResults())
    {
        study.runtime.initializeQuadraticFlowStorage(study.runtime.interconnectionsCount());
        ImplementationType::initializeVariables();
        ImplementationType::variables->initializeFromStudy(study);
        study.parameters.variablesPrintInfo.computeMaxColumnsCountInReports(study.setsOfAreas);
    }
    else
    {
        ImplementationType::variables.reset();
    }

    logs.info() << "Allocating resources...";

    ImplementationType::setNbPerformedYearsInParallel(pNbMaxPerformedYearsInParallel);

    if (settings.tsGeneratorsOnly)
    {
        // Only the preprocessors can be used
        // We only have to regenerate time-series according the settings
        // in general data of the study.
        logs.info() << " Only the preprocessors are enabled.";

        regenerateTimeSeries(study, pResultWriter, pDurationCollector);
    }
    else
    {
        // Export ts-numbers into output
        TimeSeriesNumbers::StoreTimeSeriesNumbersIntoOuput(study, pResultWriter);

        if (not ImplementationType::simulationBegin())
        {
            return;
        }
        // Allocating legacy output memory, when enabled
        if (ImplementationType::variables)
        {
            ImplementationType::variables->simulationBegin();
        }

        // For beauty
        logs.info();

        // Launching the simulation for all years
        logs.info() << "MC-Years : [" << (study.runtime.rangeLimits.year[Data::rangeBegin] + 1)
                    << " .. " << (1 + study.runtime.rangeLimits.year[Data::rangeEnd])
                    << "], total: " << study.runtime.rangeLimits.year[Data::rangeCount];

        // Current state
        std::vector<Variable::State> state(pNbMaxPerformedYearsInParallel, Variable::State(study));
        // Initializing states for parallel actually performed years
        for (uint numSpace = 0; numSpace != pNbMaxPerformedYearsInParallel; ++numSpace)
        {
            ImplementationType::initializeState(state[numSpace], numSpace);
        }

        uint finalYear = 1 + study.runtime.rangeLimits.year[Data::rangeEnd];
        {
            pDurationCollector("mc_years")
              << [finalYear, &state, this] { loopThroughYears(0, finalYear, state); };
        }

        // Post operations
        pDurationCollector("post_processing") << [this] { ImplementationType::simulationEnd(); };

        if (ImplementationType::variables)
        {
            ImplementationType::variables->simulationEnd();
        }

        // Spatial clusters
        // Notifying all variables to perform the final spatial clusters.
        // This must be done only when all variables have finished to compute their
        // own data.
        if (ImplementationType::variables)
        {
            ImplementationType::variables->simulationEndSpatialAggregates(
              *ImplementationType::variables);
        }
    }
}

template<class ImplementationType>
void ISimulation<ImplementationType>::writeResults(bool synthesis, uint year, uint numSpace)
{
    using namespace Yuni;

    // The writer might need the job queue, after it's been stopped
    // this is the case e.g if synthesis == true (writing mc-all)
    // Don't restart the queue if the writer doesn't need it

    assert(!settings.tsGeneratorsOnly);

    if (!pNbYearsReallyPerformed)
    {
        logs.info();
        logs.info() << "The writing of the output results is disabled.";
        logs.info();
    }
    else
    {
        if (settings.outputSelection.shouldExportMonteCarloResults())
        {
            if (synthesis && !study.parameters.synthesis)
            {
                logs.info() << "The simulation synthesis is disabled.";
                return;
            }

            // The target folder
            String newPath;
            newPath << ImplementationType::Name() << Yuni::IO::Separator;
            if (synthesis)
            {
                newPath << "mc-all";
            }
            else
            {
                CString<10, false> tmp;
                tmp = (year + 1);
                newPath << "mc-ind" << Yuni::IO::Separator << "00000";
                newPath.overwriteRight(tmp);
            }

            // Dumping
            if (ImplementationType::variables)
            {
                ImplementationType::variables->exportSurveyResults(synthesis,
                                                                   newPath,
                                                                   numSpace,
                                                                   pResultWriter);
            }
        }
    }
}

template<class ImplementationType>
void ISimulation<ImplementationType>::computeAnnualCostsStatistics(Variable::State s)
{
    pAnnualStatistics.systemCost.addCost(s.annualSystemCost);
    pAnnualStatistics.criterionCost1.addCost(s.optimalSolutionCost1);
    pAnnualStatistics.criterionCost2.addCost(s.optimalSolutionCost2);
    pAnnualStatistics.optimizationTime1.addCost(s.averageOptimizationTime1);
    pAnnualStatistics.optimizationTime2.addCost(s.averageOptimizationTime2);
    pAnnualStatistics.updateTime.addCost(s.averageUpdateTime);
}

template<class ImplementationType>
void ISimulation<ImplementationType>::loopThroughYears(uint firstYear,
                                                       uint endYear,
                                                       std::vector<Variable::State>& state)
{
    assert(endYear <= study.parameters.nbYears);

    // Init random hydro
    MersenneTwister randomHydroGenerator;
    randomHydroGenerator.reset(study.parameters.seed[Data::seedHydroManagement]);

    // List of parallel years sets
    std::vector<setOfParallelYears> setsOfParallelYears;

    regenerateTimeSeries(study, pResultWriter, pDurationCollector);
    HydroInputsChecker hydroInputsChecker(study);
    logs.info() << " Doing hydro validation";

    // Selecting the years to be performed
    std::map<unsigned, bool> yearsFailed;
    std::map<unsigned, bool> isYearPerformed;
    pNbYearsReallyPerformed = 0;
    for (uint year = firstYear; year < endYear; ++year)
    {
        isYearPerformed[year] = study.parameters.yearsFilter[year];
        if (study.parameters.yearsFilter[year])
        {
            ++pNbYearsReallyPerformed;
        }
        else
        {
            logs.debug() << "Ignoring year " << year + 1 << ": not in the playlist";
            yearsFailed[year] = false;
        }
    }

    if (pNbYearsReallyPerformed != endYear)
    {
        logs.info() << "Playlist detected, " << pNbYearsReallyPerformed
                    << " years to be performed out of " << endYear << " years.";
    }

    logs.info() << " Starting the simulation";

    // Related to annual costs statistics (printed in output into separate files)
    pAnnualStatistics.setNbPerformedYears(pNbYearsReallyPerformed);

    // Container for random numbers of parallel years (to be executed or not)
    randomNumbers randomForParallelYears(pNbYearsReallyPerformed,
                                         study.parameters.power.fluctuations);

    randomForParallelYears.allocate(study);
    randomForParallelYears.compute(study, endYear, isYearPerformed, randomHydroGenerator);

    // hydro checks

    for (uint year = firstYear; year < endYear; ++year)
    {
        if (study.parameters.yearsFilter[year])
        {
            uint indexYear = randomForParallelYears.yearNumberToIndex[year];
            yearRandomNumbers& randomForCurrentYear = randomForParallelYears.pYears[indexYear];
            const std::vector<double>& randomReservoirLevel = randomForCurrentYear.pReservoirLevels;

            hydroInputsChecker.Execute(year, randomReservoirLevel);
        }
    }
    hydroInputsChecker.checkForErrors();

    NumSpaceManager numspaceManager(pNbMaxPerformedYearsInParallel);

    Concurrency::FutureSet results;
    std::mutex aggregationMutex;
    for (uint year = firstYear; year < endYear; ++year)
    {
        if (study.parameters.yearsFilter[year])
        {
            // If the year has not to be rerun, we skip the computation of the year.
            // Note that, when we enter for the first time in the "for" loop, all years of the set
            // have to be rerun (meaning : they must be run once). if(!batch.yearsFailed[y])
            // continue;

            auto task = std::make_shared<yearJob<ImplementationType>>(this,
                                                                      year,
                                                                      yearsFailed,
                                                                      numspaceManager,
                                                                      randomForParallelYears,
                                                                      study,
                                                                      state,
                                                                      pYearByYear,
                                                                      pDurationCollector,
                                                                      pResultWriter,
                                                                      simulationObserver_.get(),
                                                                      aggregationMutex);
            results.add(Concurrency::AddTask(*pQueueService, task));
        }
    }

    results.join();
    pResultWriter.flush();
    // On regarde si au moins une année du lot n'a pas trouvé de solution
    for (auto& [year, failed]: yearsFailed)
    {
        // Si une année du lot d'années n'a pas trouvé de solution, on arrête tout
        if (failed)
        {
            std::ostringstream msg;
            msg << "Year " << year + 1 << " has failed in the previous set of parallel year.";
            throw FatalError(msg.str());
        }
    }

    // Set to zero the random numbers of all parallel years
    randomForParallelYears.reset();

    if (study.parameters.writeMonteCarloResults())
    {
        // Writing annual costs statistics
        pAnnualStatistics.endStandardDeviations();
        pAnnualStatistics.writeToOutput(pResultWriter);
    }
}
} // namespace Antares::Solver::Simulation

#endif // __SOLVER_SIMULATION_SOLVER_HXX__
