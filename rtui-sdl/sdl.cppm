//////////////////////////////////////////////////////////////////////////
// SDL console
//
// A console in a window of its own, drawn with SDL3 and SDL3_ttf: the
// grid of cells a terminal shows, each glyph in a TrueType font, keys and
// the mouse read from the window's events as a terminal would report them.
//
// The glyphs come from a list of fonts, the first that has each: a
// monospaced font first, which gives the cells their size, and others for
// what it lacks. A glyph is rendered once, white, and kept as a texture,
// which is tinted with each cell's colour; one wider or taller than a cell
// is scaled down into it.
//////////////////////////////////////////////////////////////////////////

module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

export module rtui.sdl;

export import rtui.console;
import std;

namespace RL
{

// The key a keypad key stands for with NumLock off, as a terminal
// reports it; nothing for the others
std::optional<EKey> KeypadKey(SDL_Keycode code)
{
    switch (code) {
    case SDLK_KP_8:
        return EKey::Up;

    case SDLK_KP_2:
        return EKey::Down;

    case SDLK_KP_4:
        return EKey::Left;

    case SDLK_KP_6:
        return EKey::Right;

    case SDLK_KP_7:
        return EKey::Home;

    case SDLK_KP_1:
        return EKey::End;

    case SDLK_KP_9:
        return EKey::PageUp;

    case SDLK_KP_3:
        return EKey::PageDown;

    case SDLK_KP_5:
        return EKey::Center;

    case SDLK_KP_PERIOD:
        return EKey::Delete;

    default:
        return std::nullopt;
    }
}

// The key of a key that types no text
std::optional<EKey> NamedKey(SDL_Keycode code)
{
    switch (code) {
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        return EKey::Enter;

    case SDLK_ESCAPE:
        return EKey::Escape;

    case SDLK_BACKSPACE:
        return EKey::Backspace;

    case SDLK_DELETE:
        return EKey::Delete;

    case SDLK_UP:
        return EKey::Up;

    case SDLK_DOWN:
        return EKey::Down;

    case SDLK_LEFT:
        return EKey::Left;

    case SDLK_RIGHT:
        return EKey::Right;

    case SDLK_HOME:
        return EKey::Home;

    case SDLK_END:
        return EKey::End;

    case SDLK_PAGEUP:
        return EKey::PageUp;

    case SDLK_PAGEDOWN:
        return EKey::PageDown;

    case SDLK_CLEAR:
        return EKey::Center;

    default:
        return std::nullopt;
    }
}

} // namespace RL

export namespace RL
{

/// A console in a window of its own. There can only be one at a time.
class CSdlConsole final : public CConsole
{
private:
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;

    // The fonts, the first that has a glyph drawing it; and the same in
    // bold, where a bold face was given
    std::vector<TTF_Font*> fonts;
    std::vector<TTF_Font*> bold_fonts;

    // A cell, in pixels
    int cell_width = 0;
    int cell_height = 0;

    // Each glyph rendered white, in regular and bold; null for one no font
    // has
    std::unordered_map<std::uint64_t, SDL_Texture*> glyphs;

    // What is shown, to draw again when the window asks for it
    std::vector<SCell> shown;
    Size shown_size = Size(0, 0);

    std::deque<SKey> pending;
    std::optional<Position> mouse_cell;
    bool closed = false;

    static constexpr std::uint32_t background = 0x000000;

    [[noreturn]] static void Fail(std::string_view what)
    {
        throw std::runtime_error(std::format("{}: {}", what, SDL_GetError()));
    }

    TTF_Font* FontFor(char32_t glyph, bool bold) const
    {
        const std::vector<TTF_Font*>& faces = bold && !bold_fonts.empty() ? bold_fonts : fonts;

        for (TTF_Font* font : faces) {
            if (TTF_FontHasGlyph(font, static_cast<Uint32>(glyph))) {
                return font;
            }
        }

        // A bold face lacking it: the regular faces may have it
        if (&faces != &fonts) {
            return FontFor(glyph, false);
        }

        return nullptr;
    }

