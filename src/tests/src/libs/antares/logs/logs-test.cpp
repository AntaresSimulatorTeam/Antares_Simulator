// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define BOOST_TEST_MODULE LogsTest

#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <unit_test_utils.h>

#include <boost/test/data/test_case.hpp>
#include <boost/test/unit_test.hpp>

#include <antares/logs/logs.h>

using Antares::UnitTests::CaptureAntaresLogs;
namespace data = boost::unit_test::data;

BOOST_AUTO_TEST_SUITE(LogDoubleSuite)

// Below 1e10: "%f". From 1e10 on: "%e", so the output stays short whatever the magnitude.
BOOST_DATA_TEST_CASE_F(CaptureAntaresLogs,
                       double_is_logged_in_fixed_or_scientific_notation,
                       data::make({std::string("value 0.000000"),
                                   std::string("value 9999999999.000000"),
                                   std::string("value -9999999999.000000"),
                                   std::string("value 1.000000e+10"),
                                   std::string("value -1.000000e+10"),
                                   std::string("value 1.000000e+80"),
                                   std::string("value 1.000000e+300"),
                                   std::string("value nan"),
                                   std::string("value inf"),
                                   std::string("value -inf")})
                           ^ data::make({0.,
                                         9999999999.,
                                         -9999999999.,
                                         1.e+10,
                                         -1.e+10,
                                         1.e+80,
                                         1.e+300,
                                         std::numeric_limits<double>::quiet_NaN(),
                                         std::numeric_limits<double>::infinity(),
                                         -std::numeric_limits<double>::infinity()}),
                       expected,
                       value)
{
    Antares::logs.info() << "value " << value;
    BOOST_CHECK(getInfos().contains(expected));
}

BOOST_FIXTURE_TEST_CASE(small_double_is_logged_with_six_decimals, CaptureAntaresLogs)
{
    Antares::logs.info() << "value " << 1.5;
    BOOST_CHECK(getInfos().contains("value 1.500000"));
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(LogDisplayErrorInfosSuite)

BOOST_FIXTURE_TEST_CASE(no_errors_no_warnings, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(0, 0, "test message", false);
    BOOST_CHECK(getErrors().empty());
    BOOST_CHECK(getInfos().empty());
}

BOOST_FIXTURE_TEST_CASE(one_error_no_warnings_info, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(1, 0, "test message", false);
    BOOST_CHECK(getErrors().empty());
    BOOST_CHECK(getInfos().contains("Found 1 error: test message"));
}

BOOST_FIXTURE_TEST_CASE(one_error_no_warnings_error, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(1, 0, "test message", true);
    BOOST_CHECK(getInfos().empty());
    BOOST_CHECK(getErrors().contains("Found 1 error: test message"));
}

BOOST_FIXTURE_TEST_CASE(multiple_errors_no_warnings_info, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(5, 0, "test message", false);
    BOOST_CHECK(getErrors().empty());
    BOOST_CHECK(getInfos().contains("Found 5 errors: test message"));
}

BOOST_FIXTURE_TEST_CASE(multiple_errors_no_warnings_error, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(5, 0, "test message", true);
    BOOST_CHECK(getInfos().empty());
    BOOST_CHECK(getErrors().contains("Found 5 errors: test message"));
}

BOOST_FIXTURE_TEST_CASE(no_errors_one_warning_info, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(0, 1, "test message", false);
    BOOST_CHECK(getErrors().empty());
    BOOST_CHECK(getInfos().contains("Found 1 warning: test message"));
}

BOOST_FIXTURE_TEST_CASE(no_errors_one_warning_error, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(0, 1, "test message", true);
    BOOST_CHECK(getInfos().empty());
    BOOST_CHECK(getErrors().contains("Found 1 warning: test message"));
}

BOOST_FIXTURE_TEST_CASE(no_errors_multiple_warnings_info, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(0, 3, "test message", false);
    BOOST_CHECK(getErrors().empty());
    BOOST_CHECK(getInfos().contains("Found 3 warnings: test message"));
}

BOOST_FIXTURE_TEST_CASE(no_errors_multiple_warnings_error, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(0, 3, "test message", true);
    BOOST_CHECK(getInfos().empty());
    BOOST_CHECK(getErrors().contains("Found 3 warnings: test message"));
}

BOOST_FIXTURE_TEST_CASE(errors_and_warnings_info, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(2, 4, "test message", false);
    BOOST_CHECK(getErrors().empty());
    BOOST_CHECK(getInfos().contains("Found 2 errors and 4 warnings: test message"));
}

BOOST_FIXTURE_TEST_CASE(errors_and_warnings_error, CaptureAntaresLogs)
{
    LogDisplayErrorInfos(2, 4, "test message", true);
    BOOST_CHECK(getInfos().empty());
    BOOST_CHECK(getErrors().contains("Found 2 errors and 4 warnings: test message"));
}

BOOST_AUTO_TEST_SUITE_END()
