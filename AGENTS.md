# AGENTS.md

Antares Simulator: open-source power system planning tool for long-term adequacy and operational studies.
C++20, CMake + vcpkg, Boost.Test, pytest. Code lives in `src/` (`libs/`, `solver/`, `tools/`, `api/`,
`tests/`); docs in `docs/`.

## Before changing code

- Identify the expected behaviour and verify the root cause. Treat an issue's proposed
  implementation as a hypothesis unless the user explicitly requires it.
- Trace affected values from input to output. Before adding solver state, read the
  [solver architecture](docs/developer-guide/reference/architecture.md) and check where
  existing values are initialised, overwritten and restored across optimisation periods.
- Search for existing implementations, validation loops and tests. Reuse them when their
  meaning, lifetime and coverage match the requirement.

## Build & Test

Reuse a compatible build directory for this worktree when available. For a new Linux
x86-64 build with Ninja, the `vcpkg` preset uses `x64-linux-release`. Initialise vcpkg once
with `git submodule update --init vcpkg && ./vcpkg/bootstrap-vcpkg.sh`.
For Windows or other configurations, see the [build guide](docs/developer-guide/3-Build.md).
Tests are only built with `BUILD_TESTING=ON`.

```bash
export VCPKG_ROOT="$PWD/vcpkg"
cmake --preset vcpkg -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON   # build dir: build/
cmake --build build --target antares-solver                          # the solver
# Example for solver optimisation changes. Select the affected targets for your change.
cmake --build build --target unit-tests-for-solver-optimisation
ctest --test-dir build -R '^unit-tests-for-solver-optimisation$' --no-tests=error --output-on-failure
```

- For a bug fix, add a regression test that exercises the failing path. When practical,
  confirm it fails for the original reason before applying the fix and passes afterwards.
- Run the affected unit and integration tests. For numerical changes, follow the
  [solver validation checklist](docs/developer-guide/reference/review-checklist.md#solver-validation).
  See the [Cucumber guide](src/tests/cucumber/readme.md) and [study test guide](src/tests/run-study-tests/readme.md).
- Format only touched files. CI requires clang-format **18.1.3**. From `src/`, pass explicit
  file paths to `./format-code.sh` or `./format-code-docker.sh`. Both rewrite files in place.
  Use `clang-format --dry-run --Werror` with file paths to check without editing.

## Rules for changes you write (agent-written PRs)

- Smallest diff that solves the problem. <=300 source lines (added + removed, excluding tests, docs and generated files). Split if larger.
- No unrelated changes, renames, formatting, or refactors in the same PR.
- Remove copies and code made obsolete by the change after checking remaining callers.
- No abstractions, flags, or parameters without a current caller.
- List what you deliberately did NOT do at the end of every change.
- Open PRs as draft, even when ready. A human marks them ready for review.

## Git and PRs

- Branch names must pass `.github/workflows/branchNameValidation.yml` (local hook:
  `git config core.hooksPath .githooks`).
- Which other workflows run depends on each workflow's own `on:` triggers: build workflows run on
  push to a branch list, formatting and SonarCloud on `pull_request`.
- PR title = merge commit title: `type(scope): imperative subject [ANT-<n>]` (team convention, not CI-enforced).
- Before pushing, review the complete diff against the target branch and the original request.
  Check for a simpler correct solution, unintended changes and missing regression coverage.
- Explain the motivation and implementation in the PR. Report what passed, what failed and
  what could not be run, with reasons. Distinguish earlier validation from the current revision.
- After opening or updating a PR, inspect CI for the pushed commit. Investigate failures and
  report any pending checks or external dependencies.
- Update `docs/` when a documented behaviour changes. Record user-visible changes to solver
  results in the [changelog](docs/developer-guide/CHANGELOG.md).
- Don't move the `resources/Antares_Simulator_Tests_NR` submodule unless the PR needs it.
- 9.3 fixes target `release/9.3.x`.

## References (read when relevant)

- [C++ guidelines](docs/developer-guide/reference/cpp-guidelines.md): naming, errors and logs, before adding state.
- [Review checklist](docs/developer-guide/reference/review-checklist.md): recurring maintainer review comments.
- [Contributing](docs/developer-guide/6-Contributing.md): full style guide for humans.
