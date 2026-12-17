# Window Manager & Docking {#rtui_windows_docking}

The `rtui.windows` module provides a flexible window manager (`RL::CWindowManager`) supporting floating windows, edge docking, tabbed window groups, custom scrollbars, and event routing.

---

## Window Manager Basics

```cpp
import rtui.windows;

RL::CWindow window("Inventory", {RL::Position(5, 5), RL::Size(40, 20)});
RL::CWindowManager windows;
windows.Open(window);
```

The caller owns each window. Keep it alive while it is open and call
`windows.Close(window)` before destroying it if the manager is still in use.

### Window Options (`RL::EWindowOptions`)
Window behavior can be restricted using bitwise flags:

| Flag | Meaning |
| :--- | :--- |
| `EWindowOptions::NoResize` | Disables border resizing drags and title double-click maximisation. |
| `EWindowOptions::NoMove` | Window position cannot be moved by dragging. |
| `EWindowOptions::NoClose` | Hides the close button and disables closing gestures. |
| `EWindowOptions::NoUndock` | Disallows dragging a docked tab out of its docking group. |

```cpp
RL::CWindow win(
    "Map Legend",
    {RL::Position(0, 0), RL::Size(30, 15)},
    RL::EWindowOptions::NoResize | RL::EWindowOptions::NoClose
);
```

---

## Docking & Tab Groups

Windows can be docked against screen edges with `windows.Dock(window, RL::EDock::Left, width)`, for example.
Use `windows.Tab(window, other)` to group windows docked to the same edge:

- **Tab Selection**: Clicking on a tab title focuses that window and activates its view.
- **Docking Policies**: 
  - `windows.setAllowTabUndocking(false)` prevents users from dragging a docked tab's title out of its group.
  - `windows.setAllowTabClosing(false)` hides close buttons on tab-grouped windows.
- **Resizing**: Floating windows can use corner resize grips. Docked windows resize via their borders. Docked windows can shrink across their dock edge while preserving the tab group.
- **Attached Windows**: `windows.Attach(window, host, side, size)` places `window` beside `host` on the requested `EDock` side (falling back to the opposite side if there is no room), aligned to `host`'s top or left edge. The attached window keeps its requested `size` (clamped to the screen and shifted along the shared edge so it stays on-screen), is shown only while both windows are open, and raises `host` when clicked. Call `windows.Detach(window)` to make it float independently again.

---

## Event Routing & Focus

- **Focus Management**: The currently active window is given by `windows.getFocused()`. Clicking, opening, or raising a window focuses it. If a focused window closes, focus automatically falls back to the next topmost window. Programmatic focus is set via `windows.Focus(window)`.
- **Keyboard Handling**: Windows receive input by overriding `CWindow::HandleKey(const SKey&)`. From your main event loop, call `windows.HandleKey(key)`. If `HandleKey` returns `false`, the event was unhandled, allowing global application shortcuts.

### Running a Text Prompt

This example uses the Xmake project from [Getting Started with RTUI](getting_started.md).
Replace its `src/main.cpp` with the program below.

```cpp
import rtui.console;
import rtui.input;
import std;

std::optional<std::string> AskName() {
    RL::CTerminalConsole console(/* true_color */ true, /* report_hover */ false);
    RL::CScreen screen;
    RL::CInputWindow prompt("Character Name", {RL::Position(1, 1), RL::Size(36, 5)});
    prompt.setPrompt("Name: ");

    RL::CWindowManager windows;
    windows.Open(prompt);

    while (windows.IsOpen(prompt)) {
        const RL::Size size = console.getSize();
        screen.Resize(size);
        screen.Clear();
        windows.Layout({RL::Position(0, 0), size});
        windows.Draw(screen);
        console.Show(screen);

        const RL::SKey key = console.ReadKey();
        switch (key.type) {
        case RL::EKey::Closed:
            windows.Close(prompt);
            break;
        case RL::EKey::Resize:
            console.Invalidate();
            break;
        case RL::EKey::Mouse:
            windows.HandleMouse(key.mouse);
            break;
        default:
            windows.HandleKey(key);
            break;
        }

        if (auto name = prompt.TakeEntered()) {
            windows.Close(prompt);
            return name;
        }

        if (prompt.TakeCancelled()) {
            windows.Close(prompt);
        }
    }

    return std::nullopt;
}

int main() {
    if (const auto name = AskName()) {
        std::cout << "Character name: " << *name << '\n';
    }
}
```

The manager lays out the windows before drawing, so mouse events use the same
geometry as the displayed frame. A resize triggers layout on the next
iteration. `CTerminalConsole` tracks the displayed cells so subsequent frames
can send only changes. `AskName` restores the terminal before `main` prints
the result.

---

## Proportional Scrollbars & Dragging

Windows can opt into scrollbar indicators and interactive mouse scrolling:

1. **Reporting Scroll State**: Override `getScrollInfo()` to return `SScrollInfo{content, viewport, offset}` in cell units. The manager automatically draws proportional indicators on the right and bottom borders when that axis overflows.
2. **Enabling Interactive Dragging**:
   - Override `supportsScrollDragging()` to return `true`.
   - Override `setScrollOffset(Position)` to apply the requested origin.
3. **Mouse Interaction**:
   - Dragging the thumb scrolls smoothly along the axis.
   - Clicking on the track pages towards that position.
   - Scrollbar tracks take precedence over border resizing, while corner resize grips remain accessible.

---

## Captions & Clickable Table Rows

### Frameless Captions (`RL::CPainter::Caption`)

Use `CPainter::Caption(const SRect& box, const SContent& content)` to lay
`SContent` over whatever is already drawn without a frame or background panel
(such as a message over a map):

- **Cell Painter (`RL::CCellPainter`)**: Clears the rows covered by `box`, clips
  to `box`, and paints the content in cells.
- **SDL Pixel Painter (`RL::CSdlConsole::WindowPainter()`)**: Renders each run
  of text in the windows' font over a blurred dark glow reaching a fifth of a
  row (at least 2 pixels) beyond the letters on every side so text stays
  readable over any underlying scene.

### Pictures (`RL::SPicture`)

In `rtui.content`, `RL::SPicture{name, framed}` reserves space for a named
picture drawn by `RL::CSdlConsole::SetPictures()`. When `framed` is `true`,
the picture fills the entire window within its frame rather than only the
remaining content area, and the frame is drawn over it again so the frame clips
the picture.

### Clickable Table Rows (`RL::STable::links`)

In `rtui.content`, `RL::STable` accepts an optional `links` vector
(`std::vector<std::optional<std::string>>`) parallel to `rows`:

- Entry `links[i]` sets the link identifier reported when row `i` is clicked.
- Rows with `std::nullopt` or past the end of `links` are not clickable.
- Both `RL::PaintCells()` and `RL::CSdlConsole` record an `RL::SHit` covering
  the entire area where the row was drawn, including wrapped lines in the last
  column. When `PaintCells()` renders a table with `links`, it lays out the
  table row by row using the full table's column widths so each row's hit
  rectangle is recorded accurately.
