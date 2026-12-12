# Terminal Lifecycle & Screen Compositing {#rtui_screen_terminal}

RTUI provides robust low-level terminal handling alongside an optimized differential screen compositing engine.

---

## The POSIX Terminal Layer (`RL::CTerminal`)

`RL::CTerminal` manages raw input mode, the alternate screen buffer, mouse tracking, and cursor visibility on POSIX systems:

- **Resource Ownership**: Only one `CTerminal` instance may be active at any time. Both `stdin` and `stdout` must be interactive terminals (isatty).
- **Graceful Restoration**: Automatically restores the user's terminal state, original screen, cursor visibility, and normal mode on destruction, on normal process exit, or when handling `SIGHUP`, `SIGINT`, `SIGQUIT`, or `SIGTERM`.
- **Input Decoding**: `terminal.ReadKey(timeout_ms)` handles Unicode characters, navigation keys, mouse events, terminal resizes (`EKey::Resize`), and input closure (`EKey::Closed`). A timeout yields `EKey::None`.
- **Offline Decoding**: `RL::DecodeKey(buffer, at_end)` returns the decoded key and the number of bytes consumed. Pass `false` if more input can arrive. An incomplete escape sequence then consumes zero bytes.

---

## Differential Screen Compositing (`RL::CScreen`)

`RL::CScreen` maintains a 2D matrix of terminal cells (character, foreground, background, and attributes).

### Differential Frame Updates
Rather than redrawing the whole screen on every frame (which causes flickering and high bandwidth consumption over SSH), `CScreen::Compose` supports differential updates:

```cpp
std::string Compose(bool true_color,
                    const CScreen* previous = nullptr) const;
```

- **Delta Output**: When passing `&previous`, `Compose` emits ANSI escape sequences only for cells that changed since the last frame.
- **No-Op Frames**: If the current and previous screens are identical, `Compose` emits an empty string, keeping CPU and I/O usage minimal.
- **Resize Handling**: If the screen dimensions change between frames, `Compose` automatically triggers a complete screen redraw.
- **Feature Demo Performance**: The interactive feature demo relies on this differential compositing to keep high-frequency mouse wheel scrolling fluid and responsive.

---

## Foreground Colour Markup

`CScreen::Print` changes the foreground colour at a tag such as `<#ff0000>`
or a name registered with `RegisterTag`. A tag applies to the remaining text
until another tag changes it. Write `<<` for a literal less-than sign.

```cpp
screen.RegisterTag("danger", 0xff0000);
screen.Print(x, y, "<danger>Danger! <#c0c0c0>Keep clear.");
```

Use `setBackground(x, y, rgb)` to set a cell's background for true-colour
terminal output. Use `Clear()` to reset the whole screen.
