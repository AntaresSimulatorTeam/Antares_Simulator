# Heuristics

Choose an integer strategy per component in `input/system.yml`:

- `exact` (default): keep integer and Boolean variables integral.
- `relaxed`: solve these variables as continuous, within their model bounds.
- `heuristic`: relax these variables for the first solve, then tighten selected bounds for the second solve.

In a hybrid study, an `exact` GEMS component can require a MILP solver without changing the
legacy thermal clusters' unit-commitment mode.

For example, add the following to a thermal component:

```yaml
integer-strategy:
  id: heuristic
  heuristic-id: accurate
```

The selected heuristic must be declared for the component's model in `input/optim-config.yml`. For example,
this configuration binds the accurate heuristic to a model whose commitment variable is `num_units_on`:

```yaml
models:
  - id: antares_legacy_models.thermal
    heuristics:
      - id: accurate
        inputs:
          - {heuristic-element: num_units_on_opt, id: num_units_on, type: variable-solution}
          - {heuristic-element: num_units_max, id: num_units_on, type: variable-upper-bound}
          - {heuristic-element: min_up_duration, id: min_up_duration}
          - {heuristic-element: min_down_duration, id: min_down_duration}
        outputs:
          - {heuristic-element: minimum_num_units_on, id: num_units_on, type: variable-lower-bound}
```

Inputs name a model parameter or variable using either `id` or `value`. The default input `type` is
`parameter`; other types are `variable-solution`, `variable-lower-bound`, and `variable-upper-bound`.
Outputs name a time-dependent subproblem variable. The `type` (`variable-lower-bound` or
`variable-upper-bound`) selects which bound the computed value tightens in the second solve.
Durations are in time steps. Durations and per-unit power inputs must be time-independent.

The `fast` heuristic uses full-length cyclic blocks, whereas legacy fast commitment can use a
shorter block. It uses `generation_power`, `cluster_max_generation`, `min_power_per_unit`,
`max_power_per_unit`, `min_up_duration`, and `min_down_duration` to produce `minimum_generation_power`.
Use the effective available generation, for example the first-pass upper bound of `generation_power`, and
the effective per-unit capacity after accounting for spinning reserve. Available generation must be finite
and non-negative when the fast heuristic computes a minimum. `accurate` uses the first-pass
commitment and available units to propose a minimum commitment subject to minimum up and down durations.

The second solve intersects proposed bounds with the original model bounds. A conflicting proposal fails with a
diagnostic; the heuristic does not increase capacity or rewrite coupled constraints. When accurate commitment
tightens a lower bound, the model must allow the proposed whole-unit count and its minimum generation.

Heuristics are supported for weekly hybrid Economy and Adequacy simulations in `sequential-subproblems` mode.
Daily optimization is rejected for components using the heuristic strategy. Standalone
`antares-modeler`, Benders decomposition, and Expansion do not support `heuristic`. Standalone modeler supports
`exact` and `relaxed`.