    SDL_Texture* Glyph(char32_t glyph, bool bold)
    {
        const std::uint64_t key = (static_cast<std::uint64_t>(glyph) << 1) | (bold ? 1U : 0U);

        if (const auto found = glyphs.find(key); found != glyphs.end()) {
            return found->second;
        }

        SDL_Texture* texture = nullptr;

        if (TTF_Font* font = FontFor(glyph, bold)) {
            if (SDL_Surface* surface = TTF_RenderGlyph_Blended(font, static_cast<Uint32>(glyph), SDL_Color{255, 255, 255, 255})) {
                texture = SDL_CreateTextureFromSurface(renderer, surface);
                SDL_DestroySurface(surface);
            }
        }

        glyphs.emplace(key, texture);
        return texture;
    }

    static void SetDrawColour(SDL_Renderer* target, std::uint32_t rgb)
    {
        SDL_SetRenderDrawColor(target, static_cast<Uint8>(rgb >> 16), static_cast<Uint8>(rgb >> 8), static_cast<Uint8>(rgb),
                               255);
    }

    // Draws the lines of box drawing and the blocks as a terminal does,
    // from edge to edge of the cell, so that they join with those beside
    // them, as the glyphs of a font often do not. False for other glyphs.
    bool DrawBlock(char32_t glyph, const SDL_FRect& cell, std::uint32_t colour)
    {
        enum : unsigned { up = 1, down = 2, left = 4, right = 8 };
        unsigned arms = 0;
        bool double_line = false;
        bool dashed = false;
        int shade = 0;

        switch (glyph) {
        case U'─':
            arms = left | right;
            break;

        case U'│':
            arms = up | down;
            break;

        case U'┌':
            arms = down | right;
            break;

        case U'┐':
            arms = down | left;
            break;

        case U'└':
            arms = up | right;
            break;

        case U'┘':
            arms = up | left;
            break;

        case U'├':
            arms = up | down | right;
            break;

        case U'┤':
            arms = up | down | left;
            break;

        case U'┬':
            arms = down | left | right;
            break;

        case U'┴':
            arms = up | left | right;
            break;

        case U'┼':
            arms = up | down | left | right;
            break;

        case U'═':
            arms = left | right;
            double_line = true;
            break;

        case U'║':
            arms = up | down;
            double_line = true;
            break;

        case U'┄':
            arms = left | right;
            dashed = true;
            break;

        case U'┆':
            arms = up | down;
            dashed = true;
            break;

        case U'█':
            shade = 100;
            break;

        case U'▓':
            shade = 75;
            break;

        case U'▒':
            shade = 50;
            break;

        case U'░':
            shade = 25;
            break;

        default:
            return false;
        }

        if (shade > 0) {
            SetDrawColour(renderer, Blend(background, colour, shade));
            SDL_RenderFillRect(renderer, &cell);
            return true;
        }

        SetDrawColour(renderer, colour);
        const float thickness = std::max(1.0F, std::round(cell.w / 10));
        const float middle_x = cell.x + std::floor((cell.w - thickness) / 2);
        const float middle_y = cell.y + std::floor((cell.h - thickness) / 2);
        const float apart = double_line ? thickness + std::max(1.0F, std::round(cell.w / 10)) : 0;

        // A line along the cell, or two
        const auto line = [&](SDL_FRect rect, bool across) {
            if (!double_line) {
                SDL_RenderFillRect(renderer, &rect);
                return;
            }

            SDL_FRect one = rect;
            SDL_FRect other = rect;
            (across ? one.y : one.x) -= apart;
            (across ? other.y : other.x) += apart;
            SDL_RenderFillRect(renderer, &one);
            SDL_RenderFillRect(renderer, &other);
        };

        if (dashed) {
            // Three dashes, a gap after each
            const bool across = (arms & left) != 0;
            const float length = across ? cell.w : cell.h;
            const float gap = std::max(1.0F, std::round(length / 9));

            for (int dash = 0; dash < 3; ++dash) {
                const float from = std::round(length * static_cast<float>(dash) / 3);
                const float to = std::round(length * static_cast<float>(dash + 1) / 3) - gap;
                line(across ? SDL_FRect{cell.x + from, middle_y, to - from, thickness} :
                     SDL_FRect{middle_x, cell.y + from, thickness, to - from}, across);
            }

            return true;
        }

        if ((arms & left) != 0) {
            line({cell.x, middle_y, middle_x + thickness - cell.x, thickness}, true);
        }

        if ((arms & right) != 0) {
            line({middle_x, middle_y, cell.x + cell.w - middle_x, thickness}, true);
        }

        if ((arms & up) != 0) {
            line({middle_x, cell.y, thickness, middle_y + thickness - cell.y}, false);
        }

        if ((arms & down) != 0) {
            line({middle_x, middle_y, thickness, cell.y + cell.h - middle_y}, false);
        }

        return true;
    }

