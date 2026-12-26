# Parameters

[//]: # (TODO: complete this page)
_**This section is under construction**_  

An *Antares* study contains a global parameter file named `generaldata.ini`.

---
## General parameters
These parameters are listed under the `[general]` section in the `.ini` file.

---
### Study mode


#### mode
[//]: # (TODO: verify if required, remove default value)
[//]: # (TODO: add details 'expansion' behavior)
- **Expected value:** one of the following (case-insensitive):
    - `economy` or `economic`
    - `adequacy`
    - `expansion`
- **Required:** **yes**
- **Default value:** `economy`
- **Usage:** this parameter sets the study mode for Antares
    - `economy/economic`: Antares simulator will try to ensure balance between load and generation, while minimizing the 
      economical cost of the grid's operation. "Economy" simulations make a full use of 
      *Antares* optimization capabilities. They require economic as well as technical input data and may demand a lot 
      of computer resources.
    - `adequacy`: in this mode, all power plants' operational cost is considered zero. Antares' only objective is to ensure
      balance between load and generation. "Adequacy" simulations are faster and require only 
      technical input data. Their results are limited to adequacy indicators.
    - `expansion`: Antares simulator will optimize the investments on the grid, minimizing both investments and
      operational costs.

---
### Study horizon


#### horizon
- **Expected value:** `YYYY`, or `YYYY-ZZZZ` with `ZZZZ = YYYY + 1` when [first-month-in-year](#first-month-in-year)
  is not `january`
- **Required:** only when simulation tables are written (`--output=simulation-tables` or `--output=all`) with
  [simplex-range](#simplex-range) = `week`
- **Default value:** empty string
- **Usage:** names the year J of the 1st of January inside the simulated period. It has no effect on the
  results: it only dates the time steps of the simulation tables, in the Views calendar.
  `YYYY` gives J = YYYY; `YYYY-ZZZZ` gives J = ZZZZ. The simulated year starts on the 1st of
  [first-month-in-year](#first-month-in-year) of year J (`january`), or of year J - 1 (other months): for
  instance, `july` and `2030` (or `2029-2030`) give a period from 2029-07-01 to 2030-06-30.

> _**Note:**_
> When simulation tables are written, the run stops at load if the calendar parameters contradict each other.
> Every failure is reported, with the values of `horizon` that would fix it:
> - `horizon` gives no year, or is a range while [first-month-in-year](#first-month-in-year) is `january`;
> - the 1st of January of year J is not the day given by [january.1st](#january1st);
> - [leapyear](#leapyear) does not match the year of the February inside the simulated period (J - 1 when
>   [first-month-in-year](#first-month-in-year) is `february`, J otherwise).
>
> [first.weekday](#firstweekday) is not checked.

---

### Calendar parameters


#### nbyears
[//]: # (TODO: verify if required, verify default value)
- **Expected value:** unsigned integer
- **Required:** **yes**
- **Default value:**
- **Usage:** number of Monte-Carlo (MC) years that should be prepared for the simulation (not always the same as the
  MC years actually simulated, which are defined by [user-playlist](#user-playlist) and [playlist parameters](#playlist-parameters)).

---
#### simulation.start
[//]: # (TODO: verify if required, verify default value)
[//]: # (TODO: verify if index 8 should be replaced by 7 in example -starts at 1 or at 0 ?-)
- **Expected value:** unsigned integer
- **Required:** **yes**
- **Default value:** 0
- **Usage:** index of first day to include in study (>= 0) (e.g. 8 for a simulation beginning on the 
  second week of the first month of the year)

---
#### simulation.end
[//]: # (TODO: verify if required, verify default value)
[//]: # (TODO: verify if index starts at 1 or at 0 for example)
- **Expected value:** unsigned integer
- **Required:** **yes**
- **Default value:** 365
- **Usage:** index of last day to include in study (<= 365) (e.g. 28 for a simulation ending on the fourth week 
  of the first month of the year)
  
> _**Note:**_ 
> In Economy an Adequacy [simulation modes](#mode), simulation start & end must be chosen to make the simulation span a 
> round number of weeks. If not, the simulation span will be truncated: for instance, (1, 365) will be interpreted as 
> (1, 364), i.e. 52 weeks (the last day of the last month will not be simulated).

---
#### january.1st
[//]: # (TODO: verify default value)
- **Expected value:** string carrying an integer between 0 and 6, or one of (case-insensitive): `monday`/`lundi`,
  `tuesday`/`mardi`, `wednesday`/`mercredi`, `thursday`/`jeudi`, `friday`/`vendredi`, `saturday`/`samedi`,
  `sunday`/`dimanche`.
- **Required:** no
- **Default value:** `monday`
- **Usage:** this parameter should indicate the day-of-week of january 1st of the given [year](#horizon).

---
#### first-month-in-year
[//]: # (TODO: verify if required, remove default value)
- **Expected value:** one of the following string (case-insensitive): `jan`/`january`, `feb`/`february`, `mar`/`march`,
  `apr`/`april`, `may`, `jun`/`june`, `jul`/`july`, `aug`/`august`, `sep`/`september`, `oct`/`october`,
  `nov`/`november`, `dec`/`december`.
- **Required:** **yes**
- **Default value:**
- **Usage:** this is the first month in the input time-series, of the studied [year](#horizon).

---
#### first.weekday
- **Expected value:** string carrying an integer between 0 and 6, or one of (case-insensitive): `monday`/`lundi`,
  `tuesday`/`mardi`, `wednesday`/`mercredi`, `thursday`/`jeudi`, `friday`/`vendredi`, `saturday`/`samedi`,
  `sunday`/`dimanche`.
- **Required:** no
- **Default value:** `monday`
- **Usage:** in economy or adequacy simulations, indicates the frame (Mon-Sun, Sat-Fri, etc.) to use for the edition 
  of weekly results.

---
#### leapyear
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** indicates if the studied [year](#horizon) is a leap-year.

---
### Additional parameters


#### year-by-year
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:**
  - `false`: no individual results will be printed out
  - `true`: for each simulated year, detailed results will be printed out in an individual directory:
    `Study_name/OUTPUT/simu_tag/Economy/mc-i-number

---
#### derated
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** if set to `true`, all time-series will be replaced by their general average and the number of MC years
  set to 1. If the TS are ready-made or Antares-generated but are not to be stored in the INPUT folder,
  no time-series will be written over the original ones (if any). If the time-series are built by Antares
  and if it is specified that they should be stored in the INPUT, a single average-out time series will be stored
  instead of the whole set.

> _**WARNING:**_ this parameter cannot be used with parameter [custom-scenario](#custom-scenario)

---
#### custom-scenario
[//]: # (TODO: add specific link to "scenario builder")
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** 
  - `false`: for all years to simulate, all time-series will be drawn at random
  - `true`: the simulation will be carried out on a mix of deterministic and probabilistic conditions,
    with some time-series randomly drawn and others set to user-defined values. This option allows setting
    up detailed "what if" simulations that may help to understand the phenomena at work and quantify various kinds
    of risk indicators. To set up the simulation profile, use the [scenario builder](inputs.md).

> _**WARNING:**_ this parameter cannot be used with parameter [derated](#derated)  
> _**WARNING:**_ if set to `true`, parameter [active-rules-scenario](#active-rules-scenario) must be set

---
#### user-playlist
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:**
  - `false`: all prepared Monte-Carlo (MC) years will actually be simulated.
  - `true`: the years to simulate are defined in a list. To set up this list, use the [playlist parameters](#playlist-parameters).  
    This feature allows, for instance, to refine a previous simulation by excluding a small number of "raw" MC years
    whose detailed analysis may have shown that they were not physically realistic. A different typical use case consists
    in replaying only a small number of years of specific interest (for instance, years in the course of which Min or Max
    values of a given variable were encountered in a previous simulation).  
    In addition, each MC year i=1, …, N can be given a relative [weight](#playlist_year_weight)

> _**WARNING:**_ this parameter cannot be used with parameter [derated](#derated)

---
#### thematic-trimming
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** set to `true` in order to select a specific subset of the optimization variables to print in the [output files](outputs.md),
  using a thematic filter. Use the [variables selection parameters](#variables-selection-parameters) to define the filter.  
  Thematic Trimming does not reduce computation time, but can bring some benefits on total runtime (smaller files to 
  write). It can save a lot of disk space in simulations where only a few variables are of interest.

---
#### geographic-trimming
[//]: # (TODO: verify usage)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:**    
  Allows to select the results to store at the end of a simulation: choice of areas, interconnections, temporal 
  aggregations (hourly, daily, etc.).  
  Geographic Trimming does not reduce computation time, but can bring some benefits on total runtime (fewer files to 
  write). It can save a lot of disk space in simulations where only a few Areas and Links are of interest.
  - **None** Storage of results for all areas, geographic districts, interconnections as well as all time spans
    (hourly, daily, etc.)
  - **Custom** Storage of the results selected with the "Geographic Trimming" command of the "Configure"
    option available in the main menu.
    Filters on areas, interconnections and time spans may also be defined as follows:
    - On the map, select area(s) and/or interconnection(s)
    - Open the inspector module (Main menu, Windows)
    - Set adequate parameters in the "output print status" group

---
#### active-rules-scenario
[//]: # (TODO: add usage details)
- **Expected value:** undefined, or `default ruleset` (case-insensitive)
- **Required:** no, unless [custom-scenario](#custom-scenario) is set to `true`
- **Default value:** undefined
- **Usage:** defines how scenarios are built. Only one supported value for now:
    - `default ruleset`

---
### Pre-processor parameters


#### readonly
[//]: # (TODO: add usage details)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** sets the study to read-only mode

---
## Output parameters
This parameter is listed under the `[output]` section in the `.ini` file.


---
#### synthesis
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:**
    - `true`: synthetic results will be stored in a directory: `Study_name/OUTPUT/simu_tag/Economy/mc-all`
    - `false`: no general synthesis will be printed out

---
#### storenewset
[//]: # (TODO: verify usage)
[//]: # (TODO: link to specific output folder when it is documented in Outputs doc)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:**
    - `false`: no storage of the time-series numbers (either randomly drawn or user-defined) used to set up the simulation.
    - `true`: a [specific output folder](outputs.md) will be created to store all the time-series numbers drawn 
      when preparing the Monte-Carlo years.

---
#### hydro-debug
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
    - `true`: Create a debug folder containing hourly and monthly detailed infos about hydro levels, inflows, etc
    - `false`: Doesn't create the folder

---
#### remix-storage-debug
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
    - `true`: Output files in format remix-*year*-*week*.csv containing withdrawal for all storages.  Each line of the file is associated to an hour and is formatted like this : *area*, *storage*, *hour*, *withdrawal*
    - `false`: Doesn't create the files

Format is CSV with spaces as separator.

#### adequacy-patch-debug
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
    - `false`: Doesn't create the files
    - `true`: Output 2 types of debug files, the first one for regular variables and the second one for link variables:
         - adequacy-patch-areas-*before|after*-*year*-*week*.csv 
         - adequacy-patch-links-*before|after*-*year*-*week*.csv 

Each type of file is created before and after adequacy patch process (4 files per week). Files are named accordingly. Format is CSV with spaces as separator.

Regular variables files columns: *Area Hour DENS UnsuppliedEnergy UnsuppliedEnergyCSR MRGPrice MRGPriceCSR DTGmrgCSR SpilledEnergy*

Link variables files columns: *Link Hour Flow*

---
#### simulation-table-stages
- **Expected value:** `all`, or a comma-separated list of 1 to N elements among the following:
  `optim-nb-1`, `optim-nb-2`, `peak-shaving`, `adq-patch`, `last`
- **Required:** no
- **Default value:** `all`
- **Usage:** selects which stages of the weekly resolution get a simulation table. One file is
  written per selected stage under `simulation-tables/`, named `simulation-table-<year>-<stage>`:

    - `optim-nb-1`: after the first optimisation pass
    - `optim-nb-2`: after the second pass
    - `peak-shaving`: after the peak-shaving / remix-hydro post-process
    - `adq-patch`: after the whole adequacy patch CSR treatment (curtailment sharing, DTG
      netting and the marginal price update). Only produced when the adequacy patch is enabled.
    - `last`: shorthand for the last stage the run actually reaches — `adq-patch` when the
      adequacy patch is enabled, `peak-shaving` otherwise. Resolves to a real stage name in the
      output file, never a file literally named `last`.

Restricting the list saves the memory and the writing time of the tables you do not need; it does
not change the values of the ones you keep. This parameter only chooses *which* tables are written
— simulation tables must also be enabled, via the `--output` command-line option; selecting stages
without enabling them warns and has no other effect.

The value must not be empty: leaving `simulation-table-stages =` blank stops the simulation rather
than being taken for `all` (which is what leaving the key out means). Use `all` to be explicit.

The command-line option `--simulation-table-stages` overrides this parameter, including
`--simulation-table-stages=all`, which restores the full set for a single run. An unrecognised
stage name stops the simulation.

---
#### result-format
[//]: # (TODO: document this parameter)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:**

---
#### archives
[//]: # (TODO: fill default value)
- **Expected value:** comma-seperated list of 0 to N elements among the following (case-insensitive):
  `load`, `wind`, `hydro`, `thermal`, `solar`, `renewables`, `ntc`, `max-power`
- **Required:** no
- **Default value:**
- **Usage:** if [storenewset](#storenewset) is set to `true`, this parameter selects those of them that should be
  written in the [output files](outputs.md).

---
## Optimization parameters
[//]: # (TODO: add link to "local parameter values" documentation)
Options related to the optimization core used in the simulations.
This set of parameters is study-specific; it can be changed at any time and saved along with study data.
The values set in this file take precedence over the local parameter values. For instance, if the LOCAL
parameter "set to infinite" is activated for some interconnections, and if the GLOBAL preference regarding transmission
capacities is "set to null", the simulation will be carried out as if there were no longer any grid BUT the local
values will remain untouched. If the preference is afterward set to "local values", the interconnections will be
given back their regular capacities (infinite for those being set on "set to infinite").  
These parameters are listed under the `[optimization]` section in the `.ini` file.

---
#### simplex-range
- **Expected value:** `day` or `week`
- **Required:** no
- **Default value:** `week`
- **Usage:** the simplex optimization range.  
  In the formulation of the optimal hydro-thermal unit-commitment and dispatch problem (see dedicated document),
  the reference hydro energy $HIT$ used to set the right hand sides of hydro- constraints depends on the value
  chosen for this parameter, and is defined as follows:
    - `day`: for each day **d** of week $\omega$ : $HIT = W_d^2$
    - `week`: for week $\omega$: $HIT = \sum_{d\in \omega}{W_d^2}$  
  Weekly optimization performs a more refined unit commitment, especially when [unit-commitment-mode](#unit-commitment-mode) 
  is set to `accurate`.

> More information here: [The heuristic for seasonal hydro pre-allocation](https://antares-doc.readthedocs.io/en/latest/reference/hydro-heuristic/)

---
#### transmission-capacities
- **Expected value:** one of the following (case-insensitive):
    - `local-values`
    - `null-for-all-links`
    - `infinite-for-all-links`
    - `infinite-for-physical-links`
    - `null-for-physical-links`
- **Required:** no
- **Default value:** `local-values`
- **Usage:** allows the user to override the transmission capacities on links.
    - `local-values`: use the local property for all links, including physical links (no override)
    - `null-for-all-links`: override all transmission capacities with 0
    - `infinite-for-all-links`: override all transmission capacities with $\inf$
    - `infinite-for-physical-links`: override transmission capacities with $\inf$ on **physical links only**
    - `null-for-physical-links`: override transmission capacities with 0 on **physical links only**

---
#### link-type
[//]: # (TODO: document this parameter, seems to belong to another category)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:**

> _**WARNING:**_ this parameter is ignored since version 8.5.2

---
#### include-constraints
[//]: # (TODO: add link to binding constraints doc)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:** set this parameter to `true` if you want to activate binding constraints in the study. 

---
#### include-hurdlecosts
[//]: # (TODO: document usage)
_**This section is under construction**_  

- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:**

---
#### include-loopflowfee
[//]: # (TODO: document this parameter, seems to be deprecated)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:**

---
#### include-tc-minstablepower
[//]: # (TODO: add link to contraints doc)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:** set this parameter to `true` if you want to activate, for thermal units, the constraint of minimum stable power

---
#### include-tc-min-ud-time
[//]: # (TODO: add link to contraints doc)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:** set this parameter to `true` if you want to activate, for thermal units, the constraint of minimum start-up time

---
#### include-thermal-cluster-ramping
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** enables thermal-cluster ramp constraints and ramping costs for clusters whose
  `ramping-enabled` property is `true`. The rates and costs are configured in each cluster's
  thermal `list.ini`; see [Thermal cluster ramping](inputs.md#thermal-cluster-ramping) for the
  input format. When disabled, per-cluster ramping properties are ignored and ramping output
  variables are not printed.

---
#### include-dayahead
[//]: # (TODO: add details + link to contraints doc)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:** set this parameter to `true` if you want to activate day-ahead reserve constraints

---
#### include-strategicreserve
[//]: # (TODO: add details + link to contraints doc)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:** set this parameter to `true` if you want to activate strategic reserve constraints

---
#### include-spinningreserve
[//]: # (TODO: add details + link to contraints doc)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:** set this parameter to `true` if you want to activate spinning reserve constraints

---
#### include-primaryreserve
[//]: # (TODO: add details + link to contraints doc)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:** set this parameter to `true` if you want to activate primary reserve constraints

---
#### include-reserves
[//]: # (TODO: add details + link to contraints doc)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** set this parameter to `true` if you want to activate the reserves constraints, this is not related to the basic implementation of primary/spinning/strategic reserves

---
#### include-exportmps
[//]: # (TODO: in usage paragraph, add links to relevant doc of "first step" and "second step" of optimization)
- **Expected value:** one of the following (case-insensitive):
    - `none` or `false`
    - `optim-1`
    - `optim-2`
    - `both-optims` or `true`
- **Required:** no
- **Default value:** `none/false`
- **Usage:** use this parameter if you want to export the optimization problems in [MPS format](https://en.wikipedia.org/wiki/MPS_(format)):  
    - `none` or `false`: do not export any MPS
    - `optim-1`: export MPS for firt step of the optimization
    - `optim-2`: export MPS for second step of the optimization
    - `both-optims` or `true`: export MPS for both steps of the optimization

> _**Note:**_ You can find more information on this parameter [here](appendix.md#details-on-the-include-exportmps-parameter).

---
#### include-export-solutions
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** set to `true` to activate writing the raw optimization results, that is
  - For each variable, optimal values (saved in output/output-name/optimal-values-y-w--optim-nb-z.txt) and reduced costs (saved in output/output-name/reduced-costs-y-w--optim-nb-z.txt) 
  - each constraint, the marginal cost is saved in output/output-name/marginal-costs-y-w--optim-nb-z.txt
where y is the year number (starting from 0), w is the week number (starting from 0) and z is the optimization index (1 or 2).

This is an advanced option intended to help developers and advanced users better understand their simulation results.

---
#### include-split-exported-mps
[//]: # (TODO: document this parameter, seems to belong to another category)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:**

> _**WARNING:**_ this parameter is deprecated but is still needed for testing old studies

---
#### include-exportstructure
[//]: # (TODO: add link to AntaresXpansion)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** set to `true` to activate writing the [MPS](#include-exportmps) using the *AntaresXpansion* specific format

---
#### include-unfeasible-problem-behavior
- **Expected value:** one of the following (case-sensitive):
    - `warning-dry`
    - `warning-verbose`
    - `error-dry`
    - `error-verbose`
- **Required:** no
- **Default value:** `error-verbose`
- **Usage:** defines the behavior of the simulator in case of an unfeasible problem.
    - `warning-dry`: continue simulation
    - `warning-verbose`: continue simulation, but export the MPS of the unfeasible problem
    - `error-dry`: stop simulation
    - `error-verbose`: stop simulation, and export the MPS of the unfeasible problem
  
> _**Note:**_ You can find more information on this parameter [here](appendix.md#details-on-the-include-unfeasible-problem-behavior-parameter).

---
#### linear-solver-param
- **Expected value:** a string
- **Required:** **no**
- **Default value:** empty
- **Usage:** Set solver-specific parameters for linear problems, for instance `--linear-solver-param="THREADS 1 PRESOLVE 1"` 
  for XPRESS or `--linear-solver-param="parallel/maxnthreads 1, lp/presolving TRUE"` for SCIP. Syntax is solver-dependent, and only supported for SCIP & XPRESS.

---
#### quadratic-solver-param
- **Expected value:** a string
- **Required:** **no**
- **Default value:** empty
- **Usage:** Set MathOpt parameters for adequacy-patch quadratic solves as a quoted protobuf
  text-format string, for example
  `--quadratic-solver-param="threads: 2 presolve: EMPHASIS_HIGH relative_gap_tolerance: 1e-4"`.
  This replaces the earlier space-separated name/value syntax. Field and enum names are
  case-sensitive. For emphasis fields, the enum values are `EMPHASIS_OFF`, `EMPHASIS_LOW`,
  `EMPHASIS_MEDIUM`, `EMPHASIS_HIGH`, and `EMPHASIS_VERY_HIGH`.

All MathOpt `SolveParametersProto` fields are accepted, including `time_limit`, `lp_algorithm`,
and solver-specific parameter messages. For example, `time_limit { seconds: 5 }` sets a five-second
limit and `pdlp { verbosity_level: 1 }` sets a PDLP-specific parameter. Omitted parameters retain
MathOpt's defaults. Malformed input and values rejected by MathOpt's parameter validator are reported
during initialization; additional solver-specific validation may occur at solve time.
Solver output is enabled when either `enable_output: true` or `--solver-logs` is specified.

Parameter support depends on the selected MathOpt backend; unsupported combinations are reported
by MathOpt at solve time. Sirius and flow recalculation do not apply these parameters and issue a
warning when the parsed parameters differ from MathOpt defaults. Explicit defaults that MathOpt
does not retain, such as `enable_output: false`, do not trigger a warning; explicitly set optional
fields may still do so. Input is still parsed and validated during initialization.

---
## Adequacy-patch parameters
Defines a set of options related to the [adequacy patch](https://antares-doc.readthedocs.io/en/latest/reference/adequacy-patch/).
The set of preferences is study-specific; it can be changed at any time and saved along with study data.  
These parameters are listed under the `[adequacy patch]` section in the `.ini` file.

> **Warning:** In hybrid mode (when GEMS components are present), GEMS areas and GEMS links are not part of the adequacy patch domain. GEMS areas are implicitly considered as **outside** the adequacy patch domain, and GEMS links are treated as connecting no zone inside the domain (or at least one virtual zone). Only Legacy areas can be declared as "physical inside" the adequacy patch.

---
#### include-adq-patch
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** set this parameter to `true` if you want to enable the [Adequacy Patch](https://antares-doc.readthedocs.io/en/latest/reference/adequacy-patch/) algorithm.

---
#### set-to-null-ntc-from-physical-out-to-physical-in-for-first-step
[//]: # (TODO: usage is not clear)
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `true`
- **Usage:** Transmission capacities from physical areas outside adequacy patch (area type 1) to physical areas
  inside adequacy patch (area type 2). NTC is set to null (if true) only in the first step of adequacy patch local matching rule.  
  NTC from physical areas outside to physical areas inside adequacy patch (set to null / local values)

---
#### price-taking-order

- **Expected value:** `DENS` or `Load`
- **Required:** **yes**
- **Default value:** `DENS`
- **Usage:** Defines the Price Taking Orders (PTO) used in the CSR quadratic objective function.
  - `DENS`: PTOs are the Domestic Energy Not Served of each area.
  - `Load`: PTOs are the load of each area.

> **Note:** In hybrid mode (when GEMS components are present), only `DENS` is supported. Using `Load` in hybrid mode will result in an error at startup.

---
#### include-hurdle-cost-csr
[//]: # (TODO: document this parameter)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:** Include hurdle cost in CSR optimization (false / true)

---
#### check-csr-cost-function
[//]: # (TODO: document this parameter)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:** Check CSR cost function value prior and after CSR (false / true)

---
#### threshold-initiate-curtailment-sharing-rule
- **Expected value:** a number in MWh
- **Required:** no
- **Default value:** `0.0`
- **Usage:** CSR is run for an hour when the sum of ENS across physical areas inside the adequacy patch is greater than this value.

---
#### threshold-ens
- **Expected value:** a number in MWh
- **Required:** no
- **Default value:** `0.0`
- **Usage:** For CSR-triggered hours, ENS in each physical area inside the adequacy patch is set to zero after CSR when it is strictly below this value. This threshold does not affect which hours trigger CSR.

---
#### threshold-display-local-matching-rule-violations
[//]: # (TODO: document this parameter)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:**

---
#### threshold-csr-variable-bounds-relaxation
[//]: # (TODO: document this parameter)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:**

---
## Other parameters
These parameters are listed under the `[other preferences]` section in the `.ini` file.

---
#### initial-reservoir-levels (DEPRECATED since 9.2: cold start is default behavior)
- **Expected value:** one of the following (case-insensitive):
    - `cold start`
    - `hot start`
- **Required:** no
- **Default value:** `cold start`
- **Usage:** initial reservoir levels:
    - `cold start`
    - `hot start`

> _**Note:**_ You can find more information on this parameter [here](appendix.md#details-on-the-initial-reservoir-levels-parameter).

---
#### hydro-heuristic-policy
[//]: # (TODO: complete the usage paragraph)
- **Expected value:** one of the following (case-insensitive):
    - `accommodate rule curves`
    - `maximize generation`
- **Required:** no
- **Default value:** `accommodate rule curves`
- **Usage:** hydraulic heuristic policy:
    - `accommodate rule curves`
    - `maximize generation`

> _**Note:**_ You can find more information on this parameter [here](appendix.md#details-on-the-hydro-heuristic-policy-parameter).

---
#### hydro-pricing-mode
[//]: # (TODO: complete the usage paragraph)
- **Expected value:** one of the following (case-insensitive):
    - `fast`
    - `accurate`
- **Required:** no
- **Default value:** `fast`
- **Usage:**
    - `fast`
    - `accurate`: Note that this mode is significantly slower than the `fast` mode.

> _**Note:**_ You can find more information on this parameter [here](appendix.md#details-on-the-hydro-pricing-mode-parameter).

---
#### power-fluctuations
[//]: # (TODO: complete the usage paragraph)
- **Expected value:** one of the following (case-insensitive):
    - `minimize ramping`
    - `free modulations`
    - `minimize excursions`
- **Required:** no
- **Default value:** `free modulations`
- **Usage:**
    - `minimize ramping`
    - `free modulations`
    - `minimize excursions`

---
#### shedding-policy
[//]: # (TODO: complete the usage paragraph)
- **Expected value:** one of the following (case-insensitive):
    - `shave peaks`
    - `minimize duration`
- **Required:** no
- **Default value:** `shave peaks`
- **Usage:** power shedding policy:
    - `shave peaks`:
    - `minimize duration`:

---
#### accurate-shave-peaks-include-short-term-storage
- **Expected value:** `true` or `false`
- **Required:** no
- **Default value:** `false`
- **Usage:** when the shedding policy is set to `accurate shave peaks`, this parameter controls whether short-term storage (STS) is included in the remix algorithm. If set to `true`, STS is considered alongside conventional hydro storage when solving the power-shaving problem. This can improve the accuracy of the simulation for studies that include short-term storage facilities.

---
#### unit-commitment-mode
[//]: # (TODO: complete the usage paragraph by adding details & links to relevant UC doc)
- **Expected value:** one of the following (case-insensitive):
    - `fast`
    - `accurate`
    - `milp`
- **Required:** no
- **Default value:** `fast`
- **Usage:** choose the mode in which Antares resolves the unit-commitment problem:
    - `fast`: Heuristic in which 2 LP problems are solved. No explicit modelling for the number of ON/OFF units.
    - `accurate`: Heuristic in which 2 LP problems are solved. Explicit modelling for the number of ON/OFF units. Slower than `fast`.
    - `milp`: A single MILP problem is solved, with explicit modelling for the number of ON/OFF units. Slower than `accurate`.

> _**Note:**_ You can find more information on this parameter [here](appendix.md#details-on-the-unit-commitment-mode-parameter).

---
#### number-of-cores-mode
- **Expected value:** one of the following (case-insensitive):
    - `minimum`
    - `low`
    - `medium`
    - `high`
    - `maximum`
- **Required:** no
- **Default value:** `medium`
- **Usage:** use this parameter to configure [multi-threading](https://antares-doc.readthedocs.io/en/latest/reference/config-advanced-parameters/#simulation-cores).

---
#### renewable-generation-modelling
[//]: # (TODO: complete the usage paragraph)
- **Expected value:** one of the following (case-insensitive):
    - `aggregated`
    - `clusters`
- **Required:** no
- **Default value:** `aggregated`
- **Usage:**
    - `aggregated`
    - `clusters`

> _**Note:**_ You can find more information on this parameter [here](appendix.md#details-on-the-renewable-generation-modelling-parameter).

---
#### day-ahead-reserve-management
[//]: # (TODO: document this parameter, doesn't seem to belong to this category)
- **Expected value:** 
- **Required:** **yes** 
- **Default value:** 
- **Usage:** 

> _**WARNING:**_ this parameter is ignored since version 8.4

---
## Advanced parameters
Advanced Parameters allow to adjust the simulation behavior regarding issues
that are more numerical than physical. The set of parameters is study-specific and can be updated at any time.  
These parameters are listed under the `[advanced parameters]` section in the `.ini` file.

---
#### accuracy-on-correlation
[//]: # (TODO: complete the usage paragraph)
- **Expected value:** comma-seperated list of 0 to N elements among the following (case-insensitive):
  `load`, `wind`, `hydro`, `thermal`, `solar`, `renewables`, `ntc`, `max-power`
- **Required:** no
- **Default value:** empty
- **Usage:**

---
#### adequacy-block-size
[//]: # (TODO: document this parameter, seems to belong to another category)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:**

> _**WARNING:**_ this parameter is ignored since version 8.5

---
## Seeds - Mersenne Twister parameters
These parameters are listed under the `[seeds - Mersenne Twister]` section in the `.ini` file.  
They allow the user to set the seeds of random number generators, in order to ensure the results are repeatable.

---
#### seed-tsnumbers
- **Expected value:** unsigned integer
- **Required:** **yes**
- **Usage:** fixes the seed for the random [Monte-Carlo years](#nbyears) selection.

---
#### seed-unsupplied-energy-costs
- **Expected value:** unsigned integer
- **Required:** **yes**
- **Usage:** fixes the seed for the random noise generation on unsupplied energy costs.

---
#### seed-spilled-energy-costs
[//]: # (TODO: verify if required, if not, add default value)
- **Expected value:** unsigned integer
- **Required:** **yes**
- **Usage:** fixes the seed for the random noise generation on spilled energy costs.

---
#### seed-thermal-costs
- **Expected value:** unsigned integer
- **Required:** **yes**
- **Usage:** fixes the seed for the random noise generation on thermal plants' costs.

---
#### seed-hydro-costs
- **Expected value:** unsigned integer
- **Required:** **yes**
- **Usage:** fixes the seed for the random noise generation on hydraulic plants' costs.

---
#### seed-initial-reservoir-levels
[//]: # (TODO: complete the usage paragraph)
- **Expected value:** unsigned integer
- **Required:** **yes**
- **Usage:**

---
## Playlist parameters
These parameters are listed under the `[playlist]` section in the `.ini` file.  
They are **required** if [user-playlist](#user-playlist) is set to `true`.

---
#### playlist_reset
[//]: # (TODO: complete the usage paragraph)
- **Expected value:** `true` or `false`
- **Required:** **yes**, if [user-playlist](#user-playlist) is set to `true`.
- **Usage:**

---
#### playlist_year
- **Expected value:** `+ =` or `- =`, followed by a positive integer (example: `playlist_year + = 5`)
- **Required:** **yes**, if [user-playlist](#user-playlist) is set to `true`, ignored otherwise.
- **Usage:**
    - for every Monte-Carlo year that you want the Antares Simulator to **study**, add the parameter entry
      `playlist_year + = i`, where `i` is the index of the year.
    - for every Monte-Carlo year that you want the Antares Simulator to **skip**, add the parameter entry
      `playlist_year - = i`, where `i` is the index of the year.

_Please note that by convention, the first year has index 0._

---
#### playlist_year_weight
[//]: # (TODO: document this parameter)
_**This section is under construction**_  

- **Expected value:**
- **Required:** **yes**
- **Default value:**
- **Usage:**
Each MC year i=1, …, N can be given a relative “weight” $W_i$  in the simulation (default value: 1). 
The expectation and standard deviation of all random variables will then be computed as if the scenarios simulated were 
sampled from a probability density function in which MC year i is given the probability 
$$\frac{W_{i}}{\sum_{j=1,...,N}{W_{j}}}$$

---
## Variables selection parameters
These parameters are listed under the `[variables selection]` section in the `.ini` file.  
They are **required** if [thematic-trimming](#thematic-trimming) is set to `true`.

---
#### selected_vars_reset
[//]: # (TODO: complete the usage paragraph)
- **Expected value:** `true` or `false`
- **Required:** **yes**, if [thematic-trimming](#thematic-trimming) is set to `true`.
- **Usage:**

---
#### select_var
- **Expected value:** `+ =` or `- =`, followed by a string (example: `select_var + = LOAD`)
- **Required:** **yes**, if [thematic-trimming](#thematic-trimming) is set to `true`.
- **Usage:**
    - for every optimization variable that you want the Antares Simulator to **export** in the outputs, add the
      parameter entry `select_var + = VAR`, where `VAR` is the name of the variable.
    - for every optimization variable that you want the Antares Simulator to **omit** from the outputs, add the
      parameter entry `select_var - = VAR`, where `VAR` is the name of the variable.

> _**WARNING:**_ this parameter is intended for use by expert users that know the name of the optimization variables created
> under-the-hood by Antares Simulator.

---
## Model-wise parameters
[//]: # (TODO: link to model-wise parameters documentation)
_**This section is under construction**_
