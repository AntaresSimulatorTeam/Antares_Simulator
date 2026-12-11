# Output files

_**This feature is under development and may change frequently**_  

Antares modeler automatically creates an **output** directory under the study root directory, to write output files into it.  
Currently, Antares modeler outputs the simulation table and optionally MPS files for debugging.
It also exports the system definition used by views to
`<timestamp output>/views/input/system-for-views.yml`. In a modeler-only run, this file is a copy of
`input/system.yml`.
See [View builder](../viewbuilder.md) for details about the system and view configuration files.

## MPS Files

When the `export-mps` parameter is set to `true` in [parameters.yml](04-parameters.md#outputs), Antares modeler exports
the optimization model in MPS format:
- **output/<scenario-nb>-0.mps**: The subproblem in MPS format
- **output/master.mps**: The master problem in MPS format (if applicable, e.g., in Benders decomposition mode)

The structure file is generated if the optim-config.yml contains **resolution-mode: benders-decomposition**
- **output/structure.txt**: A text file describing the Benders decomposition structure

These files are intended for debugging and analysis purposes.

## Simulation Table

Antares Simulator (hybrid and modeler modes) produces detailed optimization results for the modeler's components, 
in the "simulation table", in CSV format:  
- for each optimization stage for hybrid mode (`simulation-table-<year>-<stage>.csv`)
- one file per scenario for pure modeler (`simulation-table-<scenario>.csv`, or `.parquet` with the --parquet option).
These files provide a comprehensive view of the variables and constraints involved in the optimization, including their
values and basis statuses.

### Location

When simulation tables are enabled, these files are saved in a `simulation-tables`
subdirectory of the run's output directory. Runs that do not export simulation tables do not
create this directory.

    output/<timestamp>/simulation-tables/simulation-table-0-optim-nb-1.csv (hybrid, year 0)
    output/<timestamp>/simulation-tables/simulation-table-0.csv (pure modeler, scenario 0)
    output/<timestamp>/simulation-tables/simulation-table-1.csv (pure modeler, scenario 1)

When solver results are requested as a ZIP archive with `--zip-output`, simulation tables
are written as standalone files beside the archive, in the run's output directory; they are not
included in the ZIP archive.

### Structure

Each line in the simulation table corresponds to a variable, constraint,
port or an extra output for a given block, component, scenario, and
time index.

#### CSV Header

The CSV files have the following header:
Code

    block,component,output,absolute_time_index,block_time_index,scenario_index,value,basis_status

#### Column Details

    block:
        This is an integer representing the time block solved within the year.
        If the resolution is weekly, the value is "1" for all lines of the first week, "2" for all lines of the second week, etc.
        If the resolution is daily, the block is still the week: all lines of the days of the first week have the value "1", etc.
        In pure Modeler mode, the resolution is currently annual, so the value is always "1".

    component:
        The ID of the exported component.
        Currently, all variables and constraints from all components are exported.
    output:
        The identifier (within the component) of the exported output.
        In this first version, you can expect to find the values of optimization variables and the basis status of both variables and constraints.
        The variable ID is as it appears in the model; it does not include the component name, scenario number, or time step (these are found in other columns).
    absolute_time_index:
        The time step, starting from the beginning of the year.
        Starts at 1.
    block_time_index:
        The time step, relative to the solved block (starting from 1).
            - If the resolution is weekly, values range from 1 to 168.
            - If the resolution is daily, the time step is still counted from the start of the week: values range from 1 to 168, each day covering 24 of them.
            - In pure Modeler mode, this value is equal to absolute_time_index.

    scenario_index:
        The scenario index (Monte Carlo year).
        In pure Modeler mode, each file contains a single scenario and this value is equal to the
        scenario number in the file name (e.g., simulation-table-1.csv only contains lines with scenario_index = 1).
    value:
        The value of the output (variable). None for constraints.
    basis_status:
        The status in the solver basis for this variable or constraint. Possible values are:
            Free
            At lower bound
            At upper bound
            Fixed value
            Basic
            None (not available or not applicable)

### Example
~~~csv
    block,component,output,absolute_time_index,block_time_index,scenario_index,value,basis_status
    1,GENERATOR,max_p,1,1,1,5900,Basic
    1,GENERATOR,constraint_1,1,1,1,,At lower bound
~~~

### Legacy variable name mapping

In hybrid studies, the simulation table also contains the variables of the legacy (classic) solver.
Internally these variables use historical, implementation-oriented names. To make the simulation table
easier to read and consistent with the modeler's naming conventions, these legacy names are translated
to standardized output names before being written to the `output` column.

The translation is applied automatically; no configuration is required. Any legacy variable whose name
is not part of the mapping is written to the `output` column unchanged.

Currently mapped names, grouped by domain:

| Domain             | Legacy variable name                  | `output` value        |
|--------------------|---------------------------------------|-----------------------|
| Link               | `DirectFlow`                          | `flow`                |
| Link               | `PositiveDirectFlow`                  | `direct_flow`         |
| Link               | `PositiveIndirectFlow`                | `indirect_flow`       |
| Thermal            | `DispatchableProduction`              | `generation_power`    |
| Thermal            | `NODU`                                | `num_units_on`        |
| Thermal            | `NumberStartingDispatchableUnits`     | `num_units_starting`  |
| Thermal            | `NumberStoppingDispatchableUnits`     | `num_units_stopping`  |
| Thermal            | `NumberBreakingDownDispatchableUnits` | `num_units_failing`   |
| Short term storage | `Injection`                           | `injection_power`     |
| Short term storage | `Withdrawal`                          | `withdrawal_power`    |
| Short term storage | `Level`                               | `level`               |
| Short term storage | `CostVariationInjection`              | `injection_variation` |
| Short term storage | `CostVariationWithdrawal`             | `withdrawal_variation`|
| Area               | `UnsuppliedEnergy`                    | `unsupplied_energy`   |
| Area               | `Spillage`                            | `spilled_energy`      |
| Hydro              | `HydProd`                             | `withdrawal_power`    |
| Hydro              | `Pumping`                             | `injection_power`     |
| Hydro              | `HydroLevel`                          | `level`               |
| Hydro              | `Overflow`                            | `overflow`            |

This mapping only affects how legacy variables are labelled in the simulation table; it does not change
the values nor the structure of the output. The mapping is gradually extended as more legacy variables
are exposed through the simulation table.

### Usage

This output is intended for advanced users who need to analyze all variables and constraints involved in the
optimization process, their time and scenario dependencies, and the solution status from the solver.

### Notes
- The simulation table output is only available in hybrid and pure modeler studies.  
- Two files may be generated if a second optimization step is performed (e.g., for feasibility or integer relaxation).  
- If a field is not applicable for a given entry, it will be filled with None.  
- Some outputs (parameters, ports, ...) that are marked as time/scenario-dependent in the model may be time/scenario-independent 
  given the user's input data. They will be treated as time/scenario-independent during the simulation table generation.