    void Draw()
    {
        SetDrawColour(renderer, background);
        SDL_RenderClear(renderer);

        for (std::size_t y = 0; y < shown_size.y; ++y) {
            for (std::size_t x = 0; x < shown_size.x; ++x) {
                const SCell& cell = shown[y * shown_size.x + x];
                const SDL_FRect rect{static_cast<float>(x * static_cast<std::size_t>(cell_width)),
                                     static_cast<float>(y * static_cast<std::size_t>(cell_height)),
                                     static_cast<float>(cell_width), static_cast<float>(cell_height)};
                std::uint32_t colour = cell.rgb;

                if (cell.inverse) {
                    SetDrawColour(renderer, colour);
                    SDL_RenderFillRect(renderer, &rect);
                    colour = background;
                }

                if (cell.glyph == U' ' || DrawBlock(cell.glyph, rect, colour)) {
                    continue;
                }

                SDL_Texture* texture = Glyph(cell.glyph, cell.bold);

                if (texture == nullptr) {
                    continue;
                }

                float width = 0;
                float height = 0;
                SDL_GetTextureSize(texture, &width, &height);
                const float scale = std::min({1.0F, rect.w / width, rect.h / height});
                const SDL_FRect target{rect.x + (rect.w - width * scale) / 2, rect.y + (rect.h - height * scale) / 2,
                                       width * scale, height * scale};
                SDL_SetTextureColorMod(texture, static_cast<Uint8>(colour >> 16), static_cast<Uint8>(colour >> 8),
                                       static_cast<Uint8>(colour));
                SDL_RenderTexture(renderer, texture, nullptr, &target);
            }
        }

        SDL_RenderPresent(renderer);
    }

    // The cell under a point of the window
    Position CellAt(float window_x, float window_y) const
    {
        float x = 0;
        float y = 0;
        SDL_RenderCoordinatesFromWindow(renderer, window_x, window_y, &x, &y);
        return Position(static_cast<std::size_t>(std::max(0.0F, x) / static_cast<float>(cell_width)),
                        static_cast<std::size_t>(std::max(0.0F, y) / static_cast<float>(cell_height)));
    }

    static SMouse Mouse(EMouseAction action, EMouseButton button, Position cell)
    {
        const SDL_Keymod mods = SDL_GetModState();
        return SMouse{action, button, cell, (mods & SDL_KMOD_SHIFT) != 0, (mods & SDL_KMOD_ALT) != 0,
                      (mods & SDL_KMOD_CTRL) != 0};
    }

    static EMouseButton Button(Uint8 button)
    {
        switch (button) {
        case SDL_BUTTON_LEFT:
            return EMouseButton::Left;

        case SDL_BUTTON_MIDDLE:
            return EMouseButton::Middle;

        case SDL_BUTTON_RIGHT:
            return EMouseButton::Right;

        default:
            return EMouseButton::None;
        }
    }

    static EMouseButton HeldButton(SDL_MouseButtonFlags state)
    {
        if ((state & SDL_BUTTON_LMASK) != 0) {
            return EMouseButton::Left;
        }

        if ((state & SDL_BUTTON_MMASK) != 0) {
            return EMouseButton::Middle;
        }

        if ((state & SDL_BUTTON_RMASK) != 0) {
            return EMouseButton::Right;
        }

        return EMouseButton::None;
    }

    // Alt, but not AltGr, which types characters of its own
    static bool AltHeld(SDL_Keymod mods)
    {
        return (mods & SDL_KMOD_ALT) != 0 && (mods & SDL_KMOD_MODE) == 0;
    }

