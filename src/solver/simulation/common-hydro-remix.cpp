// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <sstream>
#include <stdexcept>
#include <string>

#include <antares/exception/AssertionError.hpp>
#include <antares/logs/logs.h>
#include <antares/study/study.h>
#include <antares/utils/utils.h>
#include "antares/solver/simulation/common-eco-adq.h"
#include "antares/solver/simulation/remix-storage/create-storage-for-remix.h"
#include "antares/solver/simulation/remix-storage/remix-utils.h"
#include "antares/solver/simulation/remix-storage/shave-peaks-by-remix-storage-gen.h"
#include "antares/utils/vector-utils.h"

using namespace Antares::Utils;

namespace Antares::Solver::Simulation
{

const unsigned int HOURS_IN_WEEK = 168;

std::vector<double> extractLoadForCurrentWeek(const Data::Area& area,
                                              const unsigned year,
                                              const unsigned firstHourOfWeek)
{
    std::vector<double> load_to_return(HOURS_IN_WEEK, 0.);
    for (unsigned h = 0; h < HOURS_IN_WEEK; ++h)
    {
        load_to_return[h] = area.load.series.getColumn(year)[h + firstHourOfWeek];
    }
    return load_to_return;
}

std::vector<double> extractHydroPmin(const Data::Area& area,
                                     const unsigned year,
                                     const unsigned firstHourOfWeek)
{
    const double* hydroPmin = area.hydro.series->mingen.getColumn(year);
    return {hydroPmin + firstHourOfWeek, hydroPmin + firstHourOfWeek + HOURS_IN_WEEK};
}

std::shared_ptr<IStorageForRemix> extractHydroForRemix(const Data::Area& area,
                                                       PROBLEME_HEBDO& problem,
                                                       unsigned firstHourOfWeek)
{
    auto& weeklyResults = problem.ResultatsHoraires[area.index];

    auto& unsupE = weeklyResults.ValeursHorairesDeDefaillancePositive;
    auto& hydroGen = weeklyResults.TurbinageHoraire;
    auto& levels = weeklyResults.niveauxHoraires;
    const auto& hydroPmax = problem.CaracteristiquesHydrauliques[area.index]
                              .ContrainteDePmaxHydrauliqueHoraire;
    const auto hydroPmin = extractHydroPmin(area, problem.year, firstHourOfWeek);
    const double initLevel = problem.CaracteristiquesHydrauliques[area.index]
                               .NiveauInitialReservoir;
    const double capacity = area.hydro.reservoirCapacity;
    const double efficiency = area.hydro.pumpingEfficiency;
    const bool reservoirManagement = area.hydro.reservoirManagement;
    const auto& inflows = problem.CaracteristiquesHydrauliques[area.index].ApportNaturelHoraire;
    const auto& ovf = weeklyResults.debordementsHoraires;
    auto& pump = weeklyResults.PompageHoraire;
    const auto& pumpMax = problem.CaracteristiquesHydrauliques[area.index]
                            .ContrainteDePmaxPompageHoraire;

    return makeHydroForRemix(hydroGen,
                             unsupE,
                             levels,
                             hydroPmax,
                             hydroPmin,
                             inflows,
                             ovf,
                             pump,
                             pumpMax,
                             initLevel,
                             capacity,
                             efficiency,
                             reservoirManagement,
                             fmt::format("area '{}', reservoir 'hydro'", area.name));
}

std::span<const double> weekSubRange(const std::vector<double>& v, unsigned firstHourOfWeek)
{
    return {v.begin() + firstHourOfWeek, v.begin() + firstHourOfWeek + HOURS_IN_WEEK};
}

std::vector<double> extractSTSwithdrawalMax(const PROPERTIES& sts_properties,
                                            const unsigned firstHourOfWeek)
{
    auto subrange = weekSubRange(sts_properties.series->maxWithdrawalModulation, firstHourOfWeek);
    return subrange * sts_properties.withdrawalNominalCapacity;
}

std::vector<double> extractSTSinjectionMax(const PROPERTIES& sts_properties,
                                           const unsigned firstHourOfWeek)
{
    auto subrange = weekSubRange(sts_properties.series->maxInjectionModulation, firstHourOfWeek);
    return subrange * sts_properties.injectionNominalCapacity;
}

std::vector<double> extractSTSlowRuleCurve(const PROPERTIES& sts_properties,
                                           const unsigned firstHourOfWeek)
{
    auto subrange = weekSubRange(sts_properties.series->lowerRuleCurve, firstHourOfWeek);
    return subrange * sts_properties.reservoirCapacity;
}

std::vector<double> extractSTSupRuleCurve(const PROPERTIES& sts_properties,
                                          const unsigned firstHourOfWeek)
{
    auto subrange = weekSubRange(sts_properties.series->upperRuleCurve, firstHourOfWeek);
    return subrange * sts_properties.reservoirCapacity;
}

std::vector<double> extractSTSinflows(const PROPERTIES& sts_properties,
                                      const unsigned firstHourOfWeek,
                                      const unsigned year)
{
    std::vector<double> to_return(HOURS_IN_WEEK, 0.);
    for (unsigned h = 0; h < HOURS_IN_WEEK; ++h)
    {
        to_return[h] = sts_properties.series->inflows.getCoefficient(year, firstHourOfWeek + h);
    }
    return to_return;
}

static CumulationVariable toCumulationVariable(const std::string& variable)
{
    if (variable == "withdrawal")
    {
        return CumulationVariable::Withdrawal;
    }
    if (variable == "injection")
    {
        return CumulationVariable::Injection;
    }
    if (variable == "netting")
    {
        return CumulationVariable::Netting;
    }
    throw std::invalid_argument("Invalid cumulation constraint type: " + variable);
}

static CumulationSense toCumulationSense(const std::string& sense)
{
    if (sense == "greater")
    {
        return CumulationSense::Greater;
    }
    if (sense == "less")
    {
        return CumulationSense::Less;
    }
    return CumulationSense::Equal;
}

std::vector<CumulationConstraintForRemix> extractSTScumulationConstraints(
  const PROPERTIES& sts_properties,
  const unsigned firstHourOfWeek,
  const unsigned year)
{
    std::vector<CumulationConstraintForRemix> to_return;
    for (const auto& additionalConstraints: sts_properties.additionalConstraints)
    {
        const auto variable = toCumulationVariable(additionalConstraints->variable);
        const auto sense = toCumulationSense(additionalConstraints->operatorType);
        const auto& rhs = additionalConstraints->rhs().getColumn(year);

        for (const auto& constraint: additionalConstraints->constraints)
        {
            CumulationConstraintForRemix c{.hours = {},
                                           .variable = variable,
                                           .sense = sense,
                                           .rhs = 0.};
            // Hours of additional constraints are 1-based within the week
            for (const int hour: constraint.hours)
            {
                c.hours.push_back(hour - 1);
                c.rhs += rhs[firstHourOfWeek + hour - 1];
            }
            to_return.push_back(std::move(c));
        }
    }
    return to_return;
}

std::shared_ptr<IStorageForRemix> extractSTSforRemix(const Data::Area& area,
                                                     PROBLEME_HEBDO& problem,
                                                     unsigned stsIndex,
                                                     unsigned firstHourOfWeek)
{
    const auto& stsProperties = problem.ShortTermStorage[area.index][stsIndex];
    auto& weeklyResults = problem.ResultatsHoraires[area.index];
    auto& stsResults = weeklyResults.ShortTermStorage;

    auto& withdrawal = stsResults[stsIndex].withdrawal;
    auto& injection = stsResults[stsIndex].injection;
    auto& unsupE = weeklyResults.ValeursHorairesDeDefaillancePositive;
    auto& levels = stsResults[stsIndex].level;

    std::vector<double> overflows;
    if (stsProperties.allowOverflow)
    {
        overflows = stsResults[stsIndex].overflow;
    }
    else
    {
        size_t size = withdrawal.size();
        overflows.assign(size, 0.0);
    }

    const auto& withdrawalMax = extractSTSwithdrawalMax(stsProperties, firstHourOfWeek);
    const auto injectionMax = extractSTSinjectionMax(stsProperties, firstHourOfWeek);
    const auto& inflows = extractSTSinflows(stsProperties, firstHourOfWeek, problem.year);
    auto lowRuleCurve = extractSTSlowRuleCurve(stsProperties, firstHourOfWeek);
    auto upRuleCurve = extractSTSupRuleCurve(stsProperties, firstHourOfWeek);
    // Like the optimisation, a fixed final level replaces the rule curves at the last hour
    if (!stsProperties.initialLevelOptim)
    {
        lowRuleCurve.back() = upRuleCurve.back() = stsProperties.reservoirCapacity
                                                   * stsProperties.initialLevel;
    }
    const double withdrawalEff = stsProperties.withdrawalEfficiency;
    const double injectionEff = stsProperties.injectionEfficiency;
    const double initLevel = levels[0] - inflows[0] + overflows[0] - injectionEff * injection[0]
                             + withdrawalEff * withdrawal[0];

    return makeSTSforRemix(withdrawal,
                           unsupE,
                           levels,
                           withdrawalMax,
                           inflows,
                           overflows,
                           injection,
                           injectionMax,
                           lowRuleCurve,
                           upRuleCurve,
                           initLevel,
                           withdrawalEff,
                           injectionEff,
                           fmt::format("area '{}', reservoir '{}'", area.name, stsProperties.name),
                           extractSTScumulationConstraints(stsProperties,
                                                           firstHourOfWeek,
                                                           problem.year));
}

ListStorageForRemix extractListSTSforRemix(const Data::Area& area,
                                           PROBLEME_HEBDO& problem,
                                           const unsigned firstHourOfWeek)
{
    StorageListSort stsListSort;

    for (unsigned stsIndex{0}; stsIndex < area.shortTermStorage.count(); ++stsIndex)
    {
        const auto& stsProperties = problem.ShortTermStorage[area.index][stsIndex];
        const double withdrawalCapacity = stsProperties.withdrawalNominalCapacity;

        stsListSort.add(withdrawalCapacity,
                        extractSTSforRemix(area, problem, stsIndex, firstHourOfWeek));
    }

    return stsListSort.makeSortedList();
}

static void RunShavePeaks(const Data::AreaList& areas,
                          PROBLEME_HEBDO& problem,
                          uint firstHourOfWeek,
                          IResultWriter* writer)
{
    std::stringstream debugStream;
    areas.each(
      [&](const Data::Area& area)
      {
          auto& weeklyResults = problem.ResultatsHoraires[area.index];

          // Arguments of remix algorithm that are invariant whatever the storage
          const auto load = extractLoadForCurrentWeek(area, problem.year, firstHourOfWeek);
          auto& unsupE = weeklyResults.ValeursHorairesDeDefaillancePositive;
          const auto& spillage = weeklyResults.ValeursHorairesDeDefaillanceNegative;

          ListStorageForRemix listStorage;

          listStorage.push_back(extractHydroForRemix(area, problem, firstHourOfWeek));

          auto stsForRemix = extractListSTSforRemix(area, problem, firstHourOfWeek);
          listStorage.insert(listStorage.end(), stsForRemix.begin(), stsForRemix.end());

          try
          {
              checkInput(load, unsupE, spillage, listStorage);
              shavePeaksByRemixingStorageGen(load, unsupE, spillage, listStorage);
              if (writer)
              {
                  collectRemixDebugInfo(listStorage, debugStream);
              }
          }
          catch (std::invalid_argument&)
          {
              throw;
          }
          catch (std::exception& e)
          {
              std::string msg = fmt::format(fmt::runtime("(MC year {}, area '{}', week {}) : {}"),
                                            problem.year + 1,
                                            area.id,
                                            (firstHourOfWeek + 1) / HOURS_IN_WEEK,
                                            e.what());
              logs.warning(msg);
          }
      });

    if (writer)
    {
        std::string filename("remix-" + std::to_string(problem.year) + "-"
                             + std::to_string(problem.weekInTheYear) + ".csv");
        std::string s = debugStream.str();
        writer->addEntryFromBuffer(filename, s);
    }
}

void RemixHydroForAllAreas(const Data::AreaList& areas,
                           PROBLEME_HEBDO& problem,
                           const Data::Parameters& params,
                           uint hourInYear,
                           IResultWriter& resultWriter)
{
    if (params.shedding.policy != Data::shpShavePeaks)
    {
        return;
    }

    try
    {
        RunShavePeaks(areas,
                      problem,
                      hourInYear,
                      params.remixStorageDebug ? &resultWriter : nullptr);
    }
    catch (std::invalid_argument& invalidArgExc)
    {
        throw Data::AssertionError(invalidArgExc.what());
    }
}
} // namespace Antares::Solver::Simulation
