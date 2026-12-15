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
  Scenario: Calendar parameters are checked when all outputs are written
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the horizon is "2000"
    When I run antares simulator with --output=all
    Then the simulation fails
    And the message "Calendar: 1 January 2000 is a Saturday, but january.1st = Monday." is reported in the logs
    And the output file "simulation-tables" does not exist
