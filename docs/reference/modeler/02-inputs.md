# Input files

## Study structure

Like the Antares solver, the Antares modeler input is a directory, that should be organized by the user as
follows:

- _**root directory with any name**_
    - **input**: a directory that contains all input files
        - **model-libraries**: a directory that contains all [model libraries](#model-libraries) needed by the study
        - **data-series**: a directory that contains all [data series](#data-series) needed by the study
            - Contains **modeler-scenariobuilder.dat** file, which is used to map scenarios to data series
        - **system.yml**: the [system file](#system-file) describing the simulated energy system
    - **parameters.yml**: the [parameters](04-parameters.md) file

Note that Antares will automatically create an **output** directory to write the modeler [outputs](03-outputs.md).

### YAML field validation

Model libraries, `system.yml`, and optimization configuration files are checked for field names
before their values are decoded. All missing required fields, duplicate fields, and unknown fields
are reported with their location in the document and prevent loading. Absent optional fields do not
produce warnings. Value conversion errors are reported after field validation succeeds.

The following lists describe field presence requirements. A field listed as required inside an
optional section or collection entry is required only when that section or entry is present.

**Model library**

- **Required:** `library`; `library.id`; `library.port-types[].id`;
  `library.port-types[].fields[].id`; `library.models[].id`;
  `library.models[].parameters[].id`; `library.models[].variables[].id`;
  `library.models[].ports[].id` and `library.models[].ports[].type`;
  `library.models[].port-field-definitions[].port`,
  `library.models[].port-field-definitions[].field`, and
  `library.models[].port-field-definitions[].definition`; `id` and `expression` in each
  `constraints`, `binding-constraints`, `objective-contributions`, and `extra-outputs` entry;
  `library.port-types[].area-connection.injection-to-balance`,
  `library.port-types[].area-connection.spillage-bound`,
  `library.port-types[].area-connection.unsupplied-energy-bound`, and
  `library.port-types[].thermal-capacity-connection.capacity-field` when those connection
  sections are present.
- **Optional:** `library.description`, `library.port-types`, `library.models`;
  `library.port-types[].description`, `library.port-types[].fields`,
  `library.port-types[].area-connection`, `library.port-types[].thermal-capacity-connection`;
  `library.models[].description`, `library.models[].parameters`, `library.models[].variables`,
  `library.models[].ports`, `library.models[].port-field-definitions`,
  `library.models[].constraints`, `library.models[].binding-constraints`,
  `library.models[].objective-contributions`, `library.models[].extra-outputs`;
  parameter `time-dependent` and `scenario-dependent`; variable `lower-bound`, `upper-bound`,
  `variable-type`, `time-dependent`, `scenario-dependent`, and `location`; expression `location`;
  and `library.port-types[].area-connection.price`.

**System file**

- **Required:** `system`; `components[].id` and `components[].model`;
  `components[].parameters[].id` and `components[].parameters[].value`;
  `components[].properties[].id` and `components[].properties[].value`;
  `connections[].component1`, `connections[].port1`, `connections[].component2`, and
  `connections[].port2`; `area-connections[].component`, `area-connections[].port`, and
  `area-connections[].area`; `thermal-capacity-connections[].component`,
  `thermal-capacity-connections[].port`, `thermal-capacity-connections[].thermal-component.area`,
  and `thermal-capacity-connections[].thermal-component.cluster-id`.
- **Optional:** `system.id`, `system.description`, `system.model-libraries`, `system.components`,
  `system.connections`, `system.area-connections`, `system.thermal-capacity-connections`;
  `components[].scenario-group`, `components[].parameters[].time-dependent`, and
  `components[].parameters[].scenario-dependent`.

**Optimization configuration**

- **Required:** `models[].id` and `models[].model-decomposition`; every entry in
  `models[].model-decomposition.variables`, `models[].model-decomposition.constraints`, and
  `models[].model-decomposition.objective-contributions` requires `id` and `location`;
  `models[].out-of-bounds-processing.constraints[].id`.
- **Optional:** `resolution-mode`, `models`, `models[].model-decomposition.variables`,
  `models[].model-decomposition.constraints`,
  `models[].model-decomposition.objective-contributions`,
  `models[].out-of-bounds-processing`,
  `models[].out-of-bounds-processing.constraints`,
  `models[].out-of-bounds-processing.constraints[].mode`, `scenario-scope`,
  `scenario-scope.include`, and `scenario-scope.exclude`.

## Model libraries

The model libraries directory shall contain all the model library files needed to run the study.  
A model library is a collection of [models](05-model.md#models) that are published together in one source.  
The study can rely on only one library, or can mix models from different libraries.

Currently, Antares modeler supports libraries that are each defined in a single yml file.

The header of the yml file must contain exactly one "library" key at the root level.  
The **library** object contains one **id**, one **description**, one **port-types** collection, and one **models**
collection.  
Unless stated otherwise, all listed fields are mandatory.

### ID & description

Example:

~~~yaml
library:
  id: my_library_id
  description: my library is great!
~~~

- **id**: the unique ID for you library. Beware that if you are using many libraries in your study, every library must
  have a unique ID. This ID will be used inside the [system description file](#system-file) in order to reference the
  library's objects. It must respect [these rules](#rules-for-ids).
- **description** _(optional)_: a free description of your library. Has no effect on the simulation.

### Port types

The **port-types** collection lists the possible types of [ports](05-model.md#ports-and-connections) inside the library,
that can be used by models/components to communicate with each-other.  
This field is optional: you can develop a library with no ports, even though this would have limited interest (the
models would not be able to communicate with each-other).  
Example:

~~~yaml
port-types:
- id: dc_port
  description: A port which transfers power flow value
  fields:
  - id: flow
- id: ac_port
  description: A port which transfers power flow and voltage angle values
  fields:
  - id: flow
  - id: angle
~~~

- **id**: the ID for the port type. Must be unique inside the scope of the library, and
  respect [these rules](#rules-for-ids).
- **description** _(optional)_: a free description of your port type. Has no effect on the simulation.
- **fields**: a collection of coherent fields that transit through this port type. A field holds a single floating
  number.
    - **id**: the ID of the field. Must be unique in the scope of the port type, and
      respect [these rules](#rules-for-ids).
- **area-connection** _(optional)_: used only for hybrid (solver x modeler) studies, ignored
  by [antares-modeler](08-command-line.md).
  For more information on hybrid
  studies, [see the relevant documentation](../solver/hybrid-studies.md#selecting-the-area-connection-port-fields).
- **thermal-capacity-connection** _(optional)_: used only for hybrid studies, ignored by
  [antares-modeler](08-command-line.md).
  It declares that a port field must be interpreted as a legacy thermal cluster capacity expression.
  For more information, see the relevant documentation on
  [hybrid studies](../solver/hybrid-studies.md#connecting-modeler-components-to-thermal-clusters).
- **link-capacity-connection** _(optional)_: used only for hybrid studies, ignored by
  [antares-modeler](08-command-line.md).
  It declares the two port fields used to override the direct and indirect limits of a legacy link.
  For more information, see the relevant documentation on
  [hybrid studies](../solver/hybrid-studies.md#connecting-modeler-components-to-legacy-links).

### Models

The **models** collection lists all the [models](05-model.md#models) that can be instantiated using your library.  
Example:

~~~yaml
models:
- id: generator_dc
  description: A simple DC model of a generator
  parameters:
  - id: min_active_power_setpoint
    time-dependent: false
    scenario-dependent: false
  - id: max_active_power_setpoint
    time-dependent: true
    scenario-dependent: true
  - id: proportional_cost
    time-dependent: false
    scenario-dependent: true

  variables:
  - id: is_on
    variable-type: boolean
    lower-bound: 0
    upper-bound: 1
    time-dependent: true
    scenario-dependent: true
  - id: active_power
    variable-type: continuous
    lower-bound: 0
    upper-bound: max_active_power_setpoint

  constraints:
  - id: respect_min_p
    expression: active_power >= is_on * min_active_power_setpoint

  objective-contributions:
  - id: objective
    expression: active_power * proportional_cost

  ports:
  - id: injection
    type: dc_port

  port-field-definitions:
  - port: injection
    field: flow
    definition: active_power

  extra-outputs:
  - id: total_cost_in_millions
    expression: sum(active_power * proportional_cost) / 1000000

- id: node
  description: A balance node with injections (productions and loads)
  ports:
  - id: injections
    type: dc_port
  binding-constraints:
  - id: balance
    expression: sum_connections(injections.flow) = 0
~~~

- **id**: an ID for the model. Must be unique inside the scope of the library, and
  respect [these rules](#rules-for-ids).
- **description** _(optional)_: a free description of the model. Has no effect on the simulation.
- **parameters** _(optional)_: a collection of parameters for the model. The values for these parameters will be set in
  the [system file](#system-file).
    - **id**: an ID for the parameter. Must be unique inside the scope of the model, and
      respect [these rules](#rules-for-ids).
    - **time-dependent** _(optional)_: `true` or `false`, indicates whether the parameter depends on time or is constant 
      across the whole simulation horizon. Defaults to `true`.
    - **scenario-dependent** _(optional)_: `true` or `false`, indicates whether the parameter changes depending on the 
      simulated scenario, or is the same for all scenarios. Defaults to `true`.
- **variables** _(optional)_: a collection of optimization variables that are defined for this model
    - **id**: an ID for the variable. Must be unique inside the scope of the model, and
      respect [these rules](#rules-for-ids).
    - **variable-type**: `continuous`, `integer`, or `binary`
    - **lower-bound** _(optional)_: an [expression](#expressions) representing the lower bound of the variable. The
      expression inside the parentheses must evaluate to a scalar.
      and/or parameters only. If missing, defaults to -inf for continuous and integer types, or 0 for binary.
    - **upper-bound** _(optional)_: an [expression](#expressions) representing the upper bound of the variable. The
      expression inside the parentheses must evaluate to a scalar.
      and/or parameters only. If missing, defaults to +inf for continuous and integer types, or 1 for binary.
    - **time-dependent** _(optional)_: `true` or `false`, indicates whether the variable depends on time or is constant 
      across the whole simulation horizon. Defaults to `true`.
    - **scenario-dependent** _(optional)_: `true` or `false`, indicates whether the parameter changes depending on the 
      simulated scenario, or is the same for all scenarios. Defaults to `true`.
- **constraints** _(optional)_: a collection of "internal" optimization constraints set by the model
    - **id**: an ID for the constraint. Must be unique inside the scope of the model, and
      respect [these rules](#rules-for-ids).
    - **expression**: an [expression](#expressions) representing the constraint. Can use scalars, parameters, internal
      variables, time and scenario operators.
      Must contain exactly one comparison operator (**=**, **<=**, or **>=**).
- **binding-constraints** _(optional)_: a collection of "external" optimization constraints set by the model, that use
  ports. While these have no
  real difference with "internal constraints", it is best practice to separate internal and external constraints in
  order to make the model more readable.
    - **id**: an ID for the constraint. Must be unique inside the scope of the model, and
      respect [these rules](#rules-for-ids).
    - **expression**: an [expression](#expressions) representing the constraint. Can use scalars, parameters, internal
      variables, ports, and time, scenario, and port operators.
- **objective-contributions** _(optional)_: an collection of contributions to the objective function
    - **id**: an ID for the objective contribution. Must be unique inside the scope of the model, and
      respect [these rules](#rules-for-ids).
    - **expression**: an [expression](#expressions) representing the (additive) participation of the model to
      the optimization objective.
      Note that **minimization** is implied. The expression can use scalars, parameters and variables of the model.
- **ports** _(optional)_: a collection of ports exposed by the model, either as input or output
    - **id**: an ID for the port. Must be unique in the scope of the model, and respect [these rules](#rules-for-ids).
    - **type**: the type of the port. Must refer to the ID of a port type defined in the [port types](#port-types)
      section.
- **port-field-definitions** _(optional)_: a collection of definitions for ports output by this model. Note that if the
  model is to define a port, then it must define all fields of this port.
    - **port**: the ID of a port exposed by the model (defined in the **ports** section above)
    - **field**: the field to define (refers to a field ID defined in the port type)
    - **definition**: an [expression](#expressions) representing the definition of the field. Can use scalars,
      parameters, and variables of the model.
- **extra-outputs** _(optional)_: a collection of outputs relevant to the model, that can be computed after optimization
  (i.e. using the optimal values of the variables). 
  The values of these extra outputs will appear in the [output files](03-outputs.md) along with variable and port values.
    - **id**: an ID for the extra-output. Must be unique inside the scope of the model, and
      respect [these rules](#rules-for-ids).
    - **expression**: the [expression](#expressions) of the output. Can use all operators, as long as the expression can be 
      evaluated after optimization. Note that using an output's id in another output's expression is not allowed. 

### Expressions

[An expression](09-expressions.md) is a human-readable equation that allows a large flexibility in defining objects of optimization.

## System file

The system file describes the energy system that is to be simulated, by listing the [components](05-model.md#components)
and the [port connections](05-model.md#ports-and-connections).  
Currently, Antares modeler supports importing the system from a yaml file.

The header of the yml file must contain exactly one "system" key at the root level.  
The **system** object contains one **id**, one **description**, one **components**
collection.  
Unless stated otherwise, all listed fields are mandatory.

### ID, description, and model libraries

Example:

~~~yaml
system:
  id: my_system
  description: my system is even greater!
~~~

- **id**: an ID for your system. Has no effect on the simulation.
- **description** _(optional)_: a free description of your system. Has no effect on the simulation.

### Components

The **components** section lists all the [components](05-model.md#components) of your simulated system.  
Example:

~~~yaml
components:
- id: generator1
  model: my_lib_id.dc_generator
  scenario-group: thermal_group
  parameters:
  - id: min_active_power_setpoint
    time-dependent: false
    scenario-dependent: false
    value: 100
  - id: max_active_power_setpoint
    time-dependent: true
    scenario-dependent: true
    value: generator1_max_p
  - id: proportional_cost
    time-dependent: false
    scenario-dependent: true
    value: generator1_cost
- id: generator2
  model: my_lib_id.dc_generator
  scenario-group: hydro_group
  parameters:
  - id: min_active_power_setpoint
    time-dependent: false
    scenario-dependent: false
    value: 20
  - id: max_active_power_setpoint
    time-dependent: true
    scenario-dependent: false
    value: generator2_max_p
  - id: proportional_cost
    time-dependent: false
    scenario-dependent: false
    value: 0.5
- id: node1
  model: my_lib_id.node
~~~

- **id**: an ID for the component. Must be unique in the scope of the system, and respect [these rules](#rules-for-ids).
- **model**: the ID of the model to use for the component, composed as "library_id.model_id", where "library_id" is the
  ID of the model library (must be listed in the [required model libraries](#id-description-and-model-libraries)), and
  "model_id" is the ID of the model as it is defined inside the [model library](#models).
- **scenario-group** _(only needed if the model has scenario-dependent parameters)_: the ID of the scenario group this
  component belongs to. Must be correctly configured in the [scenario builder](#scenario-builder), and
  respect [these rules](#rules-for-ids). Default value is "" (empty string).
- **parameters** _(not needed if model has no parameters)_: a collection of values for the model's parameters. Note that
  all the parameters of the model should have their values assigned by the component.
    - **id**: the ID of the parameter, as defined by the [model](#models)
    - **time-dependent**: `true` or `false`, indicates whether the parameter depends on time or is constant across the
      whole simulation horizon. If the model parameter is not time-dependent, this can't be set to true.
    - **scenario-dependent**: `true` or `false`, indicates whether the parameter changes depending on the simulated
      scenario, or is the same for all scenarios. If the model parameter is not scenario-dependent, this can't be set to
      true.
    - **value**: the value of the parameter:
        - If the parameter is constant, then this is a numerical value (using a data-series ID is not allowed in this
          case)
        - If the parameter is time-dependent, then this is the ID of a time-dependent [data serie](#data-series)
        - If the parameter is scenario-dependent, then this is the ID of a scenario-dependent [data serie](#data-series)
        - If the parameter is time and scenario-dependent, then this is the ID of a
          time-and-scenario-dependent [data serie](#data-series)
      
        Note that using an expression is not allowed (e.g. neither `3 * 4`, nor `6 * some_time_series`).

### Port connections

The **connections** section lists the port connections between components.  
Example:

~~~yaml
connections:
- component1: generator1
  port1: injection
  component2: node1
  port2: injections
- component1: generator2
  port1: injection
  component2: node1
  port2: injections
~~~

- **component1**, **component2**: the IDs of the components to connect together
- **port1**, **port2**: the IDs of the respective ports to connect (as defined by the two models). Note that exactly one
  of the two models must define the port (in the "port-field-definition" section).

### Area connections

The **area-connections** section is used only for hybrid (solver x modeler) studies, and is ignored
by [antares-modeler](08-command-line.md).  
For more information on hybrid
studies, [see the relevant documentation](../solver/hybrid-studies.md#connecting-modeler-components-to-legacy-areas).

### Hybrid-only legacy connections

The following sections are used only in hybrid (solver x modeler) studies, and are ignored by
[antares-modeler](08-command-line.md).

#### Area connections

The **area-connections** section allows a modeler port to be connected to an Antares legacy area. This is used to
inject or extract expressions directly into the legacy area balance.

~~~yaml
area-connections:
- component: my_prod
  port: injection
  area: some_area
~~~

- **component**: the ID of the component to which the port belongs
- **port**: the port ID defined by the component model
- **area**: the legacy area ID to which the expression is connected

For the exact port-field conventions and constraints generated, see
[hybrid studies](../solver/hybrid-studies.md#connecting-modeler-components-to-legacy-areas).

#### Thermal capacity connections

The **thermal-capacity-connections** section allows a modeler port to replace the legacy capacity of a thermal cluster.

~~~yaml
thermal-capacity-connections:
- component: my_thermal_invest
  port: capacity_port
  thermal-component:
    area: fr
    cluster-id: nuclear1
~~~

- **component**: the ID of the component to which the port belongs
- **port**: the port ID defined by the component model
- **thermal-component**:
    - **area**: the legacy area ID containing the cluster
    - **cluster-id**: the thermal cluster ID

The connected port field is used as the effective capacity expression for the cluster and replaces the legacy capacity
series for that cluster.

#### Link capacity connections

The **link-capacity-connections** section allows a modeler port to override the direct and indirect bounds of a legacy
interconnection.

~~~yaml
link-capacity-connections:
- component: my_link_invest
  port: capacity_port
  link-component:
    from: de
    to: fr
~~~

- **component**: the ID of the component to which the port belongs
- **port**: the port ID defined by the component model
- **link-component**:
    - **from**: the legacy origin area of the link (Antares orientation)
    - **to**: the legacy destination area of the link (Antares orientation)

The connected port fields must be declared in the port type with `link-capacity-connection` and are used to constrain
`NTCDirect` and indirect transfer limits for that link.

For the exact semantics and formulae, see
[hybrid studies](../solver/hybrid-studies.md#connecting-modeler-components-to-legacy-links).

## Optim-config file

The `optim-config.yml` file is an optional configuration file used in hybrid studies to specify the optimization
resolution mode. When present, it should be placed in the `input/` directory alongside other modeler files.

### Resolution mode

The **resolution-mode** field specifies the optimization resolution mode to use. This field is optional and defaults to
`sequential-subproblems` if not specified.

**Available values:**

- `sequential-subproblems` (default): Each Monte-Carlo year is optimized separately. This mode does not support
  scenario-independent variables.
- `benders-decomposition`: Uses Benders decomposition method to solve the optimization problem. This mode is designed
  for investment studies and allows the use of scenario-independent variables in the master problem.

Example:

~~~yaml
resolution-mode: benders-decomposition
~~~

### Model decomposition configuration

The **models** section allows you to explicitly configure where model elements (variables, constraints, objective
contributions)
appear in the optimization hierarchy (`master`, `subproblems`, or `master-and-subproblems`). This overrides the default
behavior determined by variable and parameter properties (such as `scenario-dependent` flags).

Example:

~~~yaml
models:
  - id: lib_thermal_invest.thermal_candidate
    model-decomposition:
      variables:
        - id: nb_units
          location: master
        - id: pmax_cluster
          location: master-and-subproblems
      constraints:
        - id: constr1
          location: master
      objective-contributions:
        - id: invest_objective
          location: master
        - id: operational_objective
          location: subproblems
~~~

**Configuration keys:**

- **id**: Model identifier in the format `library_id.model_id` (referencing a model from
  your [model libraries](#model-libraries))
- **model-decomposition**:
    - **variables** (optional): Override default variable locations
    - **constraints** (optional): Override default constraint locations
    - **objective-contributions** (optional): Override default objective contribution locations
    - Each entry requires:
        - **id**: Element ID as defined in the [model library](#models)
        - **location**: One of `master`, `subproblems`, or `master-and-subproblems`

**Location semantics:**

- `master`: Element appears only in the master problem (investment decisions)
- `subproblems`: Element appears only in subproblems (operational decisions, per scenario)
- `master-and-subproblems`: Element appears in both master and subproblems

For investment studies with `benders-decomposition`, it's common to place investment decisions in `master` and
operational
decisions in `subproblems`.

### Out-of-bounds processing for shifted constraints

The **out-of-bounds-processing** section lets you control how time-shifted constraints are handled when a shifted term
falls outside the current optimization block, for example `x[t+1]` on the last timestep of a block.

This configuration currently applies to constraints only.

Example:

~~~yaml
models:
  - id: andromede.my_storage
    model-decomposition:
      constraints:
        - id: level_dynamics
          location: subproblems
    out-of-bounds-processing:
      constraints:
        - id: level_dynamics
          mode: drop
~~~

**Configuration keys:**

- **out-of-bounds-processing**:
    - **constraints** (optional): override out-of-bounds handling for specific constraints
    - Each entry requires:
        - **id**: Constraint ID as defined in the [model library](#models)
        - **mode**: One of `cyclic` or `drop`

**Modes:**

- `cyclic` (default): shifted terms wrap around within the local block
- `drop`: the constraint is not instantiated for timesteps where at least one shifted term falls outside the local
  block

In `drop` mode, a time-sum `sum(S .. E, X)` also counts as a term outside the local block when its window
`[S, E]` is not empty and extends outside the block, or when `X` contains a shifted term that falls outside the block
at one of the time steps of the window. An empty window (`S > E`) adds no term and never drops the constraint.

Each configured constraint `id` must reference an existing constraint of the model.

### Scenario scope

The **scenario-scope** field selects which Monte-Carlo scenarios to simulate. Indices are 0-based, consistent with the
[scenario builder](#scenario-builder) file convention. This field is optional.

- **Required:** no
- **Default value:** runs scenario `0` only (if the key is absent or the block is empty)

The base scenario set is given by the inline `include` list. `exclude` is optional and
applies to that set.

| Key | Type | Default | Description |
|-----|------|---------|-------------|
| `include` | list | — | Scenarios to run (required in inline form) |
| `exclude` | list | — | Scenarios to remove from the base set (optional) |

Each entry in `include` or `exclude` may be:

- An integer: `5` → scenario 5
- A string integer: `"5"` → scenario 5 (identical to `5`)
- A range: `"0-9"` → scenarios 0 through 9 inclusive (10 scenarios)

Rules:

- All indices must be ≥ 0.
- Overlapping entries in `include` are deduplicated automatically.
- Excludes that do not appear in the base set produce a warning and have no effect.
- Output is always sorted in ascending order.
- `exclude` cannot be used without `include`.

Examples:

~~~yaml
# Run a single scenario
scenario-scope:
  include:
    - 0
~~~

~~~yaml
# Run scenarios 0 to 99
scenario-scope:
  include:
    - "0-99"
~~~

~~~yaml
# Run scenarios 0–19 and 49–59, but skip 9 and 14
scenario-scope:
  include:
    - "0-19"
    - "49-59"
  exclude:
    - 9
    - 14
~~~

## Data series

The **input/data-series** directory contains all data-series needed by the [system description](#system-file) to define
component parameter values.

Currently, Antares modeler supports defining data-series using `.csv` or `.tsv` files. Values can be separated using
either tabs or spaces, and the character `.` represents the floating point.

### Naming

TSV files inside the directory should respect the "XXX.tsv" or the "XXX.csv" naming template, where "XXX" is the ID of
the data-series. Thus, this ID **must be unique**, and is the one to be used in the [system file](#system-file).

### Time-dependent series

To define a time-dependent series, define a column vector, where every timestamp is represented by a row.  
Example file for a simulation with 6 timestamps:

~~~
10
15
34
56
34
65
~~~

Note that Antares modeler performs basic structural checks on data-series (consistent number of columns per row, valid
numeric values), but does not validate that the data covers the full [time horizon](04-parameters.md#horizon) of the
simulation. It is up to you to ensure the rows cover the required time steps.

### Scenario-dependent series

To define a parameter value that changes depending on the scenario, define a row vector, where every data set is
represented by a column.  
You can use the [scenario builder](#scenario-builder) to map different scenarios to the data sets, in order to avoid
duplicating data.  
Example file for a simulation with 4 scenarios:

~~~
54 67.5 23.652 253
~~~

### Time and scenario-dependent series

Use the two methods described above.  
Example file for a simulation with 2 timestamps and 3 scenarios:

~~~
2345 1243 123
2378 748  0
~~~

## Rules for IDs

All IDs in the model library and system file must respect the following:

- Alphanumeric characters are allowed, as well as the underscore (`_`) character
- All other characters are prohibited
- Only lower-case is allowed

### Scenario builder

The **modeler-scenariobuilder.dat** file, located in the **data-series** directory, is used to map scenarios to data
series. This feature is optional; if the file is not present, scenario groups will not be used.
Each line consists of the association of a groupe name and Monte-carlo year -referred to as _year_- to a data series ID
-referred to as _time serie number_-.

Example:

~~~
thermal_group, 0 = 1
thermal_group, 1 = 5
hydro_group, 2 = 7
~~~

* For thermal_group the year 0 is associated with the time serie number 1 whereas the year 1 is associated with the time
  serie number 5.
* For hydro_group the year 2 is associated with the time serie number 7.


* A _year_ is a integer, starting at 0.
* A _time serie number_ is a integer, starting at 1, and refers to the column number in the corresponding
  data series file.
* Group IDs refer to groups defined in the [components](#components) description.

## Full examples

You can find some simple to more complex studies in
our [test base here](https://github.com/AntaresSimulatorTeam/Antares_Simulator/tree/develop/resources/modeler).
