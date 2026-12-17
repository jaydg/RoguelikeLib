# Getting Started with RTUI {#rtui_getting_started}

**RTUI (Roguelike Terminal UI)** provides screen compositing, docking,
and widgets for character-cell interfaces. It depends on RoguelikeLib for
geometry and maps. The native terminal backend uses POSIX terminal APIs.
The optional SDL3 backend renders the same UI in a graphical window.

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
| `rtui.console` | Common console interface and terminal backend | `RL::CConsole`, `RL::CTerminalConsole` |
| `rtui.sdl` | Optional SDL3 backend | `RL::CSdlConsole` |
| `rtui.terminal` | POSIX terminal lifecycle and raw input | `RL::CTerminal`, `RL::SKey` |
| `rtui.screen` | Screen buffer and diff-based compositing | `RL::CScreen` |
| `rtui.windows` | Docking window manager and window base | `RL::CWindowManager`, `RL::CWindow`, `RL::EWindowOptions` |
| `rtui.content` | Structured window content and hit areas | `RL::SContent`, `RL::STable`, `RL::SParagraph`, `RL::SFlow`, `RL::SHit` |
| `rtui.list` | Interactive selectable list window widget | `RL::CListWindow` |
| `rtui.input` | Interactive text entry window widget | `RL::CInputWindow` |
| `rtui.map` | Map viewport drawing and camera math | `RL::DrawMap()`, `RL::CameraOrigin()`, `RL::OnScreen()` |
| `rtui.mouse` | Mouse tracking and coordinate decoders | `RL::SMouse` |
| `rtui.utf8` | UTF-8 encoding and decoding helpers | `RL::EncodeUTF8()`, `RL::DecodeUTF8()` |
| `stc` | Terminal true-color and ANSI styles | Color escape helpers in `rtui/extern` |

## SDL3 Backend

RTUI-SDL requires SDL3, SDL3_ttf, and a regular font file supplied by the
application. For the project above, include `rtui-sdl` before the target
declaration and change its dependency to `add_deps("RTUI-SDL")`. That
target pulls in RTUI and RoguelikeLib transitively.

```lua
add_requires("libsdl3", "libsdl3_ttf")
includes("path/to/RoguelikeLib/rtui-sdl")
```

To use installed development packages on Linux, first check that
`pkg-config --modversion sdl3 sdl3-ttf` finds both libraries. Replace the
`add_requires` line above with the two declarations below. The aliases
match the package names used by `RTUI-SDL`.

```lua
add_requires("pkgconfig::sdl3", { alias = "libsdl3" })
add_requires("pkgconfig::sdl3-ttf", { alias = "libsdl3_ttf" })
```

### Run the Text Prompt in an SDL Window

Start from [Running a Text Prompt](windows_docking.md) in the window manager
guide. Add `import rtui.sdl;`, give `AskName` a
`const std::filesystem::path& font_path` parameter, and replace the terminal
console construction with the following code.

```cpp
const std::array fonts{font_path};
RL::SWindowArt art;
art.fonts = {font_path};
RL::CSdlConsole console("Character Name", RL::Size(60, 20),
                        fonts, {}, 16.0f, std::move(art));
```

The regular font list supplies glyphs for the cell grid. Use a monospaced
font first to set the cell size. The `16.0f` argument sets the point size. The empty list `{}` supplies
no bold font files. The first
readable font in `art.fonts` enables the optional pixel painter.

In the frame loop, replace `windows.Draw(screen)` with the block below.
Call `console.Show(screen)` after it as before. If no window font loads,
the manager can draw into the cell grid using the regular font.

```cpp
if (auto* painter = console.WindowPainter()) {
    windows.Draw(*painter);
} else {
    windows.Draw(screen);
}
```

Pass a font path from `main`, for example by accepting it on the command line.

```cpp
int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Pass the path to a monospaced font file.\n";
        return 2;
    }
    if (const auto name = AskName(argv[1])) {
        std::cout << "Character name: " << *name << '\n';
    }
}
```

Build with the same Xmake commands as the terminal project. Run the program
with `xmake run MyTerminalApp /path/to/monospace.ttf`.

When polling input, `CSdlConsole::ReadKey()` drains pending SDL events and
coalesces consecutive mouse moves or drags with the same button into the latest
position while keeping button presses and key events in order.
