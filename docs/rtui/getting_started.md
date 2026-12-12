# Getting Started with RTUI {#rtui_getting_started}

**RTUI (Roguelike Terminal UI)** is a standalone C++20 terminal user interface toolkit designed for roguelikes, games, and rich interactive console tools.

@note RTUI is an independent library located in the `rtui/` directory. It uses POSIX terminal APIs for raw input, mouse reporting, alternate screen buffers, and provides diff-based screen compositing, a docking window manager, and widgets.

<hr/>

## Build Requirements

Install Xmake and a C++ compiler and standard library that support named
modules and `import std`. Xmake's language setting is `c++20`, but the
toolchain still needs to provide the standard library module. On Linux,
the examples below were tested with Xmake 3.0.9, Clang 23, and libstdc++ 16.
Install `clang-scan-deps` from the same Clang release. Run the native
terminal example with interactive standard input and output.

## Create and Run a Project

Create a project directory with an `xmake.lua` file and a `src/main.cpp`.
Replace the path in `includes` with the path to your RoguelikeLib checkout.

```lua
includes("path/to/RoguelikeLib/roguelikelib")
includes("path/to/RoguelikeLib/rtui")

target("MyTerminalApp")
    set_kind("binary")
    set_languages("c++20")
    add_deps("RTUI")
    add_files("src/main.cpp")
```

---

### Display a Greeting

Save this program as `src/main.cpp`. It displays a greeting and waits
for a keypress.

```cpp
import rtui.terminal;
import rtui.screen;

int main() {
    RL::CTerminal terminal;
    RL::CScreen screen(terminal.getSize());
    screen.Print(0, 0, "Hello from RTUI! Press any key to quit.");
    terminal.Write(screen.Compose(true));
    terminal.ReadKey();
}
```

From the project directory, configure and run the example. The resource
directory flag lets the dependency scanner find Clang's builtin headers.

```sh
xmake config --toolchain=clang --cxflags="-resource-dir=$(clang++ -print-resource-dir)"
xmake build -j 1
xmake run MyTerminalApp
```

## C++20 Module Structure

RTUI components are exported as C++20 modules under the `rtui.*` hierarchy:

| Module | Purpose | Key Symbols |
| :--- | :--- | :--- |
| `rtui.terminal` | POSIX terminal lifecycle and raw input | `RL::CTerminal`, `RL::SKey` |
| `rtui.screen` | Screen buffer and diff-based compositing | `RL::CScreen` |
| `rtui.windows` | Docking window manager and window base | `RL::CWindowManager`, `RL::CWindow`, `RL::EWindowOptions` |
| `rtui.list` | Interactive selectable list window widget | `RL::CListWindow` |
| `rtui.input` | Interactive text entry window widget | `RL::CInputWindow` |
| `rtui.map` | Map viewport drawing and camera math | `RL::DrawMap()`, `RL::CameraOrigin()`, `RL::OnScreen()` |
| `rtui.mouse` | Mouse tracking and coordinate decoders | `RL::SMouse` |
| `rtui.utf8` | UTF-8 encoding and decoding helpers | `RL::EncodeUTF8()`, `RL::DecodeUTF8()` |
| `stc` | Terminal true-color and ANSI styles | Color escape helpers in `rtui/extern` |
