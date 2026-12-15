// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <chrono>
#include <string>

namespace Antares::Data
{
class Parameters;
}

namespace Antares::ViewBuilder
{

/**
 * \brief First day of the simulation year (S-M0-01), from the calendar parameters
 * of generaldata.ini: horizon, first-month-in-year, january.1st and leapyear.
 *
 * horizon names the year containing the 1 January inside the simulated period:
 * "YYYY", or "YYYY-(YYYY+1)" when first-month-in-year is not january. The weekday
 * of that January 1 must be january.1st, and leapyear must match the year holding
 * the February of the period.
 *
 * \param currentYear reference year of the suggested horizons when horizon gives no year
 * \throws FatalError listing every inconsistency, each with the horizons that would fix it
 */
std::chrono::sys_days calendarFirstDay(const Data::Parameters& parameters, int currentYear);

/// \brief "YYYY-MM-DD HH:MM:SS" of the time step `hour` hours after firstDay 00:00:00.
std::string calendarDate(std::chrono::sys_days firstDay, unsigned hour);

} // namespace Antares::ViewBuilder
