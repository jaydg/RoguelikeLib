# Map Viewport & Camera {#rtui_map_viewport}

The `rtui.map` module bridges RoguelikeLib map data structures (`RL::CMap`) with RTUI terminal screen buffers (`RL::CScreen`).

---

## Drawing Maps on Screen (`RL::DrawMap`)

`RL::DrawMap` blits tiles from a `CMap` directly into a rectangular screen viewport:

```cpp
void DrawMap(CScreen& screen,
             const CMap& map,
             const SRect& area,
             Position origin = Position(0, 0));
```

### Features & Performance Optimizations
- **Origin Offset**: Renders map cells starting at `origin` within the map.
- **Pre-Clipping & Fast Striding**: Intersects the source map and destination screen viewport before looping. The inner loop reads tile glyphs and colours from the map without per-cell bounds checks.
- **Clip Safety**: Strictly respects screen clipping regions and leaves cells outside the map or viewport untouched.

---

## Camera Tracking (`RL::CameraOrigin`)

To keep a roving player character or focal point centered within a viewport without displaying ugly blank borders past the map boundary, use `CameraOrigin`:

```cpp
Position CameraOrigin(Size map_size,
                      Size viewport_size,
                      Position focus) noexcept;
```

- Calculates the optimal top-left camera origin `(x, y)` to center `focus` within `viewport_size`.
- Clamps boundaries so that camera viewports smaller than the map never scroll into empty void space beyond map edges.

---

## Screen Coordinate Conversions (`RL::OnScreen`)

Use `OnScreen` to position entity overlays or cursors on the screen:

```cpp
std::optional<Position> OnScreen(const SRect& area,
                                 Position origin,
                                 Position map_pos) noexcept;
```

- Converts map coordinate `map_pos` to screen cell coordinates given the viewport `area` and camera `origin`.
- Returns `std::nullopt` if `map_pos` falls outside the viewport. For mouse clicks, use `ToMap(area, origin, screen_pos)` to convert in the other direction. Both helpers check the viewport rectangle only.

---

## Drawing a Viewport and Player Overlay

```cpp
import rtui.screen;
import rtui.map;
import rl.map;
import rl.position;

void RenderGame(RL::CScreen& screen,
                const RL::CMap& map,
                RL::Position player_pos) {
    // Dedicated 70x30 viewport on screen starting at (2, 2)
    const RL::SRect viewport_rect{RL::Position(2, 2), RL::Size(70, 30)};

    // Compute camera centered on the player
    RL::Position camera = RL::CameraOrigin(map.getSize(), viewport_rect.size, player_pos);

    // Draw visible portion of map
    RL::DrawMap(screen, map, viewport_rect, camera);

    // Draw player avatar if within viewport
    if (auto screen_pos = RL::OnScreen(viewport_rect, camera, player_pos)) {
        screen.Put(screen_pos->x, screen_pos->y, U'@', 0xffff00);
    }
}
```

---

## SDL Pixel Layers, Speech & Map Labels

When using `RL::CSdlConsole` with a custom pixel layer (`SetLayer()`) or
picture callback (`SetPictures()`), you can draw readable text directly over
the pixel scene in the windows' font and dark glow without altering the active
SDL render clip rectangle:

- **Spoken Words (`CSdlConsole::Speech`)**:
  ```cpp
  void Speech(float x, float y, std::string_view markup, const SDL_FRect& within);
  ```
  Draws `markup` while `SetLayer()` is active, wrapped to a narrow column (up
  to 20 cells wide, inset by a 1-cell margin inside `within`). Each line is
  centred horizontally over `(x, y)` in window pixels, with the last line
  placed a quarter row above `y`. Lines are clamped inside `within` and
  shifted down when there is not enough room above `y`.

- **Map Labels (`CSdlConsole::Label`)**:
  ```cpp
  void Label(float x, float y, std::string_view markup, const SDL_FRect& within, bool from = false);
  ```
  Draws a single line of `markup` while `SetLayer()` or `SetPictures()` is
  active, kept within `within`. By default the label is centred on `(x, y)` in
  window pixels; pass `from = true` to start the text at `x` instead (for
  example, legend labels placed beside their marks).
