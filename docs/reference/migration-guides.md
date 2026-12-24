# Migration guides

This is a list of all recent changes that came with new Antares Simulator features. The main goal of this document is to
lower the costs of changing existing interfaces, both GUI and scripts.

## v10.3.0

### Input

#### Adequacy patch

The optional `threshold-ens` property in the `[adequacy patch]` section of
**settings/generaldata.ini** sets the per-area ENS cutoff applied after CSR. It defaults to
`0.0` MWh and is independent of `threshold-initiate-curtailment-sharing-rule`. This property is also available since 10.2.1.

#### Calendar parameters checked when writing simulation tables

When simulation tables are written (`--output=simulation-tables` or `--output=all`) with
`simplex-range = week`, the solver now stops at load if the calendar parameters of
**settings/generaldata.ini** contradict each other. Studies that used to run with an empty, `0` or
inconsistent `horizon` must be fixed:

- `horizon` must give a year: `YYYY`, or `YYYY-(YYYY+1)` when `first-month-in-year` is not `january`.
- The 1st of January of that year must be the day given by `january.1st`.
- The year holding February must match `leapyear`.

Every failure is reported, with the values of `horizon` that fix it. `horizon` has no effect on the
results, so changing it does not alter them. Runs that write no simulation table are not checked. See
[horizon](solver/parameters.md#horizon).

#### Matrix rows must have consistent widths

Input matrices with ragged or incomplete rows, previously tolerated, are no longer accepted. Extra rows beyond the
expected height are still ignored for prefix-based inputs. Decoded matrices are limited to 8 GiB and 50,000 rows or
columns.

#### Quadratic solver parameters use a new syntax

`--quadratic-solver-param` now expects MathOpt parameters in protobuf text format, for example
`"threads: 2 presolve: EMPHASIS_HIGH"`, instead of space-separated name/value pairs. Scripts using the old syntax must
be updated. See [quadratic-solver-param](solver/parameters.md#quadratic-solver-param).

#### Modeler: time indices and sum bounds are validated

In GEMS expressions, sum bounds, time-shift offsets and time indices used to be silently truncated to an integer, and
absolute sum bounds outside the optimization block used to wrap around. They are now checked, and a study that relied
on them fails with an error naming the expression:

- An absolute sum bound outside the block `[0, size-1]` is rejected. For example, `sum(3 .. 6, p)` on a 5-step block
  used to cover the time steps 3, 4, 0 and 1; write the bound you mean, such as `sum(3 .. 4, p)`.
- An absolute index `x[N]` outside the block was already an error when `x` varies in time. It is now also an error when
  `x` is constant in time, where it used to return the constant whatever `N`. In `drop` mode, it no longer drops the
  constraint instance: it is an error too.
- A value that is not an integer is rejected rather than truncated. For example, `x[t - 3/2]` or `x[1.5]`.
- Variables, `dual()` and `reduced_cost()` are rejected in sum bounds, time-shift offsets and time indices.

Relative bounds (`t + N`) still wrap cyclically. See the
[expressions reference](modeler/09-expressions.md#time-operators).

#### Hydro leeway

Hydro leeway has been removed. The `[leeway low]` and `[leeway up]` sections in
`input/hydro/hydro.ini` are no longer read and should be removed from existing studies.

The `[use leeway]` section is also no longer supported. It is accepted for compatibility,
but `use leeway = yes` is ignored with a warning; remove the section from the study.

#### Thermal cluster ramping

New optional feature. In **settings/generaldata.ini**, the new property `include-thermal-cluster-ramping`
(default `false`) enables ramp constraints and ramping costs for the thermal clusters whose
`ramping-enabled` property is `true`. Rates and costs are set per cluster in the thermal `list.ini`. When the
property is `false`, the per-cluster ramping properties are ignored and existing studies are not affected.
See [Thermal cluster ramping](solver/inputs.md#thermal-cluster-ramping) and
[`include-thermal-cluster-ramping`](solver/parameters.md#include-thermal-cluster-ramping).

#### Reserve needs per Monte-Carlo year

The need of each reserve (`input/reserves/<area id>/<reserve id>.txt`) may now have several columns of 8760 values,
one per time series, so that the need can differ between Monte-Carlo years. The time series number is drawn at
the area level, and can be set in the scenario builder with the new `res` rule. See
[inputs](solver/inputs.md).

#### Reserves require study version 10.1 or later

Enabling reserves (`include-reserves`) in a study whose format is older than 10.1 used to log a warning
and continue, which led to a crash later in the run. The solver now stops with an error when the study
is loaded. Upgrade the study to version 10.1 or later to use reserves.

### Behavior

#### Modeler: time sums in `drop` mode

In `drop` mode, a constraint whose time-sum window extends outside the block is now not created at that time step.
Previously the window wrapped around the block and the constraint was kept.

#### Sum over a whole block of a time-constant expression

In the modeler, `sum(c)` over the whole block (all time steps) where `c` is constant in time is now
multiplied by the number of time steps, as `sum` does for any other operand. Previously the constraint
was built with `c` alone, inconsistently with the evaluation of the expression. The objective changes for models using
`sum(x)` with `x` constant in time (for example investment variables) or `sum(constant)`.

### Output

#### Time indices of simulation tables when `simulation.start` is greater than 1

`block` is the week counted from the start of the simulation (0 is the first simulated week), `absolute_time_index` is
the hour in the year, and `block_time_index` is the hour from the start of the week. Previously, legacy rows ignored the
start day and GEMS rows used a different formula.

#### Short-term storage property renamed in `system-for-views.yml`

The `group` property of short-term storage components is now named `technology`, as for the other components.

#### Legacy component names no longer have `_node` / `_link` suffixes

The component IDs generated for legacy objects, in the simulation tables and in `system-for-views.yml`,
no longer carry a suffix:

| Object | Before | Now |
|--------|--------|-----|
| Area | `<area>_node` | `<area>` |
| Link | `<origin>_<destination>_link` | `<origin>_<destination>` |

Scripts that match on these IDs must be updated. The other components (`<area>_thermal_<cluster>`,
`<area>_hydro_storage`, ...) are unchanged.

#### Spaces in legacy component names are replaced by underscores

Legacy object IDs may contain spaces (e.g. `all areas`, `semi base`). In the component IDs written to the
simulation tables and to `system-for-views.yml`, spaces are now replaced by underscores, so that IDs are
consistently underscore-separated. For instance `area_thermal_semi base` becomes `area_thermal_semi_base`
and `district_all areas` becomes `district_all_areas`. Names on disk in the study are not modified.

#### Simulation tables written in a `simulation-tables/` subdirectory

When simulation tables are enabled, they are now written in a `simulation-tables` subdirectory of the run's
output folder instead of its root, for the solver (`simulation-table-<year>-<stage>`) and for the modeler
(`simulation-table-<scenario>`). Runs that do not export simulation tables do not create this directory.
Scripts that read the tables must look in the new location.

#### Year and week numbers in raw optimisation files are 0-based

In the names of the exported MPS, `criterion`, `optimal-values`, `reduced-costs` and `marginal-costs` files, the
year, week and day now start at 0, like the indices used in the simulation tables, instead of 1. For example
`problem-1-1--optim-nb-1.mps` becomes `problem-0-0--optim-nb-1.mps` for the first year and first week.
The stage names `optim-nb-1` and `optim-nb-2` are unchanged, and so are the log messages
(`Year X failed at week Y`), which still count from 1.

#### `system-for-views.yml` moved to `views/input/`

The file is now written to `<timestamp output>/views/input/system-for-views.yml` instead of the root of
the output folder, for both the solver and the modeler. Update any script that reads it from the old location.

## v10.2.0

### Input

#### Reserves files

In file settings/generaldata.ini, in section `optimization`, new property `include-reserves` is added (bool, default value `false`).

If `include-reserves = true`, the new reserve input files in **input/reserves** are read. See [reserve files](solver/optional-features/reserves.md) for more details.

#### Filtering district output granularities

In file **input/areas/sets.ini**, two new optional properties, `filter-synthesis` and
`filter-year-by-year`, restrict the time granularities exported for a district (set of areas),
separately for the synthesis report (`mc-all`) and the year-by-year report (`mc-ind`). Each value
is a list (comma and/or space separated) of `hourly`, `daily`, `weekly`, `monthly`, `annual`.

```ini
[all system]
apply-filter = add-all
output = true
filter-synthesis = annual
filter-year-by-year = hourly, daily
```

If a key is missing, the default behavior is kept: all granularities are exported for that
district. Writing the key with no valid token (e.g. `filter-synthesis = none`) skips the
district's output entirely for that report. These keys use the same syntax and semantics as the
existing `filter-synthesis` / `filter-year-by-year` keys of areas and links. See
[Definition of regional districts](solver/inputs.md#definition-of-regional-districts) for details.

These district filters are only applied when `geographic-trimming = true` in
**settings/generaldata.ini** (section `output`); otherwise all granularities are exported.

#### Deprecated properties

The following properties of the `general` section in file settings/generaldata.ini are now ignored. They are
still accepted for compatibility, but should be removed from the study:

- `intra-modal` and `correlateddraws`: intra-modal correlation no longer exists (load/wind/solar time-series
  generation was removed). If set to a non-empty value, a warning asking to remove the property is logged.
- `horizon`: was never used (metadata only).
- `readonly`: ignored since the desktop GUI was removed.


### Output

#### One simulation table per optimization and post-process

A simulation table is now written after **each** stage (optimization or post-process), one
file per stage, named `simulation-table-<year>-<stage>`:

| Stage | Written after | Produced |
|---|---|---|
| `optim-nb-1` | the first optimisation pass | always |
| `optim-nb-2` | the second pass | when that pass runs (see below) |
| `peak-shaving` | peak-shaving / remix hydro | weekly `simplex-range` only (see below) |
| `adq-patch` | the whole adequacy patch CSR treatment | adequacy patch enabled, weekly `simplex-range` only |

**The two pre-existing files are themselves renamed and re-scoped**, relative to v10.1.0:
`simulation_table--optim-nb-1.csv` / `simulation_table--optim-nb-2.csv` (one file aggregating every
MC year) become `simulation-table-<year>-optim-nb-1` / `simulation-table-<year>-optim-nb-2` (hyphenated,
one file per MC year). Their per-stage content is otherwise the same. `peak-shaving` and
`adq-patch` are new files that did not exist before. A script that globs
`simulation-table-*` will therefore pick up more files than it used to, and should filter on the
stage suffix if it only wants the optimization passes.

#### A simulation table with no rows no longer produces a file

Previously `simulation-table-<year>-optim-nb-2` was always written, even as a header-only file when
the second optimization pass never ran. It is now omitted entirely in that case, which happens when
[`unit-commitment-mode`](solver/parameters.md#unit-commitment-mode) is `milp` — a single MILP
problem is solved instead of two LP problems — or in Expansion mode.

Scripts that open the optim-nb-2 file unconditionally must handle its absence. Note that an absent
file and a header-only file always carried the same information — that the pass did not run.

#### The post-process stages need a weekly optimization range

The two new stages are written once the week has been solved and post-processed. With
[`simplex-range`](solver/parameters.md#simplex-range) set to `day` the week is instead solved as
seven daily problems, and the results the stage would report are only readable for the last of them.
Rather than write a table covering one day out of seven, the solver writes none and logs a warning
once. `optim-nb-1` and `optim-nb-2` are unaffected — they are written per optimization pass either
way.

#### Selecting which stages are written

Each stage costs memory and writing time, so the set can be restricted. In
**settings/generaldata.ini**, section `output`, the new optional property `simulation-table-stages`
takes `all` (the default) or a comma-separated list of stage names:

```ini
[output]
simulation-table-stages = optim-nb-2, adq-patch
```
If no CLI flag is given and no `output/simulation-table-stages` is provided in generaldata.ini, a simulation table gets written to disk for every stage. Remember that simulation tables are not written by default, use `--output all|simulation-tables` to enable them.

`last` is shorthand for the final stage the run actually reaches — `adq-patch` when the
adequacy patch is enabled, `peak-shaving` otherwise — and produces a file named for that stage, not
one named `last`. The value must not be left blank: `simulation-table-stages =` with nothing after
it stops the simulation rather than being read as `all` (which is what omitting the key means).

- Disabled binding constraints no longer load their time-series.
- Disabled short-term storage clusters skip their time-series loading.

#### Parquet simulation tables

The new `--parquet` CLI flag writes simulation tables (`simulation-table-<year>-<stage>`) in
Parquet format instead of CSV. Scripts that parse these files as CSV must check which format was
requested before reading them.

## v10.1.0

### Input

#### New optional feature and compatibility flag for scenarized hydro reservoir levels

In file settings/generaldata.ini, in section `compatibility`, new property `hydro-rule-curves` is added with possible values

- `single` (default)
- `scenarized`.

If flag is set to `scenarized`, user must create for each area in `input/hydro/series/<area id>/` following files:

- `"maxDailyReservoirLevels.txt"`
- `"minDailyReservoirLevels.txt"`
- `"avgDailyReservoirLevels.txt"`

Antares-Simulator will read hydro reservoir levels from mentioned files, data from `input/hydro/common/capacity/reservoir_<area_id>` will be disregarded.

The number of time series for the reservoir levels must match the number of time series used for the other hydro components (run of river, minimum generation etc.), ensuring that scenarized reservoir level data is fully integrated within the same Scenario Builder framework as the rest of the hydro time series. However, number of hydro reservoir levels times series can indeed be 1 for each type, min, avg and max.

## v10.0.0

### Input

#### New output debug flags

In file settings/generaldata.ini, in section `output`, the following properties are added:

- `remix-storage-debug` (bool, default value `false`)
- `adequacy-patch-debug` (bool, default value `false`)

#### Deprecated property

The value `day` of property `optimization/simplex-range` is deprecated. It is still accepted for compatibility,
but an error asking to use another value is logged.

#### Files no longer read

- **input/areas/&lt;area&gt;/ui.ini** (per-area UI configuration) is no longer read.
- **layers/layers.ini** is no longer read.

Existing files can be kept or removed; they are ignored by the simulation.

### Output

#### Named MPS variable renames

When exporting named MPS problems (`--named-mps-problems`), several optimization variable names
changed:

- `NTCDirect` → `DirectFlow`
- `IntercoDirectCost` → `PositiveDirectFlow`
- `IntercoIndirectCost` → `PositiveIndirectFlow`
- `PositiveUnsuppliedEnergy` → `UnsuppliedEnergy`
- `NegativeUnsuppliedEnergy` → `Spillage`

Tooling that parses MPS variable names (notably the Xpansion workflow) must be updated.

### Behavior

The solver is now read-only with respect to the study: it no longer rewrites input files (areas, binding
constraints, hydro, short-term storages, `settings/generaldata.ini`, ...) when a study is loaded or saved.

## v9.3.0

#### Removed properties

The following properties were removed from **settings/generaldata.ini**.

- `refreshtimeseries`
- `refreshintervalload`
- `refreshintervalhydro`
- `refreshintervalwind`
- `refreshintervalthermal`
- `refreshintervalsolar`

If the user provides a value for key refreshtimeseries the simulation will fail with a warning.
Values for the refresh intervals will be ignored.

#### Deprecated solver CLI options

The command-line options `--solver` and `--solver-parameters` are deprecated in favor of
`--linear-solver` and `--linear-solver-param` (plus the new `--linear-solver-param-optim-1` /
`--linear-solver-param-optim-2`, to set parameters separately for each optimization pass). The old
flags are still accepted for compatibility.

#### Thermal and renewable clusters groups

Thermal and renewable groups in input are now "dynamic": group names are no longer fixed by code, user is free to define
these groups.
The default group name is "OTHER" for both types of clusters.
Adding `DISPATCH. GEN.` and `RENEWABLE GEN.` in the thematic trimming section allows to enable/disable variables for all
groups.

In **settings/generaldata.ini**, in section `variables selection`, the following variables were removed:

- NUCLEAR
- LIGNITE
- COAL
- BATTERY
- GAS
- OIL
- MIX. FUEL
- MISC. DTG
- MISC. DTG 2
- MISC. DTG 3
- MISC. DTG 4

They're replaced by the dynamic variable `DISPATCH. GEN.`

The following variables were removed:

- WIND OFFSHORE
- WIND ONSHORE
- SOLAR CONCRT.
- SOLAR PV
- SOLAR ROOFT
- RENW. 1
- RENW. 2
- RENW. 3
- RENW. 4

They're replaced by the dynamic variable `RENEWABLE GEN.`

#### Short term storage / overflows
In files `input/st-storage/clusters/<area id>/list.ini`, add property `allow-overflow` (`bool, default = false`) for each short-term storage.

#### Short term storage / scenario-builder

For short-term storage inflows, the format is as follows

```
sts,area,year,storage = TS number
```

For short-term storage additional constraints, the format is

```
sta,area,year,storage,constraint = TS number
```


## v9.2.0

### Input

#### Removed properties

The following properties were removed from **settings/generaldata.ini**.

- `adequacy patch/enable-first-step`
- `adequacy patch/set-to-null-ntc-between-physical-out-for-first-step`
- `other preferences/initial-reservoir-levels`

If the user provides any of the key/values below:

- `adequacy patch/enable-first-step = true`
- `adequacy patch/set-to-null-ntc-between-physical-out-for-first-step = false`
- `other preferences/initial-reservoir-levels = hot start`
-

the simulation will fail with a warning. We recommend removing these properties from `settings/generaldata.ini`. Other
values (e.g `adequacy patch/enable-first-step = false`) will be ignored.

#### Export raw solutions
In existing file `settings/generaldata.ini`, in section `optimization`, add property `include-export-solutions` (bool, default value `false`). If set to true, export files containing raw solutions from the optimization problems, which can be useful for analysis & debugging.

#### Hydraulic reservoirs / long-term storage

- In existing file `input/hydro/hydro.ini`, add property `overflow spilled cost difference` for each area (double,
  default value = 1.). This value describes the additionnal cost of overflow relative to the cost of spillage for the
  area.
- In file `settings/generaldata.ini`, for property `other-preferences/shedding-policy`, add value
  `accurate shave peaks`. This new value becomes the default value (previously `shave peaks`).

#### Short-term storages

- Added properties:
    - `efficiencywithdrawal` (double in [0, 1], default 1) short-term storages (file
      input/st-storage/clusters/<area id>/list.ini)
    - `penalize-variation-injection` boolean, default false (file
      input/st-storage/clusters/<area id>/list.ini)
    - `penalize-variation-withdrawal` boolean, default false (file
      input/st-storage/clusters/<area id>/list.ini)

- Added 5 optional timeseries for each STS in existing directory `input/st-storage/series/<area id>/<ST id>/`
    - `cost-injection.txt`
    - `cost-withdrawal.txt`
    - `cost-level.txt`
    - `cost-variation-injection.txt`
    - `cost-variation-withdrawal.txt`

It is possible to provide only k of these time-series, for k=0..5. However, if present each file must contain either no
value (same behavior as no file), or HOURS_PER_YEAR = 8760 coefficients in one column. These timeseries are located
along existing series (rule-curves.txt, etc.).

Note that in order for time-series `cost-variation-injection.txt` and `cost-variation-withdrawal.txt` to be taken into
account, the user needs to set `penalize-variation-injection = true` (resp. `penalize-variation-withdrawal = true`). If
not, these files will be ignored.

#### Short-term storages / additional constraints

For each area, add optional file `input/st-storage/constraints/<area id>/<storage_id>/additional-constraints.ini`

For example

```ini
[withdrawal-1]
cluster = cluster-11
variable = withdrawal
operator = equal
hours = [1,3,5], [120,121,122,123,124,125,126,127,128]
enabled = true

[netting-1]
cluster = cluster-11
variable = netting
operator = less
hours = [1, 168]
enabled = false
```

Possible values:

- `cluster`: ID of the short-term storage in the same area
- `variable`: `withdrawal`, `injection`, `netting`
- `operator`: `less`, `equal`, `greater`
- `hours`: not empty, any number of lists `[h_1, ..., h_n]` with n>=1, and coefficients from 1 to 168 included.
- `enabled`: Boolean, default=`true`. Ignore the additional constraint if `enabled=false`.

Note that all fields are mandatory.

For each constraint, the corresponding RHS time-series must be located at
`input/st-storage/constraints/<area id>/<cluster_id>/rhs_<constraint id>.txt`. The time-series must contain a single
column and 8760
rows, empty files are also accepted.

To avoid filename conflicts, each constraint name must be unique within a given area.

####  Hydro final levels / scenario-builder

- Added optional key type "hfl" (hydro final level) in the scenario builder. The syntax is equivalent to existing
  prefix "hl" (hydro initial level), that is

```
hl,area,<year> = <value>
```

By convention, `year` start at 0 and `value` must be in interval [0, 1].

#### Compatibility flag for hydro maximal power

In file settings/generaldata.ini, in new section `compatibility`, add new property `hydro-pmax` with possible values

- `daily` (default, legacy)
- `hourly` (new).

Note: This flag allows to bypass the breaking change that was introduced in version 9.1 the representation of max hydro
power (daily -> hourly, see below). If flag is not specified or given value `daily`, the 8.8 format will be used for
hydro pmax time-series. For reference, this format consists of a single file with 4 columns and 365 rows located in
`input/hydro/common/capacity/maxpower_<area id>.txt`.

### Output

- Remove column SPIL ENRG CSR (adequacy patch)
- Add DTG MRG CSR and UNSP ENRG CSR variables
- Add NPCAP HOURS variable (near price-cap hours)

## v9.1.0

### Input

#### Hydro Maximum Generation/Pumping Power

* For time series ![Migration diagram](img/migration.png "Migration diagram"), for more details,
  see [this Python script](img/migration.py)

Regarding Hydro time-series, the scenario builder allows the user to choose, for a given year and area, a different time
series whether we consider :

- inflows, ROR and minimum generation, max pumping & generation (prefix "h")
- initial level (prefix "hl")
  This implies that, inside one of the previous categories, the number of available time series is the same

![Logic changes](img/logic-hydro-maxP.png "Logic changes")

#### Short term storage groups

STS groups in input are now "dynamic" : group names are no longer fixed by code, user is free to define these groups.

In the "thematic trimming" section, the new dynamic variable `STS by group` is now used to enable/disable all
variables (level/injection/withdrawal) for all groups. The following variables are obsolete and must not be provided

```
PSP_open_injection
PSP_open_withdrawal
PSP_open_level
...

Other1_injection
Other1_withdral
Other1_level
...
Other5_injection
Other5_withdral
Other5_level
```

(3*9=27 variables in total)

The default value for group is "OTHER1".

### Output

#### ST Storage

- Output columns for ST storage are capitalized. For any STS group name my_group, 3 output columns are created :
  `MY_GROUP_INJECTION`, `MY_GROUP_WITHDRAWAL`, `MY_GROUP_LEVEL`.
- If a group is empty, no column is produced.
- There is now a variable number of columns in files values-XXX.txt, depending on the groups of ST storages provided by
  the user. Note that groups are case-insensitive, for example `battery`, `Battery` and `BATTERY` all represent the same
  group. If no ST storage exist for a given area, no variables associated to ST storages will be produced.

## v9.0.0

### Input

#### Study version

Breaking change in the study format, file **study.antares**

```
version = 900
```

becomes

```
version = 9.0
```

Compatibility is kept with versions up to 8.8.0. Starting from version 9.0.0, the new format must be used.

## v8.8.0

### Input

#### Short-term storage

If no value is specified for `initiallevel`, then a default value of 50% is used. Note that this value is used only if
`initialleveloptim=false`, and that `false` is the default value for `initialleveloptim`.

Add property `enabled` (bool, default=`true`). If a ST storage object is not enabled, it is ignored by Antares
Simulator.

#### Solver logs (expert option)

Save solver logs by setting `solver-logs = true` (default : `false`) under the `optimization` section.

#### Experimental "MILP" mode

New value `milp` for existing property `other preferences/unit-commitment-mode` in file **settings/generaldata.ini**.

Using this property requires OR-Tools and a MILP solver (XPRESS, COIN)

```
antares-8.8-solver --use-ortools --ortools-solver coin|xpress ...
```

Starting from version 9.2, the syntax is as following

```
antares-solver --solver coin|xpress ...
```

### Output

### Cashflow by short-term storage

In existing file **details-STstorage-&lt;period&gt;.txt** (mc-all & mc-ind), add a new column for each ST storage
object, named "STS Cashflow By Cluster", in EURO.

## v8.7.0

### Input

#### Scenarized RHS for binding constraints

- For each binding constraint, file **input/bindingconstraints/&lt;id&gt;.txt** is split into 3 files:
    - **input/bindingconstraints/&lt;id&gt;_lt.txt**
    - **input/bindingconstraints/&lt;id&gt;_gt.txt**
    - **input/bindingconstraints/&lt;id&gt;_eq.txt**

  Each of these files can be either empty or have N column of 8674 rows

- In file **input/bindingconstraints/bindingconstraints.ini**, add property `group` to every section
- Binding constraints in the same group must have the same number of RHS columns (3 files described above for their
  respective types). Exception: a constraint in a group can have empty RHS or only one RHS column
- In file **settings/scenariobuilder.dat**, add prefix `bc` for every group of binding constraints. The syntax is the
  following

```
bc,<group>,<MC Year> = <TS number>
```

This line is not mandatory for every group & MC year. If absent, the TS number will be drawn randomly (usual behavior).

- 0 &lt;= MC Year &lt; generaldata.ini/general.nbyears
- 1 &lt;=TS number &lt;= index of the column for the group

#### Thermal cluster new properties

For each thermal cluster, in existing file **input/thermal/clusters/&lt;area&gt;/list.ini**, under existing sections *
*&lt;cluster&gt;**, following properties added:

* `costgeneration` [string] can take values `useCostTimeseries` or be excluded from the section if `SetManually` is
  selected (default behavior).
* `efficiency` [float] between 0-100 (default = 100). Unit is "percentage".
* `variableomcost` [float] excluded from the section if default value 0 is selected (default behavior). Unit is Euro /
  MWh

For each thermal cluster, new files added **input/thermal/series/&lt;area&gt;/&lt;cluster&gt;/CO2Cost.txt** and *
*input/thermal/series/&lt;area&gt;/&lt;cluster&gt;/fuelCost.txt**. **fuelCost.txt** and **CO2Cost.txt** must either have
one column, or the same number of columns as existing file **series.txt** (availability). The number of rows for these
new matrices is 8760.

### Output

#### Scenarized RHS for binding constraints

Add directory **bindingconstraints** to output directory **ts-numbers**. For every binding constraint group, add a file
**ts-numbers/bindingconstraints/&lt;group&gt;.txt** containing the TS numbers used for that group.

## v8.6.0

### Input

#### Short-term storage

* Add directories **input/st-storage/clusters** and **input/st-storage/series**
* For each area, add directory **input/st-storage/clusters/&lt;area id&gt;/list.ini**
* This file contains the multiple sections whose name is ignored. Each section contains these properties:
    * `name` [str]
    * `group` [str]. Possible values: "PSP_open", "PSP_closed", "Pondage", "Battery", "Other1", ... , "Other5". Default
      Other1
    * `efficiency` [double] in range 0-1
    * `reservoircapacity` [double] &gt; 0
    * `initiallevel` [double] in range 0-1
    * `withdrawalnominalcapacity` [double] &gt; 0
    * `injectionnominalcapacity` [double] &gt; 0
    * `initialleveloptim` [bool]

* For each short-term-storage object, add the corresponding time-series in directory **input/st-storage/series/&lt;area
  id&gt;/&lt;STS id&gt;**. All of these files contain 8760 rows and 1 column.
    * **PMAX-injection.txt** All entries must be in range 0-1
    * **PMAX-withdrawal.txt** All entries must be in range 0-1
    * **inflows.txt** All entries must be &gt; 0
    * **lower-rule-curve.txt** All entries must be in range 0-1
    * **upper-rule-curve.txt** All entries must be in range 0-1

#### Pollutant emission factors

In files **input/thermal/cluster/area/list.ini** add properties `nh3`, `nox`, `pm2_5`, `pm5`, `pm10`, `nmvoc`, `so2`,
`op1`, `op2`, `op3`, `op4`, `op5` [double]. These properties are emission factors similar to the existing one for CO2.

#### Adequacy patch

In file **settings/generaldata.ini**, in section `adequacy patch` add property `enable-first-step` [bool]. Default
value = `true` Enable or disable DENS column

#### Hydro Pmin

For each area, new file added **input/hydro/series/&lt;area&gt;/mingen.txt**. This file has one or more columns, and
8760 rows. The number of columns may be 1, or identical to the number of columns in existing file **mod.txt**.

### Output

#### Short-term storage

* For every short-term storage group, add 3 columns in files **values-&lt;period&gt;.txt** (mc-all & mc-ind)
    * `ST-<group id>-withdrawal`
    * `ST-<group id>-injection`
    * `ST-<group id>-level`
* For every area, add file **details-STstorage-&lt;period&gt;.txt** (mc-all & mc-ind) containing the same columns, but
  this time for every short-term storage object.

#### Pollutant emission factors

In files **economy/mc-all/areas/** add column: CO2 EMIS. One colum for every pollutant: CO2, NH3, NOX, PM2\_5, PM5,
PM10, NMVOC, OP1, OP2, OP3, OP4, OP5

## v8.5.2

### Input

In file **settings/generaldata.ini**, in section `optimization`, link-type is now deprecated

## v8.5.0

### Input

In file **settings/generaldata.ini**, in section `adequacy patch`, add properties

* `price-taking-order` [string] can take values `DENS` (default value) and `Load`.
* `include-hurdle-cost-csr` [bool]. Default value = `false`
* `check-csr-cost-function` [bool]. Default value = `false`
* `threshold-initiate-curtailment-sharing-rule` [double]. Default value = `0.0`
* `threshold-display-local-matching-rule-violations` [double]. Default value = `0.0`
* `threshold-csr-variable-bounds-relaxation` [int]. Default value = `3`

### Output

* If `include-adq-patch` is set to `true`, add column `LMR VIOL.` in files **values-&lt;period&gt;.txt** (mc-all &
  mc-ind)
* If `include-adq-patch` is set to `true`, add column `SPIL. ENRG. CSR` in files **values-&lt;period&gt;.txt** (mc-all &
  mc-ind)
* If `include-adq-patch` is set to `true`, add column `DTG MRG CSR` in files **values-&lt;period&gt;.txt** (mc-all &
  mc-ind)

## v8.4.0

### Input

#### Zero/infinite capacity for physical links only

In file **settings/generaldata.ini**, in section `optimization`, change admissible values for key
`transmission-capacities` [str]:

* `local-values` (formerly `true`, default) uses the local capacity of all links
* `null-for-all-links` (formerly `false`) sets the capacity of all links to 0
* `infinite-for-all-links` (formerly `infinite`) sets the capacity of all links to +infinity
* `null-for-physical-links` sets the capacity of physical links to 0, uses the local capacity for virtual links
* `infinite-for-physical-links` sets the capacity of physical links to +infinity, uses the local capacity for virtual
  links

Previous values (`true`, `false` and `infinite`) are still admissible for compatibility.

### Remove "Split MPS"

In existing section `optimization`, remove property `include-split-exported-mps` [bool]. This property will be ignored (
no error) for compatibility.

#### Result format

In file **settings/generaldata.ini**, in existing section `output`, add property `result-format` [str]. Default value =
`txt-files`. If this property is set to `zip`, all results are written into a single zip archive, instead of multiple
files.

### Output

#### Result format

If property `output/result-format` is set to `zip`, all results are stored in a single archive. The hierarchy within
this archive remains identical, for example **economy/mc-all/areas/**. Otherwise, txt files are created like in previous
versions.

## v8.3.2

### Writing MPS files

MPS files of first optimization used to be overwritten by MPS files of second optimization. Not anymore.
Now user can choose to print :

* no MPS file,
* MPS files related to the first optimization (named **problem-&lt;week&gt;-&lt;year&gt;--optim-nb-1.txt**),
* MPS files related to the second optimization (named **problem-&lt;week&gt;-&lt;year&gt;--optim-nb-2.txt**),
* MPS files related to the both optimizations.

In the **generaldata.ini** input file, corresponding values for **include-exportmps** are : **none**, **optim-1**, *
*optim-2**, **both-optims**.

Compatibility with existing values is maintained (**true** = **both-optims**, **false**=**none**).

### Marginal price of a binding constraint

#### Input

In the context of the addition of a new output variable (marginal price associated to a binding constraint), file *
*input/bindingconstraints/bindingconstraints.ini** get 2 new parameters for each binding constraint.
They control which marginal price time granularity is printed, either regarding year by year or synthesis results.

* `filter-year-by-year`. Default value = hourly, daily, weekly, monthly, annual
* `filter-synthesis`. Default value = hourly, daily, weekly, monthly, annual

#### Marginal cost for binding constraints

Still on the binding constraints marginal price results, 2 new folders **binding_constraints** are created inside any
simulation output folder, more precisely under **mc-ind** and **mc-all**.

Examples :

* **output/yyyymmdd-hhmmeco/economy/mc-ind/00001/binding_constraints**
* **output/yyyymmdd-hhmmeco/economy/mc-all/binding_constraints**

These folders are meant to contain results of any kind regarding binding constraints marginal price (year by year or
synthesis).

Examples of output files inside these folders :

* **binding-constraints-hourly.txt**
* **binding-constraints-weekly.txt**

## v8.3.1

### Output

Add file **execution_info.ini**, containing information about the execution time for the various steps of a study, as
well as study related information that affects performance.

```ini
[durations_ms]
hydro_ventilation = 7
mc_years = 693
post_processing = 0
study_loading = 51
synthesis_export = 731
total = 1526
yby_export = 114

[number_of_calls]
hydro_ventilation = 1
mc_years = 1
post_processing = 1
study_loading = 1
synthesis_export = 1
total = 1
yby_export = 1

[optimization problem]
constraints = 1008
non-zero coefficients = 15894
variables = 1512

[study]
antares version = 831
areas = 3
enabled bc = 0
enabled daily bc = 0
enabled hourly bc = 0
enabled thermal clusters = 1
enabled weekly bc = 0
links = 2
max parallel years = 1
ortools solver = xpress
ortools used = true
performed years = 1
unit commitment = fast
```

## v8.3.0

### Input

In file **settings/generaldata.ini**, add section `adequacy patch`, with properties

* `include-adq-patch` [bool]. Default value = `false`
* `set-to-null-ntc-from-physical-out-to-physical-in-for-first-step` [bool]. Default value = `true`
* `set-to-null-ntc-between-physical-out-for-first-step` [bool]. Default value = `true`

In existing section `optimization`, add property `include-split-exported-mps` [bool]. Default value = `false`

Add variables `DENS` and `Profit by plant`, which may be used for thematic trimming, see file **settings/generaldata.ini
**, section `variables selection`.

For each area, add a new file **input/areas/&lt;area&gt;/adequacy_patch.ini** containing a single section
`adequacy-patch`. This section contains a single property `adequacy-patch-mode`, that can take values

* `outside`
* `inside`
* `virtual`

Example

```
[adequacy-patch]
adequacy-patch-mode = outside
```

### Output

* If `include-adq-patch` is set to `true`, add column `DENS` in files **values-&lt;period&gt;.txt** (mc-all & mc-ind)
* Add `Profit by plant` column in files **details-&lt;period&gt;.txt** (mc-all & mc-ind)
* If `include-split-exported-mps` is set to `true`, create split MPS files in the output folder
* Add file **time_measurement.txt**, containing performance data

NOTE: **period** can be any of the following

* `hourly`
* `daily`
* `weekly`
* `monthly`
* `annual`

## v8.2.0

### Input

* For each link, the first two columns of file **input/links/&lt;area 1&gt;/&lt;area 2&gt;.txt** have been moved to *
  *input/links/&lt;area 1&gt;/capacities/&lt;area 2&gt;_direct.txt** and **input/links/&lt;area
  1&gt;/capacities/&lt;area 2&gt;_indirect.txt** respectively. Note that these two files may contain more than one
  column, but must contain the same number of columns. The 6 remaining columns have been moved to area *
  *input/links/&lt;area 1&gt;/&lt;area 2&gt;_parameters.txt**.

* In file **settings/generaldata.ini**, add `hydro-debug` [bool] key to existing section `output`. Default value is
  `false`.

### Output

If parameter `hydro-debug` is enabled, a **debug** directory is created in the output folder.
