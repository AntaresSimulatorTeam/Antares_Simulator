# C++ guidelines (quick reference)

Short reference for contributors and coding agents. The full style guide is
[Contributing](../6-Contributing.md). Layout (braces, indentation, line width, pointer alignment,
include grouping) is enforced by `.clang-format`: run clang-format 18 instead of formatting by hand.

## Rules clang-format does not enforce

- C++20. Prefer standard types over Boost; avoid Boost libraries that need linking.
  No Yuni in new code.
- Braces on every `if`/`for`/`while` body, even one line.
- Naming: new files `CamelCase.cpp`/`.h`; functions `lowerCamelCase`; classes `CamelCase`;
  compile-time constants `kCamelCase` (`constexpr`); `enum class` values `UPPER_CASE`;
  namespaces `lower_case`. No Hungarian prefixes or suffixes. `using`, not `typedef`.
- `#pragma once`. `final` on classes that are not derived. `enum class`, not C enums or macros.
- No global or mutable `static` state: the solver runs years on several threads.
- `// TODO(name): ...` for known debt.
- No warnings on g++, clang++ or MSVC.

## Errors and logs

- Exceptions derive from `std::exception`. Throw and let the caller decide; do not add
  warn-or-throw policy flags.
- `Antares::logs.error()`: the simulation stops. `warning()`: something is ignored and the run
  continues. `info()`: for users. `debug()`: for developers. Never `logs.fatal()`.
- Every `catch` logs what failed, with the file and `e.what()`.

## Before adding state or a wrapper

Read [architecture.md](architecture.md) first. Then:

- **Look for an existing owner.** Grep for the data (`grep -rn <type> src/`). In the solver,
  check `PROBLEME_HEBDO` before adding a holder.
- **No bundling structs** over members that already live elsewhere (e.g. `{problem, entities,
  objectiveValue}` when the LP already exposes the objective).
- **Read values from their source**; do not snapshot what can be queried.
- **No retention flags, reset calls or lifetime bookkeeping** without a measured memory or
  performance reason. "Cheap to hold" and "the two never coexist" are not measurements.
- **Don't re-derive a condition** another layer already checks (e.g. stage selection).
- **Comments say what is non-obvious.** If a paragraph is needed to justify the design,
  the design is probably too complex.
- Delete what becomes unreachable.

## Tests

New behaviour comes with Boost.Test unit tests (examples in `src/tests/src/`) that check values,
not only "no exception". See [review-checklist.md](review-checklist.md#tests).