    static bool CtrlHeld(SDL_Keymod mods)
    {
        return (mods & SDL_KMOD_CTRL) != 0 && (mods & SDL_KMOD_MODE) == 0;
    }

    // The keys an event stands for, queued
    void Take(const SDL_Event& event)
    {
        switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            closed = true;
            break;

        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            pending.push_back({EKey::Resize});
            break;

        case SDL_EVENT_WINDOW_EXPOSED:
            Draw();
            break;

        case SDL_EVENT_KEY_DOWN: {
            const SDL_Keycode code = event.key.key;
            const SDL_Keymod mods = event.key.mod;
            const bool alt = AltHeld(mods);

            // Keypad keys with NumLock on type their digits as text
            if ((mods & SDL_KMOD_NUM) == 0) {
                if (const auto key = KeypadKey(code)) {
                    pending.push_back({.type = *key, .alt = alt});
                    break;
                }
            }

            if (const auto key = NamedKey(code)) {
                pending.push_back({.type = *key, .alt = alt});
            } else if (code == SDLK_TAB) {
                pending.push_back({.type = EKey::Char, .ch = U'\t', .alt = alt});
            } else if (CtrlHeld(mods) && code >= SDLK_A && code <= SDLK_Z) {
                // Control codes, as a terminal sends them
                pending.push_back({.type = EKey::Char, .ch = static_cast<char32_t>(code - SDLK_A + 1), .alt = alt});
            } else if (alt && code >= 0x20 && code < 0x7F) {
                // Text typed with Alt held does not come as text
                char32_t ch = static_cast<char32_t>(code);

                if ((mods & SDL_KMOD_SHIFT) != 0 && ch >= U'a' && ch <= U'z') {
                    ch = ch - U'a' + U'A';
                }

                pending.push_back({.type = EKey::Char, .ch = ch, .alt = true});
            }

            break;
        }

        case SDL_EVENT_TEXT_INPUT: {
            const SDL_Keymod mods = SDL_GetModState();

            if (AltHeld(mods) || CtrlHeld(mods)) {
                break;
            }

            const std::string_view text = event.text.text;

            for (std::size_t at = 0; at < text.size();) {
                const SDecodedKey decoded = DecodeKey(text.substr(at), true);

                if (decoded.length == 0) {
                    break;
                }

                if (decoded.key.type == EKey::Char) {
                    pending.push_back(decoded.key);
                }

                at += decoded.length;
            }

            break;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            const EMouseButton button = Button(event.button.button);

            if (button != EMouseButton::None) {
                const Position cell = CellAt(event.button.x, event.button.y);
                mouse_cell = cell;
                pending.push_back({.type = EKey::Mouse,
                                   .mouse = Mouse(event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? EMouseAction::Press : EMouseAction::Release,
                                                  button, cell)});
            }

            break;
        }

        case SDL_EVENT_MOUSE_MOTION: {
            const Position cell = CellAt(event.motion.x, event.motion.y);

            // Only into another cell, as a terminal reports it
            if (mouse_cell == cell) {
                break;
            }

            mouse_cell = cell;
            const EMouseButton held = HeldButton(event.motion.state);
            pending.push_back({.type = EKey::Mouse,
                               .mouse = Mouse(held == EMouseButton::None ? EMouseAction::Move : EMouseAction::Drag, held, cell)});
            break;
        }

        case SDL_EVENT_MOUSE_WHEEL: {
            if (event.wheel.y == 0) {
                break;
            }

            const bool up = (event.wheel.y > 0) != (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
            pending.push_back({.type = EKey::Mouse,
                               .mouse = Mouse(up ? EMouseAction::ScrollUp : EMouseAction::ScrollDown, EMouseButton::None,
                                              CellAt(event.wheel.mouse_x, event.wheel.mouse_y))});
            break;
        }

        default:
            break;
        }
    }

public:
    /// Opens a window of `columns` by `rows` cells, titled `title`. Of
    /// `font_files`, those that open serve in that order, the first giving
    /// the cells their size; of `bold_font_files` likewise for bold text,
    /// which without them is drawn in the regular faces. `points` is the
    /// size of the font, scaled by the display's density of pixels.
    CSdlConsole(std::string_view title, Size columns_rows, std::span<const std::filesystem::path> font_files,
                std::span<const std::filesystem::path> bold_font_files, float points)
    {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            Fail("starting SDL");
        }

