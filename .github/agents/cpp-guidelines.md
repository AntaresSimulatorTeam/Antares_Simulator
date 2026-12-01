# C++ Language Guidelines

## Language Standard

- **C++20** strictly required
- All C++17 and C++20 features are available
- Use boost libraries if needed, it's included in the project

## Type Preferences

- **Smart pointers:** Prefer `std::unique_ptr`, `std::shared_ptr`
- **Enum classes:** Preferred over C-style enums (implicit conversions are dangerous)
- **C++20 types:** Prefer over Boost counterparts
- **Boost libraries:** Try to limit libraries requiring linking (prefer C++20 standard)

## Best Practices

- **Classes:** Mark non-derived classes as `final`
- **Exceptions:** Use and derive from `std::exception`
- **Legacy code:** Avoid Yuni framework for new code (legacy dependency)
- **Threading:** Avoid global/static variables (threading issues)
- **TODO comments:** Format as `// TODO(DeveloperName): need to fix it`

## Before Adding State or a Wrapper

Read [architecture.md](architecture.md) first. Then:

- **Look for an existing owner.** Grep for the data you need (`grep -rn <type> src/`); in the
  solver, check `PROBLEME_HEBDO` before adding a holder.
- **No bundling structs** over members that already live elsewhere (e.g. `{problem, entities,
  objectiveValue}` when the LP already exposes the objective).
- **Read values from their source**; do not snapshot what can be queried.
- **No retention flags, reset calls or lifetime bookkeeping** without a measured memory or
  performance reason. "Cheap to hold" and "the two never coexist" are not measurements.
- **Don't re-derive a condition** another layer already checks (e.g. stage selection).
- **Comments say what is non-obvious.** If a paragraph is needed to justify the design,
  the design is probably too complex.
- Prefer the smallest diff that does the job; delete what becomes unreachable.

## Testing Requirements

- Write unit tests covering new functionality
- See examples in `src/tests/libs/`
- Code must compile without warnings on clang++, g++, MSVC
