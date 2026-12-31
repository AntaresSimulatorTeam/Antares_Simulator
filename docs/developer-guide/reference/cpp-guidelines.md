# C++ guidelines (quick reference)

See [Contributing](../6-Contributing.md) for the full style guide. Use `.clang-format` for layout.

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

## State and tests

See the review checklist for [data ownership](review-checklist.md#duplicated-data-or-logic-check-this-first)
and [test coverage](review-checklist.md#tests).
