// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/study/InactiveComponentsAnalyzerBuilder.h"

#include <algorithm>
#include <unordered_set>

#include <antares/solver/modeler/ModelerData.h>
#include <antares/study/area/constants.h>
#include <antares/study/study.h>
#include <antares/utils/utils.h>

namespace Antares::Data
{

namespace
{
bool columnIsAllZero(const Matrix& matrix, unsigned column)
{
    const auto& values = matrix[column];
    return std::all_of(values.begin(), values.end(), Utils::isZero);
}

// A component can have several chronicles (columns) in its matrix, only some
// of which are ever drawn by the scenario builder / TS-number generator for
// this study's Monte-Carlo years (`ts.timeseriesNumbers`, filled once, before
// the simulation loop, in TimeSeriesNumbers::Generate). A chronicle that
// exists in the file but is never selected for any year should not keep the
// component "active": only the selected chronicles matter.
bool selectedColumnsAreAllZero(const TimeSeries& ts)
{
    const uint32_t nbYears = ts.timeseriesNumbers.height();
    if (nbYears == 0 || ts.numberOfColumns() <= 1)
    {
        return ts.numberOfColumns() == 0
               || ts.timeSeries.containsOnlyZero([](double value)
                                                 { return Utils::isZero(value) ? 0. : value; });
    }
    for (uint32_t year = 0; year < nbYears; ++year)
    {
        const double* values = ts.getColumn(year);
        for (uint32_t h = 0; h < ts.timeSeries.height(); ++h)
        {
            if (!Utils::isZero(values[h]))
            {
                return false;
            }
        }
    }
    return true;
}
} // namespace

std::shared_ptr<const InactiveComponentsAnalyzer> BuildInactiveComponentsAnalyzer(
  const Study& study)
{
    auto analyzer = std::make_shared<InactiveComponentsAnalyzer>();

    std::unordered_set<const AreaLink*> modelerCapacityLinks;
    if (const auto* modelerData = study.getModelerData(); modelerData && modelerData->system)
    {
        for (const auto& component: modelerData->system->Components())
        {
            for (const auto& [portId, connection]: component.portToLinkCapacityConnections())
            {
                if (const auto* link = study.areas.findLink(connection.from, connection.to))
                {
                    modelerCapacityLinks.insert(link);
                }
            }
        }
    }

    uint32_t interco = 0;
    for (uint32_t pays = 0; pays < study.areas.size(); ++pays)
    {
        const auto& area = *(study.areas[pays]);

        analyzer->setLoadAllZero(pays, selectedColumnsAreAllZero(area.load.series));
        if (area.hydro.series)
        {
            analyzer->setRorAllZero(pays, selectedColumnsAreAllZero(area.hydro.series->ror));
            analyzer->setHydroInflowAllZero(pays,
                                            selectedColumnsAreAllZero(area.hydro.series->storage));
        }
        else
        {
            analyzer->setRorAllZero(pays, true);
            analyzer->setHydroInflowAllZero(pays, true);
        }
        analyzer->setSolarAllZero(pays, selectedColumnsAreAllZero(area.solar.series));
        analyzer->setWindAllZero(pays, selectedColumnsAreAllZero(area.wind.series));
        for (unsigned column = 0; column < fhhMax; ++column)
        {
            analyzer->setMiscGenColumnAllZero(pays, column, columnIsAllZero(area.miscGen, column));
        }

        // Link indices are global across areas. Keep this area/link traversal in
        // sync with generateSystemLegacyComponents: both follow study.areas order
        // and each area's ordered `links` map, matching runtime's link indexing.
        for (const auto& [linkName, link]: area.links)
        {
            const bool bothDirectionsAllZero = selectedColumnsAreAllZero(link->directCapacities)
                                               && selectedColumnsAreAllZero(
                                                 link->indirectCapacities);
            const bool ignored = link->transmissionCapacities == LocalTransmissionCapacities::null;
            // Modeler capacities replace the legacy series and can activate an all-zero link.
            analyzer->setLinkAllZero(interco,
                                     !modelerCapacityLinks.contains(link)
                                       && (bothDirectionsAllZero || ignored));
            ++interco;
        }
    }

    return analyzer;
}

} // namespace Antares::Data
