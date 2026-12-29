// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/view-builder/calendar.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fmt/format.h>
#include <optional>
#include <vector>

#include <antares/antares/constants.h>
#include <antares/antares/fatal-error.h>
#include <antares/date/date.h>
#include <antares/io/outputs/SimulationTableGenerator.h>
#include <antares/study/parameters.h>
#include <antares/utils/utils.h>
#include <antares/writer/i_writer.h>

using namespace std::chrono;

namespace Antares::ViewBuilder
{
namespace
{
// A ±14 years window holds a fix, except around a non-leap century, where ±20 years does.
constexpr int candidateWindow = 14;
constexpr int widestCandidateWindow = 20;

std::optional<int> parseYear(const std::string& text)
{
    if (text.size() != 4
        || !std::ranges::all_of(text, [](unsigned char c) { return std::isdigit(c); })
        || text == "0000")
    {
        return std::nullopt;
    }
    return std::stoi(text);
}

DayOfTheWeek weekdayOfFirstJanuary(int year)
{
    const weekday wd{sys_days{std::chrono::year{year} / January / 1}};
    return static_cast<DayOfTheWeek>(wd.iso_encoding() - 1); // DayOfTheWeek: monday = 0
}

// Year of the February inside the simulated period.
int februaryYear(int januaryYear, MonthName firstMonth)
{
    return firstMonth == february ? januaryYear - 1 : januaryYear;
}

int startYear(int januaryYear, MonthName firstMonth)
{
    return firstMonth == january ? januaryYear : januaryYear - 1;
}

bool weekdayMatches(int januaryYear, const Data::Parameters& p)
{
    return weekdayOfFirstJanuary(januaryYear) == p.dayOfThe1stJanuary;
}

bool leapYearMatches(int januaryYear, const Data::Parameters& p)
{
    return std::chrono::year{februaryYear(januaryYear, p.firstMonthInYear)}.is_leap() == p.leapYear;
}

std::string candidates(int referenceYear, const Data::Parameters& p, int window = candidateWindow)
{
    std::string list;
    for (int candidateYear = referenceYear - window; candidateYear <= referenceYear + window;
         ++candidateYear)
    {
        if (weekdayMatches(candidateYear, p) && leapYearMatches(candidateYear, p))
        {
            list += (list.empty() ? "" : ", ") + std::to_string(candidateYear);
        }
    }
    if (list.empty() && window < widestCandidateWindow)
    {
        return candidates(referenceYear, p, widestCandidateWindow);
    }
    return list;
}
} // namespace

sys_days calendarFirstDay(const Data::Parameters& parameters, int currentYear)
{
    const std::string horizon = stringTrim(parameters.horizon);
    const MonthName firstMonth = parameters.firstMonthInYear;

    std::optional<int> januaryYear;
    int referenceYear = currentYear;
    std::vector<std::string> failures;

    const auto dash = horizon.find('-');
    const auto first = parseYear(horizon.substr(0, dash));
    if (dash == std::string::npos)
    {
        januaryYear = first;
    }
    else if (const auto second = parseYear(horizon.substr(dash + 1));
             first && second && *second == *first + 1)
    {
        if (firstMonth == january)
        {
            referenceYear = *first;
            failures.push_back("Calendar: 'horizon' = \"" + horizon
                               + "\" is a range but first-month-in-year = january.");
        }
        else
        {
            januaryYear = second;
        }
    }

    if (januaryYear)
    {
        referenceYear = *januaryYear;
        if (!weekdayMatches(*januaryYear, parameters))
        {
            failures.push_back("Calendar: 1 January " + std::to_string(*januaryYear) + " is a "
                               + Date::DayOfTheWeekToString(weekdayOfFirstJanuary(*januaryYear))
                               + ", but january.1st = "
                               + Date::DayOfTheWeekToString(parameters.dayOfThe1stJanuary) + ".");
        }
        if (!leapYearMatches(*januaryYear, parameters))
        {
            const int yearContainingFebruary = februaryYear(*januaryYear, firstMonth);
            failures.push_back("Calendar: " + std::to_string(yearContainingFebruary) + " is "
                               + (parameters.leapYear ? "not a" : "a")
                               + " leap year, but leapyear = "
                               + (parameters.leapYear ? "true" : "false") + ".");
        }
    }
    else if (failures.empty())
    {
        failures.push_back("Calendar: 'horizon' = \"" + horizon
                           + "\" gives no year. Expected YYYY, or YYYY-(YYYY+1) when "
                             "first-month-in-year is not january.");
    }

    if (!failures.empty())
    {
        const std::string fix = " Fix: set 'horizon' to one of "
                                + candidates(referenceYear, parameters)
                                + " (no effect on results), or update january.1st/leapyear.";
        std::string message;
        for (const auto& failure: failures)
        {
            message += (message.empty() ? "" : "\n") + failure + fix;
        }
        throw FatalError(message);
    }

    return sys_days{std::chrono::year{startYear(*januaryYear, firstMonth)}
                    / month{static_cast<unsigned>(firstMonth) + 1} / 1};
}

std::string calendarDate(sys_days firstDay, unsigned hour)
{
    const year_month_day date{firstDay + days{hour / 24}};
    char buffer[32];
    std::snprintf(buffer,
                  sizeof(buffer),
                  "%04d-%02u-%02u %02u:00:00",
                  static_cast<int>(date.year()),
                  static_cast<unsigned>(date.month()),
                  static_cast<unsigned>(date.day()),
                  hour % 24);
    return buffer;
}

namespace
{
std::string calendarRow(sys_days firstDay, unsigned index, unsigned block)
{
    return fmt::format("{},{},{}\n", index, block, calendarDate(firstDay, index));
}

// Hours before the first simulated week: no table row uses them, they are all in block 0.
std::string rowsBeforeFirstWeek(sys_days firstDay, unsigned firstHour)
{
    std::string rows;
    for (unsigned hour = 0; hour < firstHour; ++hour)
    {
        rows += calendarRow(firstDay, hour, 0);
    }
    return rows;
}

// The fill context and block origin of a weekly optimisation (LpFiller::buildFillContext,
// LegacyBlockOrigin), so the rows carry the same indices as the simulation tables.
std::string rowsOfWeek(sys_days firstDay, unsigned firstHour, unsigned week)
{
    using Constants::nbHoursInAWeek;
    const unsigned weekStart = firstHour + week * nbHoursInAWeek;
    const LinearProblem::Api::FillContext fillContext(0,
                                                      nbHoursInAWeek - 1,
                                                      weekStart,
                                                      weekStart + nbHoursInAWeek - 1,
                                                      0);
    const IO::Outputs::BlockOrigin origin{.block = week, .firstTimeStep = weekStart};

    std::string rows;
    for (unsigned hour = 0; hour < nbHoursInAWeek; ++hour)
    {
        const auto time = IO::Outputs::toTimeBlock(fillContext, origin, hour);
        rows += calendarRow(firstDay, static_cast<unsigned>(*time.absoluteTimeIndex), time.block);
    }
    return rows;
}
} // namespace

void exportCalendar(const Data::Parameters& parameters,
                    sys_days firstDay,
                    Solver::IResultWriter& resultWriter)
{
    std::string csv = "absolute_time_index,block,granular_date\n";

    // First hour of the first simulated week, as pStartTime in the solver's week loop.
    const unsigned firstHour = 24 * parameters.simulationDays.first;
    csv += rowsBeforeFirstWeek(firstDay, firstHour);
    for (unsigned week = 0; week < parameters.simulationDays.numberOfWeeks(); ++week)
    {
        csv += rowsOfWeek(firstDay, firstHour, week);
    }
    resultWriter.addEntryFromBuffer("views/input/calendar.csv", csv);
}

} // namespace Antares::ViewBuilder
