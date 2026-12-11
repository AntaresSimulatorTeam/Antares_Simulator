Feature: hybrid (simulator+modeler) studies

  @short
  Scenario: 001 One node - passive + modeler test 1_1
    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/001 One node - passive"
    When I run antares simulator
    Then the simulation succeeds

  @short
  Scenario: 002 Thermal fleet - Base + modeler test 1_1
    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/002 Thermal fleet - Base"
    When I run antares simulator
    Then the simulation succeeds
    And the annual system cost is 27288600
    And in area "AREA", during year 1, loss of load lasts 1 hours
    And in area "AREA", unsupplied energy on "2 JAN 09:00" of year 1 is of 52 MW

  @short
  Scenario: Empty legacy node with one generator component and one load component (168h simplex)
    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/3_6_0"
    When I run antares simulator with --output=all
    Then the simulation succeeds
    And the simulation takes less than 10 seconds
    # 100MW @ 0.3€/MW/h, for 1 week = 5040 €
    # for now, modeler costs does not figure in system cost txt
    And the annual system cost is 0
    And in area "NODE", during year 1, loss of load lasts 0 hours
    And the modeler outputs contain the following entries
      | block | component | output                 | timestep  | scenario | value |
      |       | gen1      | generation.flow_field  | 0-23      | 0-4      | 100   |
      |       | gen1      | generation.flow_field  | 6184-6230 | 0-4      | 100   |
      | 0-51  | load1     | consumption.flow_field |           | 0-4      | -100  |

  @short
  Scenario: Hybrid area-connection price field lets a GEMS component compute the legacy area's marginal price
    # gen1 (max_p=60, prop_cost=0.3) is cheaper than gen2 (max_p=100, prop_cost=5.0); together
    # they cover load1's constant 100 MW demand. gen1 is pinned at its 60 MW cap, so gen2 (at
    # 40 MW, strictly inside its bound) sets the area's marginal price: 5.0.
    # gen1's "profit" extra-output -- (sum_connections(generation.price) - prop_cost) * p --
    # is therefore (5.0 - 0.3) * 60 = 282, not 0: its own cost no longer determines the price it
    # sees. If the area-connection 'price' field were broken (e.g. always 0), profit would be
    # -18 instead (-0.3 * 60). gen2, being the marginal unit, earns 0 profit, same as gen1 did
    # in the simpler single-generator case.
    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/hybrid_price_connection"
    When I run antares simulator with --output=all
    Then the simulation succeeds
    And the modeler outputs contain the following entries with relative tolerance 0.001
      | block | component | output | timestep  | scenario | value |
      |       | gen1      | profit | 0-23      | 0-4      | 282   |
      |       | gen1      | profit | 8712-8735 | 0-4      | 282   |
    And the modeler outputs contain the following entries with relative tolerance 10
      | block | component | output | timestep  | scenario | value |
      |       | gen2      | profit | 0-23      | 0-4      | 0     |
      |       | gen2      | profit | 8712-8735 | 0-4      | 0     |

  @short
  Scenario: Hybrid area-connection price field is 0 on a MILP resolution
    # Same study as the scenario above, run with unit-commitment-mode = milp. OR-Tools does not
    # provide dual values on a MIP problem (MPConstraint::dual_value() fails), so the legacy
    # area's price seen by the components is 0, as for legacy marginal costs in MILP.
    # gen1 profit is therefore (0 - 0.3) * 60 = -18 and gen2's is (0 - 5.0) * 40 = -200.
    # The run must not fail on the unavailable duals.
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_price_connection"
    And the unit commitment mode is "milp"
    And the linear solver is highs
    When I run antares simulator with --output=all
    Then the simulation succeeds
    And the modeler outputs contain the following entries with relative tolerance 0.001
      | block | component | output | timestep  | scenario | value |
      |       | gen1      | profit | 0-23      | 0-4      | -18   |
      |       | gen1      | profit | 8712-8735 | 0-4      | -18   |
      |       | gen2      | profit | 0-23      | 0-4      | -200  |
      |       | gen2      | profit | 8712-8735 | 0-4      | -200  |

  @short
  Scenario: Legacy node with one legacy load (up to 5952 MW) and wind, and one generator component (max_p=6200) (168h simplex)
    # copy of short test 002, with no legacy thermal cluster, replaced by one component
    #
    # The reference folder holds the two optimisation stages only, which is
    # every table the solver wrote before the post-process stages existed. The
    # run is restricted to those two so the comparison stays a comparison of
    # contents: adding a stage would otherwise silently go unchecked here
    # (compare_folders walks the reference side), and the reference would have
    # to be regenerated for every stage the solver learns to emit. The full set
    # is covered by the scenario below. The table files are in the dedicated
    # simulation-tables subdirectory of each output.
    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/3_6_1"
    When I run antares simulator with --output=all --simulation-table-stages=optim-nb-1,optim-nb-2
    Then the simulation succeeds
    And the simulation takes less than 5 seconds
    # for now, modeler costs does not figure in system cost txt
    And the annual system cost is 0
    And in area "AREA", during year 1, loss of load lasts 0 hours
    And the simulation tables cover exactly the stages "optim-nb-1, optim-nb-2"
    And simulation tables match the references

  @short
  Scenario: An unrestricted hybrid run also writes the post-process stages
    # Counterpart to the scenario above: with no --simulation-table-stages the
    # run produces every stage it reaches. 3_6_1 has no adequacy patch, so
    # adq-patch is not among them -- peak-shaving is the one post-process
    # stage this study runs.
    #
    # The two optimisation stages are the ones the reference pins, so they are
    # checked here only for being the same tables, unchanged by the extra stage
    # being written alongside them. peak-shaving is checked on its own values:
    # the study has no managed hydro, so remix moves nothing and the stage
    # carries optim-nb-2's solution forward.
    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/3_6_1"
    When I run antares simulator with --output=all
    Then the simulation succeeds
    And the simulation tables cover exactly the stages "optim-nb-1, optim-nb-2, peak-shaving"
    And the modeler outputs are read from stage "optim-nb-2"
    And the modeler outputs contain the following entries
      | block | component | output | timestep | scenario | value |
      | 0     | gen1      | p      | 0        | 0        | 3878  |
      | 0     | gen1      | p      | 1        | 0        | 3572  |
    And the modeler outputs are read from stage "peak-shaving"
    And the modeler outputs contain the following entries
      | block | component | output | timestep | scenario | value |
      | 0     | gen1      | p      | 0        | 0        | 3878  |
      | 0     | gen1      | p      | 1        | 0        | 3572  |

  @short
  Scenario: Legacy node with one legacy load (up to 5952 MW) and wind, and one generator component (max_p=5900) (168h simplex)
    # copy of previous case, with reduced max_p on generator => loss of load of 52MW on 1 hour
    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/3_6_2"
    When I run antares simulator
    Then the simulation succeeds
    And the simulation takes less than 5 seconds
    # for now, modeler costs does not figure in system cost txt
    And the annual system cost is 520000
    And in area "AREA", during year 1, loss of load lasts 1 hours
    And in area "AREA", during year 1, total unsupplied energy is 52 MWh

  @short
  Scenario: Legacy node with one legacy thermal cluster, and one load component (constant load of 3000 MW)
    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/3_6_3"
    When I run antares simulator
    Then the simulation succeeds
    And the simulation takes less than 5 seconds
    # for now, modeler costs does not figure in system cost txt
    And the annual system cost is 17640000.0
    And in area "AREA", during year 1, loss of load lasts 0 hours
    And in area "AREA", during year 1, hourly production of "base" is always equal to 3000 MWh

  @short
  Scenario: Legacy node with one legacy load (up to 5952 MW) and wind, and one generator component (168h simplex)
    # copy of test 3_6_1, both weeks are clones
    # except max_p of the generator component is 6200 in first week, 5900 in second
    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/3_6_4"
    When I run antares simulator
    Then the simulation succeeds
    And the simulation takes less than 5 seconds
    # for now, modeler costs does not figure in system cost txt
    And the annual system cost is 520000
    And in area "AREA", during year 1, week 1, loss of load lasts 0 hours
    And in area "AREA", during year 1, week 2, loss of load lasts 1 hours
    And in area "AREA", during year 1, total unsupplied energy is 52 MWh

  @short
  Scenario: Invalid study - scenario-independent variable
    Given the solver study path is "Antares_Simulator_Tests_NR/invalid-studies/hybrid/Scenario-independent variable"
    When I run antares simulator
    Then the simulation fails
    And the message "Scenario-independent variables are not supported in hybrid studies" is reported in the logs

  @short
  Scenario: Two studies with same structure should have the same objective value at each time step
    Given the study path 1 is "Antares_Simulator_Tests_NR/hybrid/14_1/five_steps_hybrid_fixed_load"
    And the study path 2 is "Antares_Simulator_Tests_NR/hybrid/14_1/five_steps_hybrid_flexible_load"
    When I run antares simulator on all studies with --output=simulation-tables
    Then all simulations succeed
    And for each time step, all studies have the same objective value


  @short
  Scenario: Thermal capacity connection: on one node (= area, thermal cluster = continuous_generator_candidate), one timestep and one scenario with one candidate.

    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/13_1_thermal_add_on/"
    When I run antares simulator with --named-mps-problems
    Then the simulation succeeds
    And the simulation takes less than 15 seconds
    Then for each weekly problem, verify the "MaxGenerationFromCapacity" constraint exists for all time steps for thermal cluster continuous_generator_candidate in area area.
    And enforces: DispatchableProduction - thermal_add_on.p_max < 0 for the thermal capacity connection between GEMS and the continuous_generator_candidate thermal cluster in area area.

  @short
  Scenario: Thermal capacity connection: on one node (= area, thermal cluster = continuous_generator_candidate), one timestep and one scenario with two candidates: one continuous and one discrete..

    Given the solver study path is "Antares_Simulator_Tests_NR/valid-milp/13_2_thermal_add_on/"
    When I run antares simulator with --named-mps-problems
