# Solver Architecture (what to know before adding state)

Read this before adding a struct, member, flag or cache to the solver. Most "new" state
already exists somewhere; see [State that outlives the solve](#state-that-outlives-the-solve).

## Weekly optimisation flow

```
simulation (economy.cpp / adequacy.cpp)
  -> economy: WeeklyOptimization::solve(); adequacy: direct optimizer call
     -> OPT_OptimisationHebdomadaireLineaire
        -> ... -> OPT_OptimisationLineaire            optimisation/opt_optimisation_lineaire.cpp
           -> runWeeklyOptimization: loop over intervals (1 for weekly, 7 for daily)
              1. bounds / right-hand side / costs     opt_gestion_des_*.cpp (legacy arrays)
              2. OPT_AppelDuSimplexe                  opt_appel_solveur_lineaire.cpp
                 -> SimplexOrchestrator::solve()      optimisation/simplex/
                    create LP -> fill LP -> export MPS -> solve (OR-Tools) -> fill sim. table
  -> post-processing in the simulation caller after a successful solve:
     economy: postProcessesList_[numSpace]->runAll(...)
     adequacy: RemixHydroForAllAreas + DumpSimulationTableStage (inside simplexRunNeeded)
```

- Up to two passes per week (`optimizationNumber` 1 and 2). State left behind is the
  **last** pass'.
- A week whose solve fails throws before the post-processes run.
- Post-processes (`post_process_commands.h`: remix hydro, dispatchable margin, water value,
  CSR, `DumpSimulationTablePostProcessCmd`...) run **after** the week's last pass and read
  results from `PROBLEME_HEBDO`.

## Two problem descriptions, one LP

| Side | Where | Holds |
|---|---|---|
| Legacy | `PROBLEME_HEBDO`, `PROBLEME_ANTARES_A_RESOUDRE` (`ProblemeAResoudre`) | Hand-built arrays: `X`, `CoutsMarginauxDesContraintes`, `ProblemesSpx[interval]` (the `MPSolver`), address tables into the result structures |
| Modeler / GEMS | `Solver::ModelerData` (`problemeHebdo.modelerData`, null for legacy-only studies), `src/solver/optim-model-filler/` | Components, models, expressions; filled into the LP through `ComponentFiller`, `ReadLinear*Visitor`, `EvalVisitor` |

Both fill the same `LinearProblem::Api::ILinearProblem` (`LegacyOrtoolsLinearProblem` wraps
OR-Tools). "Hybrid mode" = legacy + modeler in one LP. `OptimEntityContainer` maps modeler
variables/constraints to LP columns/rows; it keeps a **reference** to the LP.

## State that outlives the solve

Check this table, then grep (`grep -rn "<member>" src/solver`), before adding a new holder.

| Member (on `PROBLEME_HEBDO`) | Set by | Meaning | Read by |
|---|---|---|---|
| `ortoolsProblem_` | `SimplexOrchestrator::solve` | The LP of the last pass; kept alive so `optimEntityContainer`'s reference stays valid. Exposes `objectiveValue()` | CSR post-process (`adequacy_patch_csr/gems-part.cpp`), `DumpSimulationTableAfterPostProcess` |
| `optimEntityContainer` | `SimplexOrchestrator::createAndFillLp` | Modeler entity -> column/row map for the last pass | same as above |
| `modelerData` | study loading | Modeler side of the study (null if none) | LP filling, simulation tables, CSR |
| `ProblemeAResoudre->ProblemesSpx[i]` | `SimplexOrchestrator::solve` | The `MPSolver` of interval `i` (reset on failure) | legacy result extraction, post-processes |
| `ProblemeAResoudre->X`, `CoutsMarginauxDesContraintes` | solver | Primal values / marginal costs; **post-processes mutate legacy result structures, never `X`** | post-process simulation-table dump reads updated result slots through address tables, falling back to these arrays for entries without an address |

Rules that follow:
- One week = one `PROBLEME_HEBDO` per thread (`numSpace`). The LP/container are replaced at
  each pass, so they are never stale at post-process time.
- The objective is on the LP (`lp.objectiveValue()`); do not snapshot it into a new struct.
- If a post-process needs the modeler side, read `ortoolsProblem_` + `optimEntityContainer`.
  Do not add a second holder or a "retain" flag.

## Per-year accumulators

Output variables fill `State::…ForYear` members (`thermalClusterOperatingCostForYear`,
`reserveData`...) with `+=` in `hourForEachArea`. A new accumulator must be zeroed in
`State::yearEndResetThermal()` (`solver/variable/.../state.hxx`). Otherwise each Monte-Carlo
year starts from the previous year's totals: year 1 is right, later years drift (see #3573 for
the `reserveData` reset).

## Simulation tables

`IO::Outputs::SimulationTable` is filled at stages (optimisation passes, post-processes
such as peak shaving). `FillSimulationTable` (modeler rows) and `FillLegacySimulationTable`
(legacy rows) share a `FillContext`. Stage selection is owned by
`OptimisationsSimulationTable`; callers ask it, they do not recompute the selection.
A daily optimisation range is a no-op for the post-process dump (address tables differ).

## Map of `src/solver/`

| Dir | Role |
|---|---|
| `simulation/` | Year/week loop, `PROBLEME_HEBDO` definition (`sim_structure_probleme_economique.h`), economy/adequacy modes |
| `optimisation/` | Legacy LP construction (`opt_*.cpp`), `simplex/` orchestration, post-processes, CSR (`adequacy_patch_csr/`) |
| `optim-model-filler/` | Modeler (GEMS) expression evaluation and LP filling |
| `hydro/`, `variable/`, `ts-generator/` | Hydro, output variables, time-series generation |
| `lps/`, `infeasible-problem-analysis/` | LP export for Benders/analysis, infeasibility diagnosis |
| `application/`, `workflow/` | Entry point and run orchestration |

## Case study: PR #3860 -> #4087

`SolvedModelerProblem {problem, entities, objectiveValue}` plus `retainSolvedModelerProblem`
and a `.reset()` before each pass were added to hand the LP and entities to a post-process
dump. All three already lived on `PROBLEME_HEBDO` (`ortoolsProblem_` since #3853,
`optimEntityContainer` for CSR). #4087 deleted ~85 lines and read the objective from the LP.
Lesson: grep for the data first, and treat a new struct that bundles existing members as a
smell.
