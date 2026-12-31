# Antares Simulator

C++20 power system simulator for adequacy and operational studies. Code and tests live
in `src/`, documentation in `docs/`.

## Making changes

- Check the root cause before adopting a proposed fix. Search for existing code and tests.
- Before adding solver state, read the [solver architecture](docs/developer-guide/reference/architecture.md)
  and trace where the value is set, changed and reset.
- Make the smallest change that solves the issue. Split diffs over 300 source lines
  (additions + deletions, excluding tests, docs and generated files). Avoid unrelated changes.
- Require a current caller for new abstractions, flags and parameters. Remove code made
  obsolete by the change. Follow the [C++ guidelines](docs/developer-guide/reference/cpp-guidelines.md).
- For bug fixes, test the failing path. When practical, reproduce the failure with the
  regression test before applying the fix. Run affected unit and integration tests.
  For numerical changes, follow the [solver validation checklist](docs/developer-guide/reference/review-checklist.md#solver-validation).
- Update affected docs and record user-visible solver result changes in the [changelog](docs/developer-guide/CHANGELOG.md).
- Leave `resources/Antares_Simulator_Tests_NR` pinned unless the change needs a different revision.

## Build and test

Reuse a compatible build in this worktree. For a fresh Linux x86-64 build with Ninja,
check the [build prerequisites](docs/developer-guide/3-Build.md) and run these commands from the repo root.

```bash
git submodule update --init vcpkg && ./vcpkg/bootstrap-vcpkg.sh
export VCPKG_ROOT="$PWD/vcpkg"
cmake --preset vcpkg -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --target antares-solver

# Example for solver optimisation. Substitute the affected test target and CTest name.
cmake --build build --target unit-tests-for-solver-optimisation
ctest --test-dir build -R '^unit-tests-for-solver-optimisation$' --no-tests=error --output-on-failure
```

For integration tests, see the [Cucumber](src/tests/cucumber/readme.md) and [study test](src/tests/run-study-tests/readme.md) guides.
For C++ formatting, use clang-format **18.1.3**. Check files with `clang-format --dry-run --Werror`.
To format in place, run `./format-code.sh` or `./format-code-docker.sh` from `src/` with explicit file paths.

## Pull requests

- Check [branch naming](.github/workflows/branchNameValidation.yml) and the stricter
  [local hook](.githooks/pre-commit) if enabled. Target `release/9.3.x` for 9.3 fixes.
- Before pushing, check the full diff against the target branch, the request and the
  [review checklist](docs/developer-guide/reference/review-checklist.md).
- Open PRs as drafts. A human marks them ready. The title becomes the merge commit title.
  Team convention is `type(scope): imperative subject [ANT-<n>]`.
- Explain why and how the change works. Report checks passed, failed or skipped on this
  revision and explain gaps. End each change summary with deliberate exclusions.
- Check CI for the pushed commit. Investigate failures and flag pending checks or dependencies.
