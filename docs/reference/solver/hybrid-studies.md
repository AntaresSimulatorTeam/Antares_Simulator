# Hybrid studies


Antares-Solver allows conducting "hybrid" (solver x [modeler](../modeler/01-overview-modeler.md)) studies.  
This enables using [antares-solver studies](inputs.md), in which the simulated system is enriched with components 
that are described in the [antares-modeler format](../modeler/05-model.md).

## Input structure
To define a hybrid study, define a [solver study](inputs.md), and simply add the [modeler files and directories](../modeler/02-inputs.md) 
to the input directory.    
The parameter.yml file from modeler studies is not needed (if it exists, it will be ignored). The [solver parameters](parameters.md) 
are used, since hybrid studies are conducted using [antares-solver](https://antares-doc.readthedocs.io/en/latest/programmatic/antares-solver-cli/).  
You can find simple examples by checking out the studies used in our [test base](https://github.com/AntaresSimulatorTeam/Antares_Simulator/blob/develop/src/tests/cucumber/features/solver-features/hybrid_studies.feature).  

## Output files
The hybrid simulation outputs the [same files as a legacy study](outputs.md). But these files only contain the 
optimization results of the system components that were created by the legacy study.  

The results of the modeler's components optimization are exported as simulation tables, described in
the [modeler outputs page](../modeler/03-outputs.md), under `simulation-tables/` in the run's output folder.
One table is written for each selected optimization or post-process stage.
The system definition for views is also exported to `<timestamp output>/views/input/system-for-views.yml`.
When simulation tables are written, the calendar of the run is exported to
`<timestamp output>/views/input/calendar.csv`, one file per run for all MC years. It is a comma-separated file with the
header `absolute_time_index,block,granular_date`. It has one row per hour from hour 0 to the last simulated hour,
with contiguous indices. Each row gives the block of the `absolute_time_index` in the simulation tables, and its date
(`YYYY-MM-DD HH:MM:SS`, no UTC offset), one hour after the previous row. Dates come from the
[horizon](parameters.md#horizon) and calendar parameters, which are checked at load. Hours before the first simulated
week are in block 0, and no table row uses them. The calendar is not written when
[simplex-range](parameters.md#simplex-range) = `day` (a warning is logged instead).

Simulation tables are **not** written by default: run the solver with `--output=simulation-tables` to get them.
The two families of results are independent, so a hybrid study can write the Monte-Carlo results only (default), the
simulation tables only (`--output=simulation-tables`), or both (`--output=all`).

> _**Note:**_ 
> Because every MC year is divided into multiple simplex ranges (blocks), time-independent outputs will appear once for 
> every block in the simulation table.

## Features
Hybrid studies offer the following features.

### Connecting modeler components to legacy areas
One of the most useful use cases is the added ability to define new types of system components with custom behavior, 
using the new [modelling language](../modeler/05-model.md), and inserting these system components into existing studies, 
by connecting them to "areas". 
Such connections allow : 
- adding generation or consumption to an existing area, thus modifying its [balance constraint](https://antares-doc.readthedocs.io/en/latest/reference/optimization-problem/#balance-between-load-and-generation).
- bounding unsupplied energy or spillage with linear expressions coming from modeler components.

This is implemented in Antares thanks to the [ports](../modeler/05-model.md#ports-and-connections) concept.  
In order to connect new components to existing areas, you must follow two steps:

  - In the system definition, connect a component port to an existing area
  - In the port definition, define which field of the port gets to connect to areas

#### Defining the connections
To connect a component to an area, you must define a connection in the **area-connections** section of the 
[system file](../modeler/02-inputs.md#system-file). 
This section has been specifically created for this use case. Every element in this section represents a connection 
between a component (defined in the same system file) and an existing area defined in the antares-solver study.  

Example:
~~~yaml
area-connections:
 - component: generator1
   port: injection-port
   area: area1
 - component: generator2
   port: injection-port
   area: area1
 - component: consumer1
   port: consumption-port
   area: area2
~~~

- **component**: the IDs of the component to connect to the area, as defined in the [components section](../modeler/02-inputs.md#components)
- **port**: the ID of the component's port to connect to the area (as defined by the model of the component). This port 
  must be of a type that defines an area-connection injection field (see [next paragraph](#selecting-the-area-connection-port-fields))
- **area**: the ID of the area to connect the component to, as defined in the [antares-solver input files](inputs.md).


#### Selecting the area-connection port fields
Adding terms to the area's balance constraint only requires one port field definition. Thus, when connecting a port to 
an area, we must specify which field gets to be used for the connection.  
This is done in the [model library](../modeler/02-inputs.md#model-libraries), in the [port type definition](../modeler/02-inputs.md#port-types).  

Example:
~~~yaml
port-types:
   - id: port-to-area
     fields:
        - id: field_to_balance
        - id: angle
	    - id: to-area-bound
        - id: from-area-bound
        - id: marginal_price_field
     area-connection:
        injection-to-balance: field_to_balance
	    spillage-bound: to-area-bound
        unsupplied-energy-bound: from-area-bound
        price: marginal_price_field
~~~

**area-connection** is the name of the optional section to use. It is mandatory if you want to use such a port type to 
connect modeler components to solver areas.
Here we describe the role of each field contained in **area-connection**. The value for each of them
must be an existing port name in the same port type.
All components connected to this port and area (via an **area-connections** system section entry, 
see previous paragraph [Defining the connections](#defining-the-connections)) will have their corresponding linear 
expression contributing to a constraint of the linear problem.
The nature of this contribution depends on the field : 

  - **injection-to-balance**: the linear expression is injected in the balance constraint of the area.
	This is done with respect to a convention.
	
  - **spillage-bound**: the linear expression is added to the sum of all variables or linear expressions already used 
    to bound the spillage in the constraint called "fictitious load".
	
  - **unsupplied-energy-bound** : the linear expression is added to any linear expression already used to bound the unsupplied energy.

  - **price** _(optional)_: unlike the other three fields, this one is not a linear expression contributed by the
    component — it exposes, to the component, the area's marginal (dual) price for use in the component's own
    expressions (e.g. via `sum_connections(<port>.<price-field>)`). This lets a GEMS component compute quantities
    that depend on the legacy area's price, such as a profit output. The area's marginal price is a per-timestep
    value, so any expression referencing it is time-varying, even across scenarios where the price happens to be
    constant.
    The value is the same as the price exported by the legacy [extra-outputs](https://github.com/AntaresSimulatorTeam/Antares_Simulator/blob/develop/docs/architecture/legacy-extra-outputs.md)
    for the area (the opposite of the dual value of the area's balance constraint, so a positive price means
    that one more MW of demand costs money). **Duals are not available when the problem is solved as a MILP**
    (`unit-commitment-mode = milp`): in that case the price is 0, as are the legacy marginal costs.

These first three fields are independent : you don't have to define all of them at the same time, you can define only one (as long as its value is an existing port in the same port type). The same holds for **price**, which can be defined independently of the others. Contrary to the three other
fields, **price** is not read from the component's model: it only has to be one of the fields of the port type.
Connecting an area to a port whose port type declares a **price** that is not among its `fields` is an error.

**injection-to-balance**, **spillage-bound** and **unsupplied-energy-bound** must be present in the **area-connection** section of a port type, even if they are not defined (= corresponding value is empty). **price** is fully optional and may be omitted from the section entirely.

#### Migrating existing YAML files (version 9.3.x -> 10.x)
If you already have hybrid-study model libraries written with the previous syntax, update the `area-connection` and `thermal-capacity-connection` sections as follows. The format was changed in version 10.0.0 of Antares_Simulator.

For `area-connection`:

- `injection-field` has been renamed to `injection-to-balance`
- `area-connection` must now be a YAML mapping, not a YAML list
- the mapping must contain exactly these 3 keys: `injection-to-balance`, `spillage-bound`, `unsupplied-energy-bound`
- unused keys must still be present, with an empty value

Before:
~~~yaml
port-types:
  - id: port-to-area
    fields:
      - id: flow
      - id: to-area-bound
      - id: from-area-bound
    area-connection:
      - injection-field: flow
      - spillage-bound: to-area-bound
      - unsupplied-energy-bound: from-area-bound
~~~

After:
~~~yaml
port-types:
  - id: port-to-area
    fields:
      - id: flow
      - id: to-area-bound
      - id: from-area-bound
    area-connection:
      injection-to-balance: flow
      spillage-bound: to-area-bound
      unsupplied-energy-bound: from-area-bound
~~~

If one of the three fields is unused, keep it with an empty value:

~~~yaml
port-types:
  - id: port-to-area
    fields:
      - id: flow
    area-connection:
      injection-to-balance: flow
      spillage-bound:
      unsupplied-energy-bound:
~~~

For `thermal-capacity-connection`:

- `thermal-capacity-connection` must now be a YAML mapping, not a YAML list
- the mapping must contain the single key `capacity-field`

Before:
~~~yaml
port-types:
  - id: capacity_port
    fields:
      - id: capacity
    thermal-capacity-connection:
      - capacity-field: capacity
~~~

After:
~~~yaml
port-types:
  - id: capacity_port
    fields:
      - id: capacity
    thermal-capacity-connection:
      capacity-field: capacity
~~~

The `area-connections` and `thermal-capacity-connections` sections in the system file do not change in this migration.

#### Connecting modeler components to thermal clusters
Hybrid studies can also connect a modeler component to a legacy thermal cluster. This is used for investment studies, where a new capacity expression from the modeler side limits the thermal cluster production.

The setup is similar to `area-connection`:

- in the model library, the port type may define a `thermal-capacity-connection` field, which names the port field used as the capacity expression
- in the system file, `thermal-capacity-connections` links a component port to a thermal cluster identified by its `area` and `cluster-id`

Model library:
~~~yaml
port-types:
  - id: capacity_port
    fields:
      - id: capacity
    thermal-capacity-connection:
      capacity-field: capacity
~~~

System file:
~~~yaml
thermal-capacity-connections:
  - component: my_thermal_invest
    port: capacity_port
    thermal-component:
      area: fr
      cluster-id: nuclear1
~~~

The linked port field is then used as an upper bound on the thermal cluster dispatchable production, hour by hour. When this connection is present, the legacy thermal capacity time series is ignored for that cluster and replaced by the expression coming from the modeler port.

#### Connecting modeler components to legacy links
Hybrid studies can also connect a modeler component to a legacy interconnection (link), typically for
investment add-ons that modify direct/indirect transfer capacities.

The setup mirrors thermal connections:

- in the model library, the port type may define a `link-capacity-connection` section with two fields:
  - `capacity-direct-field`
  - `capacity-indirect-field`
- in the system file, `link-capacity-connections` links a component port to a legacy link identified by
  `from` and `to` areas (Antares lexicographical direction).

Model library:
~~~yaml
port-types:
  - id: bidirectional_capacity_port
    fields:
      - id: capacity_direct
      - id: capacity_indirect
    link-capacity-connection:
      capacity-direct-field: capacity_direct
      capacity-indirect-field: capacity_indirect
~~~

System file:
~~~yaml
link-capacity-connections:
  - component: my_link_invest
    port: capacity_port
    link-component:
      from: de
      to: fr
~~~

For each connected link and each timestep, the two port-field expressions replace the legacy link
capacity bounds by constraints:

- `capacity_direct >= 0` and `capacity_indirect >= 0`
- `-capacity_indirect <= NTCDirect <= capacity_direct`

When hurdle-cost variables exist, the solver also replaces their bounds:

- `0 <= IntercoDirectCost <= capacity_direct + 0.01 - loop_flow`
- `0 <= IntercoIndirectCost <= capacity_indirect + 0.01 + loop_flow`

Here `loop_flow` is the signed legacy loop flow for that hour (zero if loop flow is disabled).
The offsets account for the fact that the hurdle-cost variables split the flow **net of loop
flow** into its direct and indirect parts. The legacy 0.01 MW margin keeps the capacity shadow
price on the net transmission capacity constraints rather than splitting it with the hurdle-cost
bounds. The margin does not relax the bounds on `NTCDirect`.

Negative capacities that can be evaluated without decision variables are rejected when
building the optimization problem. Variable-dependent capacities are constrained to
be nonnegative; zero capacity is allowed.

The link reference must use the legacy orientation (`from -> to`) as stored by Antares; if only the
reverse orientation exists, the study is rejected at loading time.

Each legacy link can have at most one link-capacity connection. Set transmission capacities to
`enabled` on the link and to `local values` in the global parameters; ignored or infinite
capacities are not supported. A connected link is not treated as inactive just because its
legacy NTC series are all zero: the component supplies its capacity.

Adequacy-patch curtailment sharing uses the solved link capacities, not the replaced legacy NTC
series.

The standard `CONG. PROB +` and `CONG. PROB -` reports also use the solved capacities for
each hour, falling back to the legacy NTC when no effective capacity is available.

In adequacy mode, a study with link-capacity connections is solved every week, even when
legacy demand alone would allow the solver to skip the week. This keeps the effective
capacities current.

!!! warning "`FLOW QUAD.` is not supported with link-capacity connections"
    The quadratic post-processing behind the `FLOW QUAD.` output variable rebuilds link capacities
    from the average of the legacy NTC time series over the Monte Carlo years. It does not see the
    capacity brought by a link-capacity connection: a link with a zero legacy NTC that is given
    capacity by investment would be fixed to zero, and the problem could be infeasible.

    Aggregating the solved capacities across Monte Carlo years is not supported. Instead, the
    study is rejected at loading time when all of the following hold:

    - at least one component has a link-capacity connection,
    - `FLOW QUAD.` is selected in the output variables,
    - at least one link has a non-null impedance (otherwise the quadratic optimisation is not run).

    To run such a study, deselect `FLOW QUAD.` in the output variables selection.
  
#### Adding a linear expression in optimization model
When you connect a component to an area via a port (containing an **area-connection** section), you must respect conventions on the GEMS side.

In examples below, for simplicity, we make productions and loads expressions some paramaters with a constant value.
  
- **Connecting to balance constraint**

If you need to involve a production (defined in a component), make it positive and don't prefix it with a - sign.
Typically, you would defined it like this : 
~~~yaml
  # library.yml
  port-types:
    - id: port-to-area
      fields:
        - id: field_to_balance
      area-connection:
        injection-to-balance: field_to_balance
	    spillage-bound:
        unsupplied-energy-bound:

  models:
    - id: my-production
      parameters:
        - id: flat_production # Here is positive production
      ports:
        - id: balance_port
          type: port-to-area
      port-field-definitions:
        - port: balance_port
          field: field_to_balance
          definition: flat_production
~~~

Reversely, if you need to involve a load in the balance constaint, make it negative :
~~~yaml
  models:
    - id: my-load
      parameters:
        - id: flat_load # Here is positive load
      ports:
        - id: port-to-area
          type: field_to_balance
      port-field-definitions:
        - port: port-to-area
          field: field_to_balance
          definition: -flat_load
~~~

- **Connecting to fictitious load constraint**

This kind of connection is specifically made to connect a production from a GEMS component, because it's about limiting spillage optimization variable.
The convention is the same as the connection to balance constraint : make the production positive and don't prefix it with a - sign.
~~~yaml
  # library.yml
  port-types:
    - id: port-to-area
      fields:
        - id: to-area-bound
      area-connection:
        injection-to-balance:
        spillage-bound: to-area-bound
        unsupplied-energy-bound:

  models:
    - id: my-production
      parameters:
        - id: flat_production # Here is positive production
      ports:
        - id: spillage_port
          type: port-to-area
      port-field-definitions:
        - port: spillage_port
          field: to-area-bound
          definition: flat_production
~~~

- **Connectiong to bounding unsupplied energy constraint**

This kind of connection is specifically made to connect a loads from a GEMS component, because it's about limiting the unsupplied energy optimization variable.
The convention is to make the loads positive and don't prefix it with a - sign.
~~~yaml
  # library.yml
  port-types:
    - id: port-to-area
      fields:
        - id: from-area-bound
      area-connection:
        injection-to-balance:
        spillage-bound:
        unsupplied-energy-bound: from-area-bound

  models:
    - id: my-load
      parameters:
        - id: flat_load # Here is positive load
      ports:
        - id: unsup_energy_port
          type: port-to-area
      port-field-definitions:
        - port: unsup_energy_port
          field: from-area-bound
          definition: flat_production
~~~


For more details why we adpot these conventions, please read [this article](https://github.com/AntaresSimulatorTeam/Antares_Simulator/blob/develop/docs/architecture-decision-record/from-GEMS-to-legacy-linear-problem.md)

## Limitations

- In legacy mode, each MC year is optimized separately. Thus, hybrid studies cannot contain scenario-independent
  variables unless using the Benders decomposition resolution mode. If you try to use such a variable in hybrid mode
  with
  the default sequential-subproblems mode, the solver will fail. Use `resolution-mode: benders-decomposition` in
  the `optim-config.yml` file for investment studies with scenario-independent variables.

## Troubleshooting

### Your model does not behave as expected
Check that your model respects the internal optimization model's injection convention.
