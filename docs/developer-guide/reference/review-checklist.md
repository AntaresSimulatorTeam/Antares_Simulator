# Review checklist

Use the sections relevant to the change. PR numbers identify examples from previous reviews.

## Duplicated data or logic (check this first)

- Look for an existing owner before adding state. Check [solver lifetimes](architecture.md#state-that-outlives-the-solve)
  and confirm the value is still valid when read. For example, #4087 removed a redundant LP
  holder because `PROBLEME_HEBDO` already kept the LP and its entity container alive.
- Read values such as `lp.objectiveValue()` from their owner. Require measurements for
  retention flags or manual resets introduced to save memory.
- Reuse existing helpers and checks. For example, `OptimisationsSimulationTable` owns stage selection.

## Correctness (HIGH)

- Unsigned subtraction without a guard wraps: check `a >= b` first, as
  `LegacyExtraOutputs.cpp` does for `timeIndex - getGlobalFirstTimeStep()` (#3739).
- Sentinel indices (`-1` when a feature is off, e.g. `LayerStorage`) are not valid indices (#3799).
- No dereferencing `begin()` or calling `front()` without establishing non-emptiness; no `.value()` without establishing engagement; check nullable `timeSumNode->from()` (#3719).
- Bounds stay consistent: clamp so `Xmax >= Xmin` (#3853).
- No address of a local stored in a long-lived structure; no "parallel lifecycles" (#3853).
- Enumerate enum values explicitly (`mode == A || mode == B`, not `mode != C`) (#3999).
- Combined boolean conditions: write the truth table (#3996). Symmetric features (up/down,
  store/release) get symmetric conditions (#2684).
- Removing a call/check or swapping a library function (`Yuni::trim` vs `boost::trim`) changes
  behaviour: justify it (#3498).
- Output stability: don't silently stop writing or rename an output file (#3858).
- Check that validation accepts valid inputs (#2829).
- Typos that become logic bugs (`node["id"]` for `node[nodeName]`) (#3475).
- A `std::set` of parsed keys hides duplicates (#3976); concatenated string keys collide, use
  `std::pair` (#3739); narrow integer types need overflow reasoning (#3588).
- No `__attribute__((packed))` on computational structs (#3579).
- Numerical tricks (cost noise) must not leak into outputs (#3799).
- `assert` disappears in release: use a real check (#3719).
- Ignored return values or swallowed exceptions; skipped years due to playlists.
- Const-correctness: no modification through a const ref; no forced copies.

## Performance

- Index by `area->index` with a `std::vector`, not `std::map<AreaName, …>` (#4006).
- One lookup: `if (auto it = m.find(k); it != m.end())`, not `contains` + `at` (#4005).
- Move invariant work outside loops. For example, `SimulationTable` resolves columns once
  in its constructor so `addEntry()` can reuse the handles (#3687).
- Compute only when the feature is enabled; better, don't register the constraint group (#2575).
- No accidental copies: `for (auto x : c)`, `YAML::Node n = other["k"]` (#3792).
- No iteration over a temporary empty map built by a ternary (#3719).
- Direct accessors (`component.getModel()`) over linear searches (#3749).
- Fixed-size dimensions → `std::array` (#3854). Never add zero coefficients to constraints (#3397).
- Performance or memory claims come with a measurement (#3692).

## Design and simplicity

- Short functions, no nested ternaries (#3642).
- One parameterised function over two near-duplicates; one function, not `has_x` + `has_no_x` (#3483).
- No class with two modes driven by a nullable pointer: make it a reference or split (#3512).
  Factory or virtual methods over `impl_ != nullptr` checks everywhere.
- Stateless over stateful: pass values, don't set then reset members (#3926).
- Single source of truth for IDs and constants (`Build…ComponentId()`) (#3822).
- One struct instead of parallel containers keyed identically (#3739).
- `enum class` instead of strings, bools, ints or magic numbers (#3811).
- Parse first, then apply business logic (#3867).
- `PROBLEME_HEBDO` and `Parameters` are not dumping grounds. New CLI behaviour goes in
  command-line flags, not `generaldata.ini`, unless the spec says so (#3854).
- Remove what adds nothing: pass-through wrappers, trivial aliases, `optional<vector>`,
  single-owner `shared_ptr`, unused parameters, dead or commented-out code (#3566).
- Delete dangerous default constructors (a `ThreadPool` with no threads).
- Scope: no unrelated changes, renames or formatting; split refactors from features (#3483).
- Abstractions, flags or parameters without a current caller: remove.
- Comments longer than the code they justify: the design is probably too heavy.

## C++ idioms

- STL algorithms (`find_if`, `any_of`, `std::clamp`, `std::numeric_limits`, not `DBL_MAX`).
- `return cond;`, not `if (cond) return true; return false;` (#3535).
- `if constexpr` / `requires` chains end with `static_assert` (#3599).
- `using Base::Base;`; `explicit` single-argument constructors (#3811).
- `~T() override = default;`; consistent `override` / `final` (#3760).
- `opt.emplace()`, `opt->m`; `T*` over `optional<reference_wrapper<T>>` (#2575).
- `const auto*`, const-ref params, `[[nodiscard]]` on `bool load()`-style functions.
- Structured bindings in range-for; explicit lambda captures, not `[&]` everywhere (#3749).
- No redundant initialisers (`= {}`, `= nullptr` on smart pointers, `T() = default`) (#4010).
- `fmt::format`, not `ostringstream` or concatenation; no `std::to_string` inside it (#3729).
- Prefer `constexpr std::string_view` for string literals. C++20 supports `std::string` in
  constant evaluation, but any storage allocated during the evaluation must be freed before it ends.
- Headers: definitions in `.cpp`; implementation-only helpers in an anonymous namespace;
  don't leak third-party headers; include what you use (#3986).
- No `.c_str()` where `std::string` is accepted; no mutex in single-threaded code (#3475).

## Errors and logs

- Check [error handling and logging](cpp-guidelines.md#errors-and-logs) in each `catch` (#3729).
- Every silent skip gets an `info`/`debug` log (#3860).
- Check return codes and handle conversion errors such as exceptions from `std::stoul` (#3843).
- Warn when a user setting is ignored (ramping with `uc-mode = fast`) (#3967).
- Report all offenders, not the first (#3822). Use domain vocabulary ("short-term storage" is not
  a "cluster"); no malformed messages when context is empty (`"in file  : ..."`) (#3792).
- Absent optional fields must not warn.

## Tests

- Cover new behaviour with Boost.Test in `src/tests/src/`. SonarCloud requires
  at least 60% coverage on new code (#3899).
- Test values, not only "no exception"; cover beyond `t = 0` and the disabled-entity case (#3947).
- Weakened assertions (only `errors.size() > 0`) are HIGH (#3729).
- `BOOST_REQUIRE_EQUAL(v.size(), n)` before indexing (#3652).
- No void or duplicated assertions (#3854); names say what they test (#3735).
- Fixtures, `BOOST_DATA_TEST_CASE`, raw string literals for YAML/INI (#4014). Reuse helpers
  (`NullResultWriter`, `InMemoryWriter`). No large `Study` on the stack; no shared mutable studies.
- Behave steps never modify a shared study in place (#3854).
- Code used only by tests: consider removing it.

## Solver validation

- Use distinct hours, series and years so swapped arguments affect the result.
  Ensure fixture defaults cannot satisfy the assertion on their own.
- Check period boundaries and affected modes (e.g. fast and accurate). For numerical limits,
  test both rounding at the threshold and a genuine violation.
- For changed results, use a [non-regression study](../4-Tests-dev.md) from `Antares_Simulator_Tests_NR`.
  Compare against legacy output or an independent calculation. Check unaffected outputs too.
- For JSON studies, unpack the relevant SimTest batch under `resources/batches/` and verify
  `src/tests/run-study-tests/executables.ini` points to the current build. Run the `json`
  CTest and check that the intended studies ran. CI selects the release in `simtest.json`
  and the batch (e.g. `valid-simu-tables`) in `.github/workflows/ubuntu.yml`.
- For a mismatch, identify the study, entity, output and time step. Explain the difference
  from the inputs and formula before updating references or tolerances (#3829). Flag any
  required SimTest release in the PR.

## Docs, CI and repo hygiene

- User-facing change ⇒ `docs/user-guide` (+ migration guide/script for format changes) (#3843).
  Documented keys match exactly what the code parses, for every entity type (#3729).
- Document option interactions (#3867).
- vcpkg: declare each Boost component used; reuse CMake macros (`link_antlr4`) (#3860).
- If updating `Antares_Simulator_Tests_NR`, use a commit on its `main` branch (#3811).
- Remove temporary workflow triggers and `# TODO remove` before merge (#3839).
- No `// Created by …` headers (#3719).
