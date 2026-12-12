# Getting Started with RoguelikeLib {#roguelikelib_getting_started}

**RoguelikeLib** is a lightweight, portable C++20 library providing core algorithms and data structures for roguelike games and simulations.

@note RoguelikeLib contains **zero UI or terminal dependencies**. It operates purely on data structures such as `RL::CMap`, `RL::Position`, `RL::Size`, and algorithms for map generation, pathfinding, field of view, scheduling, and randomness.

<hr/>

## Build Requirements

Install Xmake and a C++ compiler and standard library that support named
modules and `import std`. Xmake's language setting is `c++20`, but the
toolchain still needs to provide the standard library module. On Linux,
the examples below were tested with Xmake 3.0.9, Clang 23, and libstdc++ 16.
Install `clang-scan-deps` from the same Clang release.

## Create and Run a Project

Create a project directory with an `xmake.lua` file and a `src/main.cpp`.
Replace the path in `includes` with the path to your RoguelikeLib checkout.

```lua
includes("path/to/RoguelikeLib/roguelikelib")

target("MyGame")
    set_kind("binary")
    set_languages("c++20")
    add_deps("RoguelikeLib")
    add_files("src/main.cpp")
```

---

### Generate a Map

Save this program as `src/main.cpp`. It generates a seeded dungeon and
prints how many cells the observer can see.

```cpp
import rl.map;
import rl.position;
import rl.tile;
import rl.mapgenerators.delve;
import rl.fov;
import rl.randomness;
import std;

int main() {
    RL::InitRandomness(12345);
    RL::CMap map(RL::Size(80, 40));
    RL::CreateDelve(map);

    for (std::size_t y = 0; y < map.getHeight(); ++y) {
        for (std::size_t x = 0; x < map.getWidth(); ++x) {
            if (!map.get(x, y).isPassable()) {
                continue;
            }

            RL::CFOV visible(&map);
            visible.Calculate(RL::Position(x, y), 10);

            std::size_t visible_cells = 0;
            for (std::size_t row = 0; row < map.getHeight(); ++row) {
                for (std::size_t column = 0; column < map.getWidth(); ++column) {
                    visible_cells += visible.get(column, row);
                }
            }

            std::cout << "Visible cells: " << visible_cells << '\n';
            return 0;
        }
    }

    std::cerr << "The dungeon has no passable tiles.\n";
    return 1;
}
```

From the project directory, configure and run the example. The resource
directory flag lets the dependency scanner find Clang's builtin headers.

```sh
xmake config --toolchain=clang --cxflags="-resource-dir=$(clang++ -print-resource-dir)"
xmake build -j 1
xmake run MyGame
```

## C++20 Module Structure

All RoguelikeLib components are exported as C++20 modules with `rl.*` names:

| Module | Purpose | Key Symbols |
| :--- | :--- | :--- |
| `rl.position` | 2D coordinates and dimensions | `RL::Position`, `RL::Size` |
| `rl.directions` | Cardinal and diagonal directions | `RL::Direction`, `RL::EDirection` |
| `rl.tile` | Map cell representations, flags, and glyphs | `RL::CTile`, `RL::STileData` |
| `rl.map` | 2D grid map container and stamping | `RL::CMap` |
| `rl.matrix` | Generic 2D matrix container | `RL::CMatrix<T>` |
| `rl.randomness` | High-performance RNG (Xoshiro256++) | `RL::Random()`, `RL::InitRandomness()`, `RL::RandomBetween()` |
| `rl.fov` | Field of View computation | `RL::CFOV` |
| `rl.pathfinding` | A* pathfinding | `RL::FindPath()` |
| `rl.distancemap` | Multi-source distance maps | `RL::CDistanceMap` |
| `rl.mapgenerators` | Procedural map generators umbrella module | `rl.mapgenerators.*` |
| `rl.maputils` | Road construction, carving, and stitching | `RL::BuildWindingPath()`, `RL::StampTownWithRoads()`, `RL::AddRoadWithBridges()` |
| `rl.scheduler` | Turn-based scheduling and event queues | `RL::CScheduler` |
| `rl.clock` | Day/night cycle, turn clocks, and daily schedules | `RL::CClock`, `RL::CDailySchedule` |
| `rl.calendar` | Custom in-game calendars, annual parts, and dates | `RL::CCalendar`, `RL::SDate`, `RL::Ordinal()` |
| `rl.names` | Markov-chain procedural name generator | `RL::CNameGenerator` |
