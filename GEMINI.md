# GEMINI.md — Exofarm Project Guidelines

## Architecture Overview
- **`SimWorld` (`src/core/world.h`, `src/core/world*.cpp`)**: Deterministic fixed-point simulation core, split by domain:
  - `world.cpp` — core lifecycle, `tick()`, movement, collision, entities, stats, equipment, chunk tiers
  - `world_snapshot.cpp` — `snapshot()`, `restore()`, `get_state_hash()`, binary serialization
  - `world_mapgen.cpp` — procedural terrain, tectonics, erosion, hydrology, rivers, lakes
  - `world_vegetation.cpp` — procedural tree placement, chunk streaming, wood chopping
  - `world_environment.cpp` — solar irradiance, power grid simulation, weather & environment tick
  - `world_farming.cpp` — soil, crops, fertilizer, structure placement/removal
  - `world_bots.cpp` — bot spawning, jobs, bytecode programs, port wiring, bot tick
- **`SimBridge` (`src/gdextension/sim_bridge.*`)**: The GDExtension data highway between `SimWorld` and Godot.
- **Procgen Trees (`src/core/botanical_tree.*`, `src/gdextension/botanical_tree_bridge.*`)**: Tree templates/presets for procedural generation.
- **Scenes & GDScript (`main.tscn`, `scenes/`, `scripts/`)**:
  - Build node hierarchies and UI in `.tscn` scenes (`main.tscn`, `scenes/player/player.tscn`, `scenes/ui/game_hud.tscn`) and wire them with `@onready` references and signals (`scripts/game_hud.gd`), rather than constructing scenes or UI procedurally in code.

## Working Rules for Agents
1. **Ask Before Guessing**: If requirements, intent, or architectural direction are unclear, ask the user for clarification instead of making assumptions.
2. **Avoid Hacky Shortcuts**: Do not paper over bugs with workarounds, silent fallbacks, or duplicated logic. Keep modules focused, small, and clean.
3. **Stop After 3 Failed Attempts**: If you try to fix a problem 3 times without resolving it, **stop**. Report what you tried, what failed, and what you observed, then discuss the next approach with the user before continuing.
4. **Verify Changes**:
   - After C++ / `SConstruct` changes, build and run the relevant headless tests (`scons all_tests -j4`, then run the affected `bin/test_*.exe` binaries) and/or `scons -j4` for the GDExtension library.
   - Never claim a build or test passed without running it after your final edit.
5. **Knowledge Graph (`graphify`)**: When running `graphify` on this repository, exclude `assets/`.
