Feature: Views calendar

  @short
  Scenario: Inconsistent calendar parameters stop a run with simulation tables before any optimisation
    # 1 January 2000 is a Saturday of a leap year; the study says Monday, not leap.
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the horizon is "2000"
    When I run antares simulator with --output=simulation-tables
    Then the simulation fails
    And the message "Calendar: 1 January 2000 is a Saturday, but january.1st = Monday. Fix: set 'horizon' to one of 1990, 2001, 2007" is reported in the logs
    And the message "Calendar: 2000 is a leap year, but leapyear = false." is reported in the logs
    And the output file "simulation-tables" does not exist

  @short
  Scenario: Calendar parameters are not checked when no simulation table is written
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the horizon is "2000"
    When I run antares simulator
    Then the simulation succeeds

  @short
  Scenario Outline: The views calendar dates every time step of the simulation tables
    # hybrid_week_2: horizon 2001, 1 January 2001 is a Monday. simulation.start = <start>:
    # the calendar runs from hour 0 to the last hour of the simulated week.
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the simulation runs one week from day <start>
    When I run antares simulator with --output=simulation-tables
    Then the simulation succeeds
    And the views calendar has <rows> rows starting on "2001-01-01 00:00:00"
    And every time step of the simulation tables is in the views calendar

    Examples:
      | start | rows |
      | 1     | 168  |
      | 4     | 240  |
      | 8     | 336  |

  @short
  Scenario: The views calendar of a year starting in july starts the year before
    # 1 January 2018 is a Monday and 2018 is not a leap year, as the study says: hour 0 is 1 July 2017.
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the first month of the year is "july"
    And the horizon is "2017-2018"
    And the simulation runs one week from day 4
    When I run antares simulator with --output=simulation-tables
    Then the simulation succeeds
    And the views calendar has 240 rows starting on "2017-07-01 00:00:00"
    And every time step of the simulation tables is in the views calendar

  @short
  Scenario: No views calendar without simulation tables
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    When I run antares simulator
    Then the simulation succeeds
    And the output file "views/input/calendar.csv" does not exist
    And the message "Calendar not written" is not reported in the logs

  @short
  Scenario: No views calendar with a daily simplex range
    # simplex-range = day is deprecated: the study loads only with --force.
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the simplex range is "day"
    When I run antares simulator with --force --output=simulation-tables
    Then the simulation succeeds
    And the message "Calendar not written: simplex-range = day is deprecated and not supported" is reported in the logs
    And the output file "views/input/calendar.csv" does not exist

  @short
  Scenario: Calendar parameters are checked when all outputs are written
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the horizon is "2000"
    When I run antares simulator with --output=all
    Then the simulation fails
    And the message "Calendar: 1 January 2000 is a Saturday, but january.1st = Monday." is reported in the logs
    And the output file "simulation-tables" does not exist

  @short
  Scenario: A range horizon is accepted when the year does not start in january
    # 1 January 2018 is a Monday and 2018 is not a leap year, as the study says.
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the first month of the year is "july"
    And the horizon is "2017-2018"
    When I run antares simulator with --output=simulation-tables
    Then the simulation succeeds

  @short
  Scenario: A range horizon is rejected when the year starts in january
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the horizon is "2017-2018"
    When I run antares simulator with --output=simulation-tables
    Then the simulation fails
    And the message "is a range but first-month-in-year = january." is reported in the logs

  @short
  Scenario: A range horizon of non consecutive years gives no year
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the first month of the year is "july"
    And the horizon is "2017-2019"
    When I run antares simulator with --output=simulation-tables
    Then the simulation fails
    And the message "gives no year. Expected YYYY, or YYYY-(YYYY+1) when first-month-in-year is not january." is reported in the logs

  @short
  Scenario: Simulation tables are written with a zip output
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the first month of the year is "july"
    And the horizon is "2017-2018"
    When I run antares simulator with --output=simulation-tables --zip-output
    Then the simulation succeeds
    And the output file "simulation-tables/simulation-table-0-optim-nb-1.csv" exists
