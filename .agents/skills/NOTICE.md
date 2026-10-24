# Skill attribution

These project-local skills were installed from the pinned upstream revisions
below and modified for concise, reusable guidance. Project-specific rules remain
in the root `AGENTS.md`. The upstream hooks, agent roles, and executable tooling
are not part of this installation.

| Local skill | Upstream source | License |
| --- | --- | --- |
| `embedded-stm32` | [Mindrally/skills: embedded-stm32](https://github.com/mindrally/skills/tree/7682ca77710e0971eab4e0ae5dddfa281aea0ba5/embedded-stm32) | [Apache-2.0](licenses/mindrally-Apache-2.0.txt) |
| `freertos` | [low-level-dev-skills: freertos](https://github.com/mohitmishra786/low-level-dev-skills/tree/bdc58472fa9f309ed1b3f7d985a0d8e9bd8f4608/skills/embedded/freertos) | [MIT](licenses/low-level-dev-skills-MIT.txt) |
| `cmake` | [low-level-dev-skills: cmake](https://github.com/mohitmishra786/low-level-dev-skills/tree/bdc58472fa9f309ed1b3f7d985a0d8e9bd8f4608/skills/build-systems/cmake) | [MIT](licenses/low-level-dev-skills-MIT.txt) |
| `datasheet-and-refmanual-reading` | [low-level-dev-skills: datasheet reading](https://github.com/mohitmishra786/low-level-dev-skills/tree/bdc58472fa9f309ed1b3f7d985a0d8e9bd8f4608/skills/baremetal/datasheet-and-refmanual-reading) | [MIT](licenses/low-level-dev-skills-MIT.txt) |

Modifications:

- Condensed the entry points and removed unrelated references and configuration
  templates rather than requiring an entire workflow or skill collection.
- Replaced the STM32 UART DMA example with explicit ownership, completed-buffer
  handoff, interrupt-mask preservation, and transfer recovery guidance.
- Distinguished CMSIS-RTOS2 from native FreeRTOS API/stack units and corrected
  the distinction between unshifted NVIC priorities and encoded priority values.
- Removed desktop sanitizer/toolchain and incompatible preset examples from
  CMake guidance; retain the existing project's supported build configuration.
- Clarified exact-package, board/module, operating-limit, and silicon-revision
  checks for datasheet work.

Upstream license texts are reproduced unchanged in `licenses/`. Review new
upstream revisions before updating; reinstalling over these adaptations can
discard the local corrections.
