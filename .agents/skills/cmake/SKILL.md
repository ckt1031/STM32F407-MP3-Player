---
name: cmake
description: Maintain CMake targets, dependency propagation, FetchContent, presets, and cross-compilation settings. Use for build configuration changes and configure or link failures.
license: MIT
metadata:
  source: https://github.com/mohitmishra786/low-level-dev-skills/tree/bdc58472fa9f309ed1b3f7d985a0d8e9bd8f4608/skills/build-systems/cmake
---

# CMake maintenance

Modified from low-level-dev-skills: retained target-based build guidance and
removed desktop templates and incompatible preset/toolchain assumptions.
See [attribution and license](../NOTICE.md).

Inspect AGENTS.md, CMakeLists.txt, presets, the toolchain, and CI entry points.
Use the existing configure/build commands and keep generated-file ownership.

## Targets and dependencies

- Apply sources, include paths, definitions, compile options, and link options
  to the target that owns them.
- Use PRIVATE for implementation requirements, PUBLIC for requirements also
  needed by consumers, and INTERFACE for consumer-only requirements.
- Inspect actual propagation before changing a global/toolchain setting.
  Avoid rewriting a working toolchain solely to enforce a preferred style.
- Keep fetched dependencies reproducible with pinned revisions. Check their
  supported CMake options and exported targets rather than guessing names.
- Preserve the project's language standard, enabled languages, source discovery,
  output formats, and existing dependency boundaries unless the task changes them.

## Presets and cross-compilation

- Use the repository's preset names and out-of-source build directories.
  Preserve preset schema compatibility with the supported CMake version.
- Distinguish the build host from the target. Keep compiler selection,
  architecture/ABI flags, linker scripts, and try-compile behavior consistent.
- Do not substitute a Linux cross-toolchain for a bare-metal toolchain.
- Host test binaries may use sanitizers when supported; do not add desktop
  runtime, shared-library, or sanitizer assumptions to MCU firmware.
- Keep generated integration separate from handwritten target additions.

## Diagnose and validate

- Reproduce the failing preset and capture the first meaningful configure,
  compile, or link error.
- Use compile_commands.json or verbose builds to inspect actual compiler
  arguments, definitions, include paths, and link order.
- For memory/link failures, inspect the ELF, map, and linker regions instead of
  changing optimization flags blindly.
- Build configurations affected by the change. Confirm expected artifacts and
  inspect warnings; configuring successfully does not establish link success.
- Keep a fresh configure separate from a destructive clean. Remove cached build
  state only when it is implicated, and stay within generated build directories.
