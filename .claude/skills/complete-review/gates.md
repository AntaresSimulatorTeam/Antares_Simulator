# Merge gates: how to check each one

Statuses: **PASS** or **FAIL** (with evidence); **UNAVAILABLE** (the evidence could not be
gathered: no PR, no network, no toolchain, checks pending; say why); **N/A** (the gate does not
apply). Never report PASS without evidence.
`<base>` is the reviewed base (normally `origin/develop`), `<head>` is the pinned SHA.

Branch name, formatting, diff size, build, tests and CI are hard gates when applicable:
FAIL blocks readiness, and UNAVAILABLE prevents a `ready` verdict. Use N/A only when
a gate does not apply, not when its evidence is missing.

| Gate | How | Rule and source |
|---|---|---|
| Branch name | Match the head branch against the regex in `.github/workflows/branchNameValidation.yml` | Hard gate (CI). It does not decide which other workflows run: check their own `on:` triggers |
| Formatting | From the root of a clean worktree at `<head>`, run `clang-format --dry-run --Werror <files>` on changed, non-generated `.cpp/.h/.hpp` files present at `<head>`. This uses the reviewed revision's formatter configuration as well as its source files. N/A if no files qualify | Hard gate (`.github/workflows/clang-format.yml`, 18.1.3, on `pull_request`). Never use `-i` or the in-place format scripts. If local clang-format is not 18.1.3, verify the image version and run `docker run --rm -v <worktree>:/w:ro -w /w antares/clang-format:18 clang-format --dry-run --Werror <files>`. If 18.1.3 is unavailable, report UNAVAILABLE |
| PR title | `gh pr view` title | Team convention (not CI): `^[a-z]+(\([^)]+\))?!?: .+ \[ANT-[0-9]+\]$`. It becomes the merge commit title. N/A without a PR |
| PR body | Read it | `AGENTS.md`: motivation + method proportional to size; a closing list of what was deliberately NOT done; says whether build/tests were run. `docs/` updated if documented behaviour changed. N/A without a PR, except the docs check |
| Diff size | `git diff <base>...<head> --numstat -- . ':!src/tests' ':!docs' ':!*.md' \| awk '{s+=$1+$2} END{print s+0}'` (counts root `CMakeLists.txt`, `cmake/`, `vcpkg.json`, workflows). Subtract generated files (ANTLR) if any | `AGENTS.md`: FAIL above 300 source lines (ask to split) |
| Build | Only from a clean checkout of `<head>`: `git worktree add --detach <tmp> <head>`, then configure a fresh build dir. Use the platform-appropriate vcpkg setup linked from `AGENTS.md` with `BUILD_TESTING=ON`, then `cmake --build <dir> --target <affected>`. Never build the user's checkout or a build dir configured from another source tree. Remove the worktree afterwards | Report the SHA, targets built and result |
| Tests | Build each test target explicitly, then `ctest --test-dir <dir> -R <affected> --no-tests=error --output-on-failure` | Zero matching tests is FAIL of the recipe, not PASS. Changed behaviour needs a test that fails without the change: check by reverting the fix in the worktree, if time allows. Solver result changes need a non-regression study (`Antares_Simulator_Tests_NR`) |
| CI | `gh pr checks <n>`, then `gh run view <id> --log-failed` for each failure | Only checks for `<head>`. Pending checks are UNAVAILABLE, not FAIL |
