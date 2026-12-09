# AGENTS.md

Antares Simulator: open-source power system planning tool for long-term adequacy and operational studies.

## Build & Test

**Configure and build** (from project root):
```bash
cmake -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug -j$(nproc)
cmake --build build-debug --target antares-solver  # Specific target
```

**Run tests:**
```bash
cd build-debug && ctest --output-on-failure
ctest -R "test_name" --output-on-failure              # Specific test

# Python pytest (from src/tests/run-study-tests)
python -m pytest -m json --antares-simu-path=<path_to_solver>
```

**Format code:**
```bash
./src/format-code.sh
```

## Rules for this repo

- Smallest diff that solves the problem. <=300 source lines (added + removed, excluding tests, docs and generated files). Split if larger.
- No unrelated changes, renames, formatting, or refactors in the same PR.
- Search for an existing implementation before writing a new one.
- No abstractions, flags, or parameters without a current caller.
- List what you deliberately did NOT do at the end of every change.
- Open PRs as draft, even when ready. A human marks them ready for review.

## Detailed Guidelines

- **[Code Style & Formatting](.github/agents/code-style.md)** - Naming conventions, indentation, includes
- **[C++ Guidelines](.github/agents/cpp-guidelines.md)** - Language standards, types, best practices
- **[Error Handling & Logging](.github/agents/error-handling.md)** - Exception handling, log levels
- **[Git Workflow](.github/agents/git-workflow.md)** - Branch naming, PR requirements
- **[Project Structure](.github/agents/project-structure.md)** - Key directories

See also: [Contributing Guide](docs/developer-guide/6-Contributing.md)
