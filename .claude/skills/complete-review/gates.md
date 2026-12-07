# Merge gates: how to check each one

Statuses: **PASS** or **FAIL** (with evidence); **UNAVAILABLE** (the evidence could not be
gathered: no PR, no network, no toolchain, checks pending; say why); **N/A** (the gate does not
apply). Never report PASS without evidence.
`<base>` is the reviewed base (normally `origin/develop`), `<head>` is the pinned SHA.

| Gate | How | Rule and source |
|---|---|---|
| Branch name | Match the head branch against the regex in `.github/workflows/branchNameValidation.yml` | Hard gate (CI). Whether other workflows run depends on their own `on:` triggers |
| Formatting | `clang-format --dry-run --Werror` on changed, non-generated `.cpp/.h/.hpp` at `<head>` | Hard gate (`.github/workflows/clang-format.yml`, clang-format 18.1.3). `src/format-code.sh` refuses other versions, so keep its output and don't redirect it to `/dev/null`. Use `src/format-code-docker.sh`, or run 18.x directly and note the version |
| PR title | `gh pr view` title | Team convention (not CI): `^[a-z]+(\([^)]+\))?!?: .+ \[ANT-[0-9]+\]$`. It becomes the merge commit title. N/A without a PR |
| PR body | Read it | `AGENTS.md`: motivation + method proportional to size; a closing list of what was deliberately NOT done; says whether build/tests were run. `docs/` updated if documented behaviour changed. N/A without a PR, except the docs check |
| Diff size | `git diff <base>...<head> --numstat -- 'src/*' ':!src/tests' \| awk '{s+=$1+$2} END{print s+0}'`. Subtract generated files (ANTLR) if any | `AGENTS.md`: FAIL above 300 source lines (ask to split) |
| Build | Use an existing configured build dir of the same tree, or a worktree at `<head>` (`git worktree add`). Never switch or modify the user's checkout. `cmake --build <dir> --target <affected>` | Configure as in `AGENTS.md` (vcpkg preset, `BUILD_TESTING=ON`). Report which targets were built |
| Tests | `ctest --test-dir <dir> -R <affected>` | Changed behaviour needs a test that fails without the change: check by reverting the fix in the worktree, if time allows. Solver result changes need a non-regression study (`Antares_Simulator_Tests_NR`) |
| CI | `gh pr checks <n>`, then `gh run view <id> --log-failed` for each failure | Only checks for `<head>`. Pending checks are UNAVAILABLE, not FAIL |
