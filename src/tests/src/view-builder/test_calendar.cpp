// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define BOOST_TEST_MODULE views_calendar_tests
#define WIN32_LEAN_AND_MEAN

#include <string>

#include <boost/test/unit_test.hpp>

#include <antares/antares/fatal-error.h>
#include <antares/study/parameters.h>
#include <antares/view-builder/calendar.h>

using namespace Antares;
using namespace Antares::Data;
using Antares::ViewBuilder::calendarDate;
using Antares::ViewBuilder::calendarFirstDay;

namespace
{
constexpr int currentYear = 2026;

Parameters calendarParameters(const std::string& horizon,
                              MonthName firstMonth,
                              DayOfTheWeek firstJanuary,
                              bool leapYear)
{
    Parameters p;
    p.horizon = horizon;
    p.firstMonthInYear = firstMonth;
    p.dayOfThe1stJanuary = firstJanuary;
    p.leapYear = leapYear;
    return p;
}

std::string dateOfRow(const Parameters& p, unsigned row)
{
    return calendarDate(calendarFirstDay(p, currentYear), row);
}

// Message of the FatalError thrown by calendarFirstDay, empty when nothing is thrown.
std::string calendarError(const Parameters& p)
{
    try
    {
        calendarFirstDay(p, currentYear);
    }
    catch (const FatalError& e)
    {
        return e.what();
    }
    return {};
}

const std::string mondayNotLeapFix = " Fix: set 'horizon' to one of 2018, 2029, 2035 (no effect "
                                     "on results), or update january.1st/leapyear.";
} // namespace

BOOST_AUTO_TEST_SUITE(views_calendar)

BOOST_AUTO_TEST_CASE(january_horizon_starts_on_the_1st_of_january)
{
    BOOST_CHECK_EQUAL(dateOfRow(calendarParameters("2018", january, monday, false), 0),
                      "2018-01-01 00:00:00");
}

BOOST_AUTO_TEST_CASE(year_or_range_horizon_starts_the_year_before_when_the_year_starts_in_july)
{
    for (const auto* horizon: {"2030", "2029-2030", " 2029-2030 "})
    {
        BOOST_CHECK_EQUAL(dateOfRow(calendarParameters(horizon, july, tuesday, false), 0),
                          "2029-07-01 00:00:00");
    }
}

BOOST_AUTO_TEST_CASE(leap_year_has_a_29th_of_february)
{
    const auto p = calendarParameters("2024", january, monday, true);
    BOOST_CHECK_EQUAL(dateOfRow(p, 1416), "2024-02-29 00:00:00");
    BOOST_CHECK_EQUAL(dateOfRow(p, 1415), "2024-02-28 23:00:00");
}

BOOST_AUTO_TEST_CASE(february_start_checks_the_leap_year_of_its_first_year)
{
    // Period 2023-02-01 .. 2024-01-31: its February is in 2023, not a leap year.
    BOOST_CHECK_EQUAL(dateOfRow(calendarParameters("2024", february, monday, false), 0),
                      "2023-02-01 00:00:00");
}

BOOST_AUTO_TEST_CASE(C1_horizon_without_year)
{
    for (const auto* horizon: {"", "0", "abc", "2029-2031", "2029-"})
    {
        BOOST_CHECK_EQUAL(calendarError(calendarParameters(horizon, january, monday, false)),
                          "Calendar: 'horizon' = \"" + std::string(horizon)
                            + "\" gives no year. Expected YYYY, or YYYY-(YYYY+1) when "
                              "first-month-in-year is not january."
                            + mondayNotLeapFix);
    }
}

BOOST_AUTO_TEST_CASE(C2_range_horizon_with_january)
{
    BOOST_CHECK_EQUAL(calendarError(calendarParameters("2029-2030", january, monday, false)),
                      "Calendar: 'horizon' = \"2029-2030\" is a range but first-month-in-year = "
                      "january."
                        + mondayNotLeapFix);
}

BOOST_AUTO_TEST_CASE(C3_weekday_of_the_1st_of_january)
{
    BOOST_CHECK_EQUAL(calendarError(calendarParameters("2019", january, monday, false)),
                      "Calendar: 1 January 2019 is a Tuesday, but january.1st = Monday. Fix: set "
                      "'horizon' to one of 2007, 2018, 2029 (no effect on results), or update "
                      "january.1st/leapyear.");
}

BOOST_AUTO_TEST_CASE(C4_leap_year)
{
    BOOST_CHECK_EQUAL(calendarError(calendarParameters("2024", january, monday, false)),
                      "Calendar: 2024 is a leap year, but leapyear = false." + mondayNotLeapFix);
}

BOOST_AUTO_TEST_CASE(fix_years_are_found_around_a_non_leap_century)
{
    // No leap year starts on a Monday between 2086 and 2114.
    const std::string message = calendarError(calendarParameters("2100", january, monday, true));
    BOOST_CHECK(message.find("set 'horizon' to one of 2080, 2120 (") != std::string::npos);
}

BOOST_AUTO_TEST_CASE(all_failures_are_reported_together)
{
    const std::string fix = " Fix: set 'horizon' to one of 1990, 2001, 2007 (no effect on "
                            "results), or update january.1st/leapyear.";
    BOOST_CHECK_EQUAL(calendarError(calendarParameters("2000", january, monday, false)),
                      "Calendar: 1 January 2000 is a Saturday, but january.1st = Monday." + fix
                        + "\nCalendar: 2000 is a leap year, but leapyear = false." + fix);
}

BOOST_AUTO_TEST_SUITE_END()
