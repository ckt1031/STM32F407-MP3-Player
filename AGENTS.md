# Agent Instructions

Build firmware changes with `cmake --preset Debug` and `cmake --build --preset Debug`. 

For build, dependency, or optimization changes, also build the Release preset used by CI. 

Preserve the ARM toolchain, C11, pinned dependencies, and ELF output.
