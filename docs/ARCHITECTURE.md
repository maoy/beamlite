# Where the code lives

C11 and raylib. `make` builds every `.c` file under `src/`; includes are written from `src/`
(`#include "sim/physics.h"`).

## Folders

| Folder | What it holds |
|---|---|
| `sim/` | soft-body vehicles and aircraft, collision, destruction, ducks, traffic |
| `maps/` | what is in each region: buildings, trees, roads, traffic grid |
| `audio/` | the synthesiser |
| `core/` | clock and small helpers |
| `gfx/` | meshes, models, effects, shaders, post-processing |
| `ui/` | HUD and menus |
| `regions/` | each region's look and name |
| `game/` | the frame loop: input, simulation, camera, drawing, police, sound choice |

One rule is firm: `sim/`, `maps/` and `audio/` know nothing of the window, the renderer or the game
(the headless tests build them alone). `gfx/`, `ui/`, `regions/` and `game/` are not strictly
layered and call each other where they need to.

The game's files include `app.h`; the simulation's include `sim/common.h`.

## The frame

`game/main.c` runs, in order: `input_keys` and `input_controls` (`game/input.c`), `simulate_frame`
(`game/simulate.c`), `camera_update` (`game/camera.c`), then `draw_shadow_pass`, `draw_scene` and
`draw_screen` (`game/draw.c`).

State: `World` (`sim/world.h`) is the simulated world; `Game` (`game/game.h`) is what the frame loop
keeps; `player` (`game/state.h`) is what the player is doing; lighting and weather are in `gfx/env.h`.

## Finding things

| To change... | Look in |
|---|---|
| a vehicle's shape or tuning | `sim/vehicle_defs.c` (building it: `sim/car_build.c`) |
| forces, contact, damage | `sim/dynamics.c`, `sim/collide.c`, `sim/car_state.c`, `sim/step.c` |
| the aircraft | `sim/airliner.c`, `sim/heli.c`, drawn by `gfx/aircraft_draw.c` |
| the coastline | `sim/coast.h` (used by the terrain and the water shader) |
| ground height | `sim/terrain.c` |
| street lamps and signals | placed by `maps/poles.c`, drawn by `gfx/props.c` |
| teleport spots (for the car, and AIRSPOTS for the aircraft) and parked cars | `maps/spawn.c`, each region's `RegionDef` |
| filling stations and fuel | placed by `maps/stations.c`, drawn by `gfx/stations.c`; burned in `sim/dynamics.c`, filled in `game/simulate.c`; smashed and blown up in `sim/blast.c` |
| how vehicles look | `gfx/car_draw.c`, `gfx/car_parts.c`, `gfx/materials.c` |
| shaders | `gfx/shaders/` (passes and uniforms: `gfx/post.c`) |

## Adding a region

1. `maps/<name>.c`: its builder, roads, traffic grid, lamps, parked cars and a `RegionDef`
   (`maps/region_def.h`).
2. `maps/regions.c`: add it to `REGIONS`, the enums (`sim/world.h`) and `REGION_ORDER`.
3. `regions/region_info.c`: its menu text and picture, place names (`ui/places.c`), scenery
   functions and finely meshed ground.
4. `maps/spawn.c`: its teleport spots. `tests/test_world.c` then checks every one.

A few things are still particular to one region and live in its own files, or are named where they
are used: New York's billboards and Broadway reflections, the terrain far from the regions, and the
airport's coastline shapes in `sim/coast.h`. The title menu lays out one card per region.

## Checking a change

`make test` for the headless tests (limits are in `tests/test_*.c`; `tests/check.h`), `make test-controls`
for the keys, and `make test-render` for the lighting passes (it opens a hidden
window; `./build/test_render <folder>` keeps its pictures, with the differences marked). For changes that should not alter behaviour, run
`tools/check.sh save` first and `tools/check.sh` after: it compares test output, the printed results
of 23 scripted runs, and their screenshots. It opens game windows for several minutes. Three of the
runs press keys (`BEAMLITE_KEYS`); the mouse is not scripted.

The `BEAMLITE_*` environment switches that script those runs are all read in `game/dev_hooks.c`
(except `BEAMLITE_SERIAL`, in `sim/step.c`, which turns off parallel physics).
