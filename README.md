# RoguelikeLib & RTUI

[![Deploy Documentation](https://github.com/jaydg/RoguelikeLib/actions/workflows/docs.yml/badge.svg)](https://github.com/jaydg/RoguelikeLib/actions/workflows/docs.yml)
[![License](https://img.shields.io/badge/license-BSD-blue.svg)](LICENSE)

A modern C++20 toolkit for roguelike games and terminal applications.

RoguelikeLib provides the core algorithms. RTUI builds on that core and
can display its interface in a terminal or, with the optional SDL backend,
in a graphical window.

1. **RoguelikeLib Core (`roguelikelib`)**  
   A standalone, portable C++20 algorithmic library providing procedural
   map generation, field of view (FOV), pathfinding, distance maps,
   scheduling, name generation, and high-performance PRNG.  
   **RoguelikeLib has zero UI or terminal dependencies** and can be
   integrated into any game engine, console tool, or graphical
   framework.

2. **Roguelike Terminal UI (`rtui`)**  
   A C++20 UI library that depends on RoguelikeLib for geometry and maps.
   It provides raw terminal mode ownership, differential screen buffer
   compositing, a docking window manager with tab groups, mouse-drag
   scrollbars, interactive widgets (lists, text input), and map
   viewport rendering.

Originally developed by Jakub Debski (2006–2007) and hosted on
SourceForge, the library has been revitalized with modern C++20 modules,
comprehensive test suites, and extensive procedural generation
capabilities.

---

## Documentation

Full documentation, user guides, and API reference are generated with
Doxygen and published to GitHub Pages:

📖 **[Online Documentation](https://jaydg.github.io/RoguelikeLib/)**

*For a local copy, see [Generating Documentation Locally](#generating-documentation-locally).*

The documentation is split into separate tracks for each library:

### RoguelikeLib Core Guides
- **[Getting Started](docs/roguelikelib/getting_started.md)**:
  Library architecture, Xmake targets, and importing C++20 modules.
- **[Core Algorithms & Randomness](docs/roguelikelib/algorithms.md)**:
  Field of view, A* pathfinding, distance maps, and Xoshiro256++ PRNG.
- **[Town Generation](docs/roguelikelib/town_generation.md)**:
  Fortified towns, ramparts, gates, market squares, and constrained room
  growth (GAMEON 2010).
- **[Map Stamping & Wilderness](docs/roguelikelib/map_stamping.md)**:
  Map stamping, automated road networks, Voronoi biomes, animal trails,
  and chasms.

### RTUI Guides
- **[Getting Started](docs/rtui/getting_started.md)**:
  Build an interactive terminal program or add the SDL3 backend.
- **[Screen & Terminal Lifecycle](docs/rtui/screen_terminal.md)**:
  POSIX terminal ownership (`RL::CTerminal`), signal safety, and
  differential frame updates (`RL::CScreen`).
- **[Window Manager & Docking](docs/rtui/windows_docking.md)**:
  Docking, tabbed containers, window options, focus routing, and
  scrollbar dragging.
- **[Widgets: List & Input](docs/rtui/widgets.md)**:
  Selectable lists (`RL::CListWindow`) and text input prompts
  (`RL::CInputWindow`).
- **[Map Viewport & Camera](docs/rtui/map_viewport.md)**:
  Map viewport blitting (`DrawMap`), camera tracking (`CameraOrigin`),
  and screen coordinates (`OnScreen`).

---

## Build and Run

The getting-started guides give the tested Xmake and compiler setup,
a complete project, and the command to run it.

- [Build a dungeon with RoguelikeLib](docs/roguelikelib/getting_started.md)
- [Build a terminal application with RTUI](docs/rtui/getting_started.md)

The tests and demos each have their own `xmake.lua`. Run Xmake from
the corresponding directory and use the toolchain setup from either guide.

## Running Tests

The test suite covers both RoguelikeLib and RTUI:

```sh
cd tests
xmake config --toolchain=clang --cxflags="-resource-dir=$(clang++ -print-resource-dir)"
xmake test -j 1
```

To run a specific test suite or test matching a pattern:

```sh
xmake test -j 1 roguelikelib-tests/Screen
xmake test -j 1 "roguelikelib-tests/*Tabs"
```

---

## Interactive Demos

Two interactive demos are included:

### Feature Demo (`demo-features`)
An interactive terminal application showcasing six core features across
selectable tabs:
1. **Map generators**: Explore dungeons, towns, and wilderness maps.
   Use `C` on Castle, Riverland, Cave and Glade, or Multi-Region Wilderness
   to edit generator settings.
2. **FOV**: Interactive field of view calculation with moving observers.
3. **Path finding**: Real-time A* path calculation.
4. **Distance map**: Dynamic Dijkstra distance field visualizer.
5. **Scheduler**: Turn-based action scheduler.
6. **Calendar**: In-game calendar and clock simulator.

```sh
cd demo-features
xmake config --toolchain=clang --cxflags="-resource-dir=$(clang++ -print-resource-dir)"
xmake build -j 1
xmake run demo-features
```

*Controls*: Use `1`–`6` or `Tab` to switch tabs; `R` to regenerate maps;
`h`/`j`/`k`/`l` or arrow keys to pan; mouse wheel to scroll; `M` to set
custom map dimensions (e.g. `200x100`); `Q` or `Esc` to quit. Run with
`--help` for command-line options.

### Demo Game (`demo-game`)

Install the native [notcurses](https://github.com/dankamongmen/notcurses)
development package and `pkg-config`. Check that
`pkg-config --modversion notcurses` finds the library before configuring Xmake.

```sh
cd demo-game
xmake config -m debug --toolchain=clang --cxflags="-resource-dir=$(clang++ -print-resource-dir)"
xmake build -j 1
xmake run demo-game
```

---

## Generating Documentation Locally

Install Doxygen 1.18.0 (the version used for deployment), Graphviz, LaTeX
with `dvips` and the `newunicodechar` package, and Ghostscript. Run these commands from the repository root:

```sh
mkdir -p build/docs
doxygen Doxyfile
```

The resulting HTML site will be generated at
`build/docs/html/index.html`. Open it in any web browser to view the
interactive documentation.

---

## Credits & License

Besides the original work of Jakub Debski, the library incorporates work
from several contributors (see [AUTHORS](AUTHORS)):
- **Kusigrosz**: Delve map generator (`rl.mapgenerators.delve`),
  winding path generator, and Markov name generator (`rl.names`).
- **Adam Milazzo**: Field of view algorithm (`rl.fov`).
- **illyigan**: Terminal color formatting (`stc`).
- **Sebastiano Vigna & David Blackman**: PRNG engine based on
  xoshiro256++ 1.0 (`xoshiro256`).

Licensed under the [BSD 3-Clause License](LICENSE).
