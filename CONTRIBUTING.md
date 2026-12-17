# Contributing to Logic Simulator

## How to build

CMake is the build source of truth; the `Makefile` is a thin CMake + Ninja
wrapper. Run the commands below from the repository root.

Prerequisites:

- A C++17 compiler
- CMake >= 4.1
- Ninja
- Qt6 (Core, Gui, Widgets, Test, WebSockets)
- Catch2 v3
- OpenGL/GLX development libraries

The lint targets additionally require `clang-format` and `run-clang-tidy`.

Build commands (Debug is the default — local builds carry debug info and
AddressSanitizer):

- `make configure` — configure the Ninja build tree (`cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug`).
- `make all` — configure and build everything (the `build_all` target).
- `make run` — build the main executable and run `./build/main`.
- `make test` — build and run the unit tests (`./build/tests`) and the
  graphics tests (`./build/tests_gfx`).
- `make release` — build an optimized `main` without sanitizers at
  `build-release/main`.
- `make clean` — remove the `build/` and `build-release/` directories.

Windows (MSVC) Debug caveat: AddressSanitizer covers only the `main`
executable. vcpkg's prebuilt Catch2 is not ASan-built, and MSVC ASan
requires every linked static library to match its ABI guards, so
`tests`/`tests_gfx` are built without sanitizers on Windows. On
Linux/macOS all three targets are sanitized in Debug.

CI builds and runs the tests in Debug and the release binaries in Release.
Docs in `doc/` regenerate on push to main and deploy to GitHub Pages.

## Coding style

These conventions are used throughout `src/` and are reflected in
`.clang-format` and `.clang-tidy`:

- 4-space indentation (no tabs) with an 80-column line limit.
- Opening braces on the line after the declaration (classes, functions and
  control statements).
- Headers use `#pragma once` and open with an `@file`/`@author`/`@date`/
  `@details` banner comment.
- System and Qt headers use `<...>`; project headers use `"..."`
  (for example `"core/component.h"`).
- Classes are `CamelCase` and enums are `PascalCase`.
- Functions and variables are `snake_case`; constants are `UPPER_CASE`.
- Member variables end with a trailing underscore (`inputs_`, `p_inputs_`).
- Data members carry trailing `///<` documentation comments; public APIs use
  `@brief`/`@param`/`@details` doc comments.

## Linting and formatting

Formatting is configured in `.clang-format` (Microsoft-based style, 4-space
indent, 80-column limit, brace wrapping, ordered include categories).
`.clang-tidy` enables bugprone, performance, modernize and
`readability-identifier-naming` checks, with naming options matching the
conventions above. All checks are driven by the `Makefile`:

- `make format` — run `clang-format -i` over all tracked C/C++ sources.
- `make tidy` — run `run-clang-tidy` with `-fix` to apply suggested fixes.
- `make format-check` — check formatting with `clang-format --dry-run --Werror`
  without changing files.
- `make check-includes` — reject absolute or non-relative `#include "..."`
  paths.
- `make tidy-check` — run `run-clang-tidy` without applying fixes.
- `make lint` — check-only pipeline that runs `format-check`,
  `check-includes` and `tidy-check`; it does not modify any files.
