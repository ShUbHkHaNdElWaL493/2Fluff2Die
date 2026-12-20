# 2fluff2die

<!-- Keep this file short: it is loaded on every turn. Commands and conventions only.
     Personal notes go in CLAUDE.local.md (gitignored). -->

## Purpose
2Fluff2Die: a 2.5D action rogue-lite in C++17 (SDL3 + SDL_GPU). Design: `GAMEPLAY.md` (canonical); architecture: `docs/ARCHITECTURE.md`.

## Layout
- `include/<system>/`, `src/<system>/`, `tests/<system>/`: one folder per system (logger, core, then platform, render, ...); layering enforced by `f2d_check_layers`.
- `cmake/`: module helpers + layer check · `.github/workflows/ci.yaml`: CI (Linux + Windows + lint).

## Rules
- Every change comes with tests (see the stack sections below); /check (local CI) must pass.
- CI is added with /add-workflow once the repo is hosted. Git is handled by the user.

<!-- stack:cpp -->
## C++ (CMake)
- Configure: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug` · build: `cmake --build build -j`
- Test: `ctest --test-dir build --output-on-failure` · one test: add `-R <Regex>`
- Lint: `run-clang-tidy -p build -quiet '^(?!.*(_deps|/build/)).*'` (naming plus bug checks; errors fail CI)
- C++17, Google style via `.clang-format` (the hook formats edited files). Headers in `include/<system>/`,
  sources in `src/<system>/`, GoogleTest tests in `tests/<system>/`, registered with `gtest_discover_tests`.
- Naming is enforced by `.clang-tidy`: `my_variable`, `myFunction()`/methods, `MyClass`, members like
  variables (no prefix or suffix), `UPPER_SNAKE` for constexpr/static/global constants and enum values.
- Keep logic in libraries so it can be unit-tested; `main` stays thin. Every library needs gtest tests.
- CI-equivalent (presets, Ninja, `build/debug`): `cmake --preset debug -DF2D_WARNINGS_AS_ERRORS=ON` · `cmake --build --preset debug` · `ctest --preset debug` · `cmake --build --preset debug --target f2d_check_layers`.