#    Then the simulation succeeds
#    And the simulation takes less than 15 seconds
    Then for each weekly problem, verify the "MaxGenerationFromCapacity" constraint exists for all time steps for thermal cluster continuous_generator_candidate in area area.
    And for each weekly problem, verify the "MaxGenerationFromCapacity" constraint exists for all time steps for thermal cluster discrete_generator_candidate in area area.
    And enforces: DispatchableProduction - thermal_add_on_continuous.p_max < 0 for the thermal capacity connection between GEMS and the continuous_generator_candidate thermal cluster in area area.
    And enforces: DispatchableProduction - thermal_add_on_discrete.p_max < 0 for the thermal capacity connection between GEMS and the discrete_generator_candidate thermal cluster in area area.

  @short
  Scenario: A load from GEMS is taken into account in balance constraint

    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/3_8/"
    When I run antares simulator with --named-mps-problems --output=simulation-tables
    Then the simulation succeeds
    And the simulation takes less than 10 seconds
	And the objective value is 186360
	Then for first week, area balance RHS (for area unique) is first -12, -13, -14, -15, -16, then equals constant -11

  @short
  Scenario: Hybrid CSR does not add GEMS load twice to DENS
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/adequacy-patch-CSR/adq-patch-CSR-test-case-v02"
    And the adequacy patch price-taking order is "DENS"
    And the CSR initiation threshold is 0
    And in input "bindingconstraints/bindingconstraints.ini" section "0" variable "enabled" is set to "false"
    And in input "bindingconstraints/bindingconstraints.ini" section "2" variable "enabled" is set to "false"
    And in input "load/series/load_areain-1.txt" the time series is emptied
    And in input "links/areain-1/capacities/areaout-1_direct.txt" the time series is emptied
    And in input "links/areain-1/capacities/areaout-1_indirect.txt" the time series is emptied
    And in input "links/areain-1/capacities/virtual-1_direct.txt" the time series is emptied
    And in input "links/areain-1/capacities/virtual-1_indirect.txt" the time series is emptied
    And in input "links/areain-2/capacities/areaout-2_direct.txt" the time series is emptied
    And in input "links/areain-2/capacities/areaout-2_indirect.txt" the time series is emptied
    And a GEMS component injects 200 MW with an ENS bound of 30 MW in area "areain-1"
    When I run antares simulator with --output=simulation-tables
    Then the simulation succeeds
    # Area 1 has a surplus and DENS is zero; it must not shed energy to spill
    # more while area 2 is in deficit. CSR is forced on by the threshold above.
    And the modeler outputs from stage "adq-patch" contain the following entries with relative tolerance 1e-4
      | block | component | output                     | timestep | scenario | value |
      | 0     | areain-1  | domestic_unsupplied_energy | 0        | 0        | 0     |
      | 0     | areain-1  | unsupplied_energy          | 0        | 0        | 0     |
      | 0     | areain-2  | domestic_unsupplied_energy | 0        | 0        | 200   |
      | 0     | areain-2  | unsupplied_energy          | 0        | 0        | 100   |

  @short
  Scenario: Hybrid CSR uses variable GEMS bounds at the triggered hour
    # The GEMS load is 10 MW at the first hour and 100 MW afterwards. At hour 5,
    # CSR can allocate 300 MW of ENS to areain-1; reading hour 0 instead would
    # cap it at 210 MW (the 200 MW legacy load plus the wrong 10 MW bound).
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/adequacy-patch-CSR-variable-bound"
    And the adequacy patch price-taking order is "DENS"
    And the CSR initiation threshold is 0
    And in input "bindingconstraints/bindingconstraints.ini" section "0" variable "enabled" is set to "false"
    And in input "bindingconstraints/bindingconstraints.ini" section "2" variable "enabled" is set to "false"
    And in input "links/areain-1/capacities/areaout-1_direct.txt" the time series is emptied
    And in input "links/areain-1/capacities/areaout-1_indirect.txt" the time series is emptied
    And in input "links/areain-1/capacities/virtual-1_direct.txt" the time series is emptied
    And in input "links/areain-1/capacities/virtual-1_indirect.txt" the time series is emptied
    And in input "links/areain-2/capacities/areaout-2_direct.txt" the time series is emptied
    And in input "links/areain-2/capacities/areaout-2_indirect.txt" the time series is emptied
    When I run antares simulator with --output=simulation-tables
    Then the simulation succeeds
    And the modeler outputs from stage "adq-patch" contain the following entries with relative tolerance 1e-4
      | block | component | output            | timestep | scenario | value |
      | 0     | areain-1  | unsupplied_energy | 0        | 0        | 210   |
      | 0     | areain-1  | unsupplied_energy | 5        | 0        | 300   |
      | 0     | areain-1  | unsupplied_energy | 30       | 0        | 100   |

  @short
  Scenario: Scenario-independent GEMS time-series ignores scenario builder

    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/parameter-scenario-independent/"
    When I run antares simulator with --named-mps-problems --output=simulation-tables
    Then the simulation succeeds
    And the simulation takes less than 10 seconds

  @short
  Scenario: Use simulation week properly for GEMS components

    Given the solver study path is "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2/"
    When I run antares simulator with --output=simulation-tables
    Then the simulation succeeds
    And the simulation takes less than 10 seconds
    And the modeler outputs contain the following entries
      | block | component | output                 | timestep  | scenario | value |
      |       | gen1      | generation.flow_field  | 168-335   | 0        | 100   |
      |       | load1     | consumption.flow_field | 168-335 | 0        | -100  |
    And the objective value is 5040

  @short
  Scenario Outline: Simulation table time indices count from the first simulated hour
    # simulation.start = <start>: the first simulated hour is the real hour <hour>.
    # It is block 0 and block time index 0, for GEMS rows (gen1 variable and port)
    # as for legacy rows (raw variables and extra outputs), in every stage.
    Given the solver study path is a copy of "Antares_Simulator_Tests_NR/hybrid/hybrid_week_2"
    And the simulation runs one week from day <start>
    When I run antares simulator with --output=simulation-tables
    Then the simulation succeeds
    And the modeler outputs contain rows at the following time indices
      | component            | output                | absolute_time_index | block | block_time_index |
      | gen1                 | p                     | <hour>              | 0     | 0                |
      | gen1                 | generation.flow_field | <hour>              | 0     | 0                |
      | node                 | unsupplied_energy     | <hour>              | 0     | 0                |
      | node_thermal_default | generation_power      | <hour>              | 0     | 0                |
      | node                 | imbalance_cost        | <hour>              | 0     | 0                |
    And the modeler outputs are read from stage "peak-shaving"
    And the modeler outputs contain rows at the following time indices
      | component | output            | absolute_time_index | block | block_time_index |
      | gen1      | p                 | <hour>              | 0     | 0                |
      | node      | unsupplied_energy | <hour>              | 0     | 0                |
      | node      | imbalance_cost    | <hour>              | 0     | 0                |

    Examples:
      | start | hour |
      | 4     | 72   |
      | 8     | 168  |

  @fast @short
  Scenario: MILP with thermal heuristic - two MILP iterations with heuristic in between
    Given the solver study path is "Antares_Simulator_Tests_NR/thermal_milp_gems_and_thermal_legacy"
    And the linear solver is highs
    When I run antares simulator with --output=all
    Then the simulation succeeds
    And the simulation has two optimization iterations
    And in area "west", during year 1, weekly overall cost for week 1 is 4441208
    And in area "west", during year 1, NODU for all hours matches reference