        if (!TTF_Init()) {
            SDL_Quit();
            Fail("starting SDL_ttf");
        }

        try {
            const std::string name(title);

            if (!SDL_CreateWindowAndRenderer(name.c_str(), 800, 600, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN,
                                             &window, &renderer)) {
                Fail("opening a window");
            }

            const float density = std::max(1.0F, SDL_GetWindowPixelDensity(window));
            const auto open = [&](std::span<const std::filesystem::path> files, std::vector<TTF_Font*>& into) {
                for (const std::filesystem::path& file : files) {
                    if (TTF_Font* font = TTF_OpenFont(file.string().c_str(), points * density)) {
                        into.push_back(font);
                    }
                }
            };
            open(font_files, fonts);
            open(bold_font_files, bold_fonts);

            if (fonts.empty()) {
                throw std::runtime_error("none of the fonts for the window could be opened");
            }

            int advance = 0;

            if (!TTF_GetGlyphMetrics(fonts.front(), 'M', nullptr, nullptr, nullptr, nullptr, &advance) || advance <= 0) {
                Fail("measuring the font");
            }

            cell_width = advance;
            cell_height = std::max(1, TTF_GetFontHeight(fonts.front()));

            SDL_SetWindowSize(window, static_cast<int>(static_cast<float>(columns_rows.x * static_cast<std::size_t>(cell_width)) / density),
                              static_cast<int>(static_cast<float>(columns_rows.y * static_cast<std::size_t>(cell_height)) / density));
            SDL_ShowWindow(window);

            if (!SDL_StartTextInput(window)) {
                Fail("reading text from the window");
            }
        } catch (...) {
            Close();
            throw;
        }
    }

    CSdlConsole(const CSdlConsole&) = delete;
    CSdlConsole& operator=(const CSdlConsole&) = delete;

    ~CSdlConsole() override
    {
        Close();
    }

private:
    void Close() noexcept
    {
        for (SDL_Texture* texture : glyphs | std::views::values) {
            if (texture != nullptr) {
                SDL_DestroyTexture(texture);
            }
        }

        glyphs.clear();

        for (TTF_Font* font : fonts) {
            TTF_CloseFont(font);
        }

        for (TTF_Font* font : bold_fonts) {
            TTF_CloseFont(font);
        }

        fonts.clear();
        bold_fonts.clear();

        if (renderer != nullptr) {
            SDL_DestroyRenderer(renderer);
            renderer = nullptr;
        }

        if (window != nullptr) {
            SDL_DestroyWindow(window);
            window = nullptr;
        }

        TTF_Quit();
        SDL_Quit();
    }

public:
    SKey ReadKey(int timeout_ms = -1) override
    {

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(timeout_ms, 0));

        for (;;) {
            SDL_Event event;

            while (pending.empty() && !closed && SDL_PollEvent(&event)) {
                Take(event);
            }

            if (!pending.empty()) {
                const SKey key = pending.front();
                pending.pop_front();
                return key;
            }

            if (closed) {
                return {EKey::Closed};
            }

            int wait = -1;

            if (timeout_ms >= 0) {
                const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());

                if (left.count() <= 0) {
                    return {EKey::None};
                }

                wait = static_cast<int>(left.count());
            }

            if (SDL_WaitEventTimeout(&event, wait)) {
                Take(event);
            }
        }
    }

    [[nodiscard]] Size getSize() const override
    {
        int width = 0;
        int height = 0;
        SDL_GetCurrentRenderOutputSize(renderer, &width, &height);
        return Size(static_cast<std::size_t>(std::max(1, width / cell_width)),
                    static_cast<std::size_t>(std::max(1, height / cell_height)));
    }

    void Show(const CScreen& screen) override
    {
        const std::span<const SCell> cells = screen.getCells();
        shown.assign(cells.begin(), cells.end());
        shown_size = screen.getSize();
        Draw();
    }

    // The whole screen is drawn every time
    void Invalidate() override {}
};

} // namespace RL
