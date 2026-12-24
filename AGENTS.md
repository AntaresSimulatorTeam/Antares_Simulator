# AGENTS.md

Antares Simulator: open-source power system planning tool for long-term adequacy and operational studies.
C++20, CMake + vcpkg, Boost.Test, pytest. Code lives in `src/` (`libs/`, `solver/`, `tools/`, `api/`,
`tests/`); docs in `docs/`.

## Build & Test

Linux x86-64 with Ninja (the `vcpkg` preset uses `x64-linux-release`). First time:
`git submodule update --init vcpkg && ./vcpkg/bootstrap-vcpkg.sh`.
For Windows or other configurations, see the [build guide](docs/developer-guide/3-Build.md).
Tests are only built with `BUILD_TESTING=ON`.
```bash
export VCPKG_ROOT=$PWD/vcpkg
cmake --preset vcpkg -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON   # build dir: build/
cmake --build build --target antares-solver                          # the solver
cmake --build build --target <test_target>                           # build the test you run
ctest --test-dir build -R "<test_name>" --no-tests=error --output-on-failure
```

Study tests (pytest, from `src/tests/run-study-tests`): the command and options are in its
[readme](src/tests/run-study-tests/readme.md); use `-m json` for the JSON-defined studies.

**Format:** CI requires clang-format **18.1.3**.
`cd src && ./format-code.sh [files]` refuses other versions; `src/format-code-docker.sh` works anywhere.
Both rewrite files in place; to only check, run `clang-format --dry-run --Werror <files>`.

## Rules for changes you write (agent-written PRs)

- Smallest diff that solves the problem. <=300 source lines (added + removed, excluding tests, docs and generated files). Split if larger.
- No unrelated changes, renames, formatting, or refactors in the same PR.
- Search for an existing implementation before writing a new one.
- No abstractions, flags, or parameters without a current caller.
- List what you deliberately did NOT do at the end of every change.
- Open PRs as draft, even when ready. A human marks them ready for review.

## Git and PRs

- Branch names must pass `.github/workflows/branchNameValidation.yml` (local hook:
  `git config core.hooksPath .githooks`).
- Which other workflows run depends on each workflow's own `on:` triggers: build workflows run on
  push to a branch list, formatting and SonarCloud on `pull_request`.
- PR title = merge commit title: `type(scope): imperative subject [ANT-<n>]` (team convention, not CI-enforced).
- PR body: motivation (why), method (how), proportional to size; say if build or tests were not run.
- Update `docs/` when a documented behaviour changes.
- Don't move the `resources/Antares_Simulator_Tests_NR` submodule unless the PR needs it.
- 9.3 fixes target `release/9.3.x`.

## References (read when relevant)

- [C++ guidelines](docs/developer-guide/reference/cpp-guidelines.md): naming, errors and logs, before adding state.
- [Solver architecture](docs/developer-guide/reference/architecture.md): read before adding a struct, member, flag or cache in `src/solver/`.
- [Review checklist](docs/developer-guide/reference/review-checklist.md): recurring maintainer review comments.
- [Contributing](docs/developer-guide/6-Contributing.md): full style guide for humans.
