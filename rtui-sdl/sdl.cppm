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
//
// The windows it draws itself, over the grid, if it is given a font for
// them (WindowPainter()): their frames of painted images, their content in
// that font, of any width, a row of text as high as a cell, so that rows,
// scrolling and clicks are as in cells. The map under a window shows
// through it, dimmed. What it is asked to draw it keeps, and draws once the
// grid is drawn; the whole frame goes to a texture first, to show again
// whenever the window asks for it.
//////////////////////////////////////////////////////////////////////////

module;

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

export module rtui.sdl;

export import rtui.console;
import rtui.utf8;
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

/// The look of a window's frame: an image of all of it, its middle
/// transparent, and where its corners end in it (left, top, right, bottom,
/// in its pixels); how much smaller or larger it is drawn. Strips of its
/// plain edges, repeated along them (top, right, bottom, left), where they
/// are given, else the image's own edges stretched; an ornament laid over
/// the middle of its top edge; and a plate its title is laid on, whose
/// ends are kept as it grows with the title. Where the frame begins in its
/// image, on each side (left, top, right, bottom, in its pixels), if not at
/// its edges: an image with room above its frame for a plate or ornament in
/// the middle has it beside the corners too, which are cut from below it,
/// so that they meet the edges.
struct SFrameArt {
    std::filesystem::path image;
    std::array<float, 4> corners{};
    float scale = 0.5F;
    std::array<std::filesystem::path, 4> edges{};
    std::filesystem::path ornament;
    std::filesystem::path plate;
    float plate_ends = 0;
    std::array<float, 4> inset{};
};

/// An image drawn larger or smaller as needed, keeping its ends, of so
/// many of its pixels, along its longer side.
struct SPieceArt {
    std::filesystem::path image;
    float ends = 0;
};

/// How a console draws windows itself: their font, as a list, the first
/// that has a glyph drawing it, and in bold; its size in points (0, as high
/// as a row of the grid); the frames, by the styles windows name, the
/// first for those that name none of them; the pieces of every window; and
/// how the map shows under a window, as its ground: how bright, of its
/// own brightness, and how much of its colour is muted to grey.
struct SWindowArt {
    std::vector<std::filesystem::path> fonts;
    std::vector<std::filesystem::path> bold_fonts;
    float points = 0;
    std::vector<std::pair<std::string, SFrameArt>> frames;
    std::filesystem::path close;
    std::filesystem::path grip;
    SPieceArt tab_shown;
    SPieceArt tab_behind;
    SPieceArt scroll_track;
    SPieceArt scroll_thumb;
    SPieceArt selection;
    SPieceArt input;
    SPieceArt divider;
    SPieceArt tooltip;
    float pieces_scale = 0.5F;
    float ground = 0.25F;
    float muted = 0.6F;
};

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

    // Content laid out only to know where its parts go, nothing drawn
    bool measuring = false;

    // Each glyph rendered white, in regular and bold; null for one no font
    // has
    std::unordered_map<std::uint64_t, SDL_Texture*> glyphs;

    // What is shown, to draw again when the window asks for it
    std::vector<SCell> shown;
    Size shown_size = Size(0, 0);

    // The screen shown last, for its colours of markup; and the frame
    // drawn of it, with the windows over it, until it is shown
    CScreen last;
    SDL_Texture* canvas = nullptr;
    bool unshown = false;

    // The grounds of the cells, a pixel a cell, drawn stretched and
    // smoothed under the glyphs, so that light lying on the ground fades
    // from cell to cell; none while no cell has a ground
    SDL_Texture* grounds = nullptr;
    Size grounds_size = Size(0, 0);
    bool grounded = false;
    std::vector<std::uint32_t> ground_pixels;

    // The windows' font, and the art of their frames and pieces, by file
    SWindowArt art;
    TTF_Font* ui = nullptr;
    TTF_Font* ui_bold = nullptr;
    // the same set in italics, for markup that asks for them
    TTF_Font* ui_italic = nullptr;
    TTF_Font* ui_bold_italic = nullptr;
    std::vector<TTF_Font*> ui_fallbacks;
    std::map<std::filesystem::path, SDL_Texture*> images;

    // Runs of text rendered white, in regular and bold, by their text
    std::unordered_map<std::string, SDL_Texture*> runs;

    // The glows about runs of text, by the same keys (Glow()); and whether
    // text is laid with them now, a caption over what is drawn
    std::unordered_map<std::string, SDL_Texture*> glows;
    bool glowing = false;

    // The title drawn last (Title()): its letters, white, and the glow about
    // them, kept while it stays the same, at a size of its own
    struct STitle {
        std::string text;
        float points = 0;
        int reach = 0;
        SDL_Texture* letters = nullptr;
        SDL_Texture* glow = nullptr;
    };
    STitle titled;

    // A layer the program draws itself, under an area of cells, in place
    // of their glyphs: a map drawn in pictures rather than in characters
    std::optional<SRect> layer_cells;
    std::function<void(SDL_Renderer*, const SDL_FRect&)> layer;

    // What draws the pictures of windows' content, by their names
    std::function<void(SDL_Renderer*, std::string_view, const SDL_FRect&)> pictures;
    // Within the frame of the window whose content is being laid, for a
    // framed picture (SPicture::framed)
    std::optional<SDL_FRect> framing;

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

    // The grid of cells, onto what is drawn on now
    // A cell of the grid, in a colour of its own (its ground is drawn with
    // the others, see DrawGrounds())
    void DrawCell(std::size_t x, std::size_t y, const SCell& cell, std::uint32_t colour)
    {
        const SDL_FRect rect{static_cast<float>(x * static_cast<std::size_t>(cell_width)),
                             static_cast<float>(y * static_cast<std::size_t>(cell_height)),
                             static_cast<float>(cell_width), static_cast<float>(cell_height)};

        if (cell.inverse) {
            SetDrawColour(renderer, colour);
            SDL_RenderFillRect(renderer, &rect);
            colour = background;
        }

        if (cell.glyph == U' ' || DrawBlock(cell.glyph, rect, colour)) {
            return;
        }

        SDL_Texture* texture = Glyph(cell.glyph, cell.bold);

        if (texture == nullptr) {
            return;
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

    // The cells' grounds into their texture, if any cell has one
    void TakeGrounds()
    {
        ground_pixels.assign(shown.size(), 0);
        grounded = false;

        for (std::size_t index = 0; index < shown.size(); ++index) {
            if (shown[index].background != 0 && !shown[index].inverse) {
                ground_pixels[index] = shown[index].background;
                grounded = true;
            }
        }

        if (!grounded || shown_size.x == 0 || shown_size.y == 0) {
            return;
        }

        if (grounds != nullptr && grounds_size != shown_size) {
            SDL_DestroyTexture(grounds);
            grounds = nullptr;
        }

        if (grounds == nullptr) {
            grounds = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING,
                                        static_cast<int>(shown_size.x), static_cast<int>(shown_size.y));
            grounds_size = shown_size;

            if (grounds == nullptr) {
                grounded = false;
                return;
            }

            SDL_SetTextureScaleMode(grounds, SDL_SCALEMODE_LINEAR);
            SDL_SetTextureBlendMode(grounds, SDL_BLENDMODE_ADD);
        }

        SDL_UpdateTexture(grounds, nullptr, ground_pixels.data(), static_cast<int>(shown_size.x * sizeof(std::uint32_t)));
    }

    // The grounds of cells, smoothed from cell to cell, as bright as given
    void DrawGrounds(const SRect& cells, float brightness)
    {
        if (!grounded || grounds == nullptr) {
            return;
        }

        const SDL_FRect from{static_cast<float>(cells.corner.x), static_cast<float>(cells.corner.y),
                             static_cast<float>(cells.size.x), static_cast<float>(cells.size.y)};
        const SDL_FRect to = Px(cells);
        const auto mod = static_cast<Uint8>(std::clamp(brightness, 0.0F, 1.0F) * 255);
        SDL_SetTextureColorMod(grounds, mod, mod, mod);
        SDL_RenderTexture(renderer, grounds, &from, &to);
    }

    // Whether a cell is under the layer, and so drawn by it, not as a glyph
    [[nodiscard]] bool Layered(std::size_t x, std::size_t y) const
    {
        return layer && layer_cells && layer_cells->Contains(Position(x, y));
    }

    // The layer, clipped to its cells, over a ground of the background
    void DrawLayer()
    {
        if (!layer || !layer_cells) {
            return;
        }

        const SDL_FRect area = Px(*layer_cells);
        const SDL_Rect clip{static_cast<int>(area.x), static_cast<int>(area.y), static_cast<int>(area.w), static_cast<int>(area.h)};
        Fill(area, background, 255);
        SDL_SetRenderClipRect(renderer, &clip);
        layer(renderer, area);
        SDL_SetRenderClipRect(renderer, nullptr);
    }

    void DrawGrid()
    {
        SetDrawColour(renderer, background);
        SDL_RenderClear(renderer);
        TakeGrounds();
        DrawGrounds({Position(0, 0), shown_size}, 1.0F);
        DrawLayer();

        for (std::size_t y = 0; y < shown_size.y; ++y) {
            for (std::size_t x = 0; x < shown_size.x; ++x) {
                if (Layered(x, y)) {
                    continue;
                }

                const SCell& cell = shown[y * shown_size.x + x];
                DrawCell(x, y, cell, cell.rgb);
            }
        }
    }

    // A colour as it shows under a window: its hue muted towards its grey,
    // as much as the windows' art says, and as bright as it says
    [[nodiscard]] std::uint32_t Beneath(std::uint32_t rgb) const
    {
        const float r = static_cast<float>((rgb >> 16) & 0xFF);
        const float g = static_cast<float>((rgb >> 8) & 0xFF);
        const float b = static_cast<float>(rgb & 0xFF);
        const float grey = 0.299F * r + 0.587F * g + 0.114F * b;
        const float muted = std::clamp(art.muted, 0.0F, 1.0F);
        const float bright = std::clamp(art.ground, 0.0F, 1.0F);
        const auto channel = [&](float value) {
            return static_cast<std::uint32_t>(std::clamp((value + (grey - value) * muted) * bright, 0.0F, 255.0F));
        };
        return (channel(r) << 16) | (channel(g) << 8) | channel(b);
    }

    // A window's ground, over cells of the grid: what is under it there,
    // dimmed and muted, the windows under it hidden
    void DrawGround(const SRect& cells)
    {
        const SDL_FRect rect = Px(cells);
        Fill(rect, background, 255);
        DrawGrounds(cells.Intersection({Position(0, 0), shown_size}), art.ground);

        for (std::size_t y = cells.corner.y; y < cells.Bottom() && y < shown_size.y; ++y) {
            for (std::size_t x = cells.corner.x; x < cells.Right() && x < shown_size.x; ++x) {
                if (Layered(x, y)) {
                    continue;
                }

                const SCell& cell = shown[y * shown_size.x + x];
                DrawCell(x, y, cell, Beneath(cell.rgb));
            }
        }
    }

    // The frame drawn last, shown
    void Present()
    {
        SDL_SetRenderTarget(renderer, nullptr);
        SetDrawColour(renderer, background);
        SDL_RenderClear(renderer);

        if (canvas != nullptr) {
            SDL_RenderTexture(renderer, canvas, nullptr, nullptr);
        }

        SDL_RenderPresent(renderer);
        unshown = false;
    }

    // ---- Drawing in pixels ---------------------------------------------

    // An image, loaded once; none if it cannot be
    SDL_Texture* Image(const std::filesystem::path& file)
    {
        if (file.empty()) {
            return nullptr;
        }

        if (const auto found = images.find(file); found != images.end()) {
            return found->second;
        }

        SDL_Texture* texture = nullptr;

        if (SDL_Surface* surface = SDL_LoadPNG(file.string().c_str())) {
            texture = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_DestroySurface(surface);
        }

        images.emplace(file, texture);
        return texture;
    }

    [[nodiscard]] static SDL_FPoint SizeOf(SDL_Texture* texture)
    {
        float width = 0;
        float height = 0;
        SDL_GetTextureSize(texture, &width, &height);
        return {width, height};
    }

    // A rectangle of cells, in pixels
    [[nodiscard]] SDL_FRect Px(const SRect& rect) const
    {
        return {static_cast<float>(rect.corner.x * static_cast<std::size_t>(cell_width)),
                static_cast<float>(rect.corner.y * static_cast<std::size_t>(cell_height)),
                static_cast<float>(rect.size.x * static_cast<std::size_t>(cell_width)),
                static_cast<float>(rect.size.y * static_cast<std::size_t>(cell_height))};
    }

    // The cells a rectangle of pixels lies on
    [[nodiscard]] SRect Cells(const SDL_FRect& rect) const
    {
        const auto x = static_cast<std::size_t>(std::max(0.0F, rect.x) / static_cast<float>(cell_width));
        const auto y = static_cast<std::size_t>(std::max(0.0F, rect.y) / static_cast<float>(cell_height));
        const auto right = static_cast<std::size_t>(std::ceil(std::max(0.0F, rect.x + rect.w) / static_cast<float>(cell_width)));
        const auto bottom = static_cast<std::size_t>(std::ceil(std::max(0.0F, rect.y + rect.h) / static_cast<float>(cell_height)));
        return {Position(x, y), Size(std::max(right, x + 1) - x, std::max(bottom, y + 1) - y)};
    }

    void Fill(const SDL_FRect& rect, std::uint32_t rgb, Uint8 alpha)
    {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(rgb >> 16), static_cast<Uint8>(rgb >> 8), static_cast<Uint8>(rgb), alpha);
        SDL_RenderFillRect(renderer, &rect);
    }

    // A piece drawn into a rectangle, its ends kept along its longer side
    void Piece(const SPieceArt& piece, const SDL_FRect& rect, Uint8 alpha = 255)
    {
        if (measuring) {
            return;
        }

        SDL_Texture* texture = Image(piece.image);

        if (texture == nullptr || rect.w <= 0 || rect.h <= 0) {
            return;
        }

        const SDL_FPoint size = SizeOf(texture);
        SDL_SetTextureAlphaMod(texture, alpha);

        if (size.x >= size.y) {
            const float scale = rect.h / size.y;
            SDL_RenderTexture9Grid(renderer, texture, nullptr, piece.ends, piece.ends, 0, 0, scale, &rect);
        } else {
            const float scale = rect.w / size.x;
            SDL_RenderTexture9Grid(renderer, texture, nullptr, 0, 0, piece.ends, piece.ends, scale, &rect);
        }

        SDL_SetTextureAlphaMod(texture, 255);
    }

    // The windows' font, bold or not, upright or in italics
    [[nodiscard]] TTF_Font* UiFont(bool bold, bool italic) const
    {
        TTF_Font* upright = bold && ui_bold != nullptr ? ui_bold : ui;
        TTF_Font* slanted = bold && ui_bold_italic != nullptr ? ui_bold_italic : ui_italic;
        return italic && slanted != nullptr ? slanted : upright;
    }

    // A run of text, white, to be tinted
    SDL_Texture* Run(std::string_view text, bool bold, bool italic = false)
    {
        std::string key = std::string(bold ? "b" : "r") + (italic ? "i" : "u") + std::string(text);

        if (const auto found = runs.find(key); found != runs.end()) {
            return found->second;
        }

        if (runs.size() > 4000) {
            for (SDL_Texture* texture : runs | std::views::values) {
                if (texture != nullptr) {
                    SDL_DestroyTexture(texture);
                }
            }

            runs.clear();
        }

        SDL_Texture* texture = nullptr;
        TTF_Font* font = UiFont(bold, italic);

        if (SDL_Surface* surface = TTF_RenderText_Blended(font, text.data(), text.size(), SDL_Color{255, 255, 255, 255})) {
            texture = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_DestroySurface(surface);
        }

        runs.emplace(std::move(key), texture);
        return texture;
    }

    // How far a glow about text reaches beyond its letters, in pixels
    [[nodiscard]] int GlowReach() const
    {
        return std::max(2, cell_height / 5);
    }

    // A dark glow about a run of text, to keep it readable over whatever is
    // under it: its letters blurred, darker the nearer them, as far as
    // GlowReach() beyond them on every side
    SDL_Texture* Glow(std::string_view text, bool bold, bool italic = false)
    {
        std::string key = std::string(bold ? "b" : "r") + (italic ? "i" : "u") + std::string(text);

        if (const auto found = glows.find(key); found != glows.end()) {
            return found->second;
        }

        if (glows.size() > 1000) {
            for (SDL_Texture* texture : glows | std::views::values) {
                if (texture != nullptr) {
                    SDL_DestroyTexture(texture);
                }
            }

            glows.clear();
        }

        SDL_Texture* texture = GlowOf(UiFont(bold, italic), text, GlowReach());
        glows.emplace(std::move(key), texture);
        return texture;
    }

    // Such a glow, of text in a font, reaching so far
    SDL_Texture* GlowOf(TTF_Font* font, std::string_view text, int reach)
    {
        SDL_Texture* texture = nullptr;
        SDL_Surface* letters = TTF_RenderText_Blended(font, text.data(), text.size(), SDL_Color{255, 255, 255, 255});
        SDL_Surface* rgba = letters != nullptr ? SDL_ConvertSurface(letters, SDL_PIXELFORMAT_RGBA32) : nullptr;

        if (rgba != nullptr) {
            const int w = rgba->w + 2 * reach;
            const int h = rgba->h + 2 * reach;
            std::vector<float> alpha(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0.0F);

            for (int y = 0; y < rgba->h; ++y) {
                const auto* row = static_cast<const Uint8*>(rgba->pixels) + static_cast<std::ptrdiff_t>(y) * rgba->pitch;

                for (int x = 0; x < rgba->w; ++x) {
                    alpha[static_cast<std::size_t>(y + reach) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x + reach)] =
                        static_cast<float>(row[x * 4 + 3]) / 255.0F;
                }
            }

            // a box blur across and down, twice, as near a bell as it needs
            const int r = std::max(1, reach / 2);
            std::vector<float> blurred(alpha.size());
            const auto blur = [&](int count, int lines, int step_along, int step_line) {
                for (int line = 0; line < lines; ++line) {
                    float sum = 0;
                    const auto at = [&](int i) {
                        return alpha[static_cast<std::size_t>(line * step_line + i * step_along)];
                    };

                    for (int i = -r; i <= r; ++i) {
                        sum += i >= 0 && i < count ? at(i) : 0.0F;
                    }

                    for (int i = 0; i < count; ++i) {
                        blurred[static_cast<std::size_t>(line * step_line + i * step_along)] = sum / static_cast<float>(2 * r + 1);
                        sum += (i + r + 1 < count ? at(i + r + 1) : 0.0F) - (i - r >= 0 ? at(i - r) : 0.0F);
                    }
                }

                alpha.swap(blurred);
            };

            for (int pass = 0; pass < 2; ++pass) {
                blur(w, h, 1, w);
                blur(h, w, w, 1);
            }

            if (SDL_Surface* glow = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32)) {
                for (int y = 0; y < h; ++y) {
                    auto* row = static_cast<Uint8*>(glow->pixels) + static_cast<std::ptrdiff_t>(y) * glow->pitch;

                    for (int x = 0; x < w; ++x) {
                        const float a = std::min(1.0F, 3.5F * alpha[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)]);
                        row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = 0;
                        row[x * 4 + 3] = static_cast<Uint8>(a * 255.0F);
                    }
                }

                texture = SDL_CreateTextureFromSurface(renderer, glow);
                SDL_DestroySurface(glow);
            }

            SDL_DestroySurface(rgba);
        }

        if (letters != nullptr) {
            SDL_DestroySurface(letters);
        }

        return texture;
    }

    // The title drawn last, gone
    void DropTitle()
    {
        for (SDL_Texture* texture : {titled.letters, titled.glow}) {
            if (texture != nullptr) {
                SDL_DestroyTexture(texture);
            }
        }

        titled = {};
    }

    // How wide text with markup is in the windows' font
    [[nodiscard]] float Measure(std::string_view markup, bool bold = false)
    {
        float width = 0;

        last.ForEachRun(markup, last.getTextColour(), [&](std::string_view text, std::uint32_t, bool italic) {
            int w = 0;
            int h = 0;
            TTF_GetStringSize(UiFont(bold, italic), text.data(), text.size(), &w, &h);
            width += static_cast<float>(w);
        });

        return width;
    }

    // Text with markup on a row, from a pixel on, cut off at a width
    void Text(float x, float row_y, std::string_view markup, float width, bool bold = false, Uint8 alpha = 255)
    {
        if (measuring) {
            return;
        }

        // a glow reaches beyond the row
        const int reach = glowing ? GlowReach() : 0;
        const SDL_Rect clip{static_cast<int>(x) - reach, static_cast<int>(row_y) - reach, static_cast<int>(std::max(0.0F, width)) + 1 + 2 * reach,
                            cell_height + 1 + 2 * reach};
        SDL_SetRenderClipRect(renderer, &clip);

        last.ForEachRun(markup, last.getTextColour(), [&](std::string_view text, std::uint32_t colour, bool italic) {
            SDL_Texture* texture = Run(text, bold, italic);

            if (texture == nullptr) {
                return;
            }

            const SDL_FPoint size = SizeOf(texture);
            const SDL_FRect at{x, row_y + (static_cast<float>(cell_height) - size.y) / 2, size.x, size.y};

            // A faint dark edge first, below and to the right, which keeps
            // it apart from what shows through under it; or in a caption,
            // a dark glow all about it
            if (SDL_Texture* glow = glowing ? Glow(text, bold, italic) : nullptr) {
                const SDL_FPoint around = SizeOf(glow);
                const SDL_FRect about{at.x - static_cast<float>(reach), at.y - static_cast<float>(reach), around.x, around.y};
                SDL_SetTextureAlphaMod(glow, alpha);
                SDL_RenderTexture(renderer, glow, nullptr, &about);
            } else {
                const SDL_FRect edge{at.x + 1, at.y + 1, at.w, at.h};
                SDL_SetTextureColorMod(texture, 0, 0, 0);
                SDL_SetTextureAlphaMod(texture, static_cast<Uint8>(alpha * 3 / 5));
                SDL_RenderTexture(renderer, texture, nullptr, &edge);
            }

            SDL_SetTextureColorMod(texture, static_cast<Uint8>(colour >> 16), static_cast<Uint8>(colour >> 8), static_cast<Uint8>(colour));
            SDL_SetTextureAlphaMod(texture, alpha);
            SDL_RenderTexture(renderer, texture, nullptr, &at);
            x += size.x;
        });

        SDL_SetRenderClipRect(renderer, nullptr);
    }

    // Text with markup wrapped to a width of pixels, between words, a line
    // going on in the colour the one before it ended in
    [[nodiscard]] std::vector<std::string> Wrap(std::string_view markup, float width)
    {
        std::vector<std::string> lines;
        std::string line;
        float used = 0;
        const float space = Measure(" ");
        std::size_t pos = 0;

        while (pos < markup.size()) {
            const std::size_t end = std::min(markup.find(' ', pos), markup.size());
            const std::string_view word = markup.substr(pos, end - pos);
            pos = end + 1;

            if (word.empty()) {
                continue;
            }

            const float wide = Measure(word);

            if (!line.empty() && used + space + wide > width) {
                const std::string colour = last.EndingTag(line);
                lines.push_back(std::move(line));
                line = colour + std::string(word);
                used = wide;
            } else {
                line += (line.empty() ? "" : " ") + std::string(word);
                used += (used > 0 ? space : 0) + wide;
            }
        }

        if (!line.empty()) {
            lines.push_back(std::move(line));
        }

        return lines;
    }

    // Where content is laid out: a pixel to start at and a width, a row of
    // the grid to start at and how many there are; the rows of the content
    // scrolled past, and whether it is drawn or only measured
    struct SArea {
        float x = 0;
        float width = 0;
        std::size_t row = 0;
        std::size_t rows = 0;
        std::size_t skip = 0;
        bool draw = true;
    };

    // The pixel row a row of content is drawn at, if it shows
    [[nodiscard]] std::optional<float> RowAt(const SArea& area, std::size_t line) const
    {
        if (!area.draw || line < area.skip || line - area.skip >= area.rows) {
            return std::nullopt;
        }

        return static_cast<float>((area.row + line - area.skip) * static_cast<std::size_t>(cell_height));
    }

    void Hit(std::vector<SHit>* hits, const SDL_FRect& rect, const std::optional<std::string>& link, std::optional<std::size_t> anchor)
    {
        if (hits != nullptr && (link || anchor)) {
            hits->push_back({Cells(rect), link, anchor, SHit::SPixels{rect.x, rect.y, rect.w, rect.h}});
        }
    }

    // Lays content out in an area, drawing it there if it is to; returns how
    // many rows it took, scrolled past or not
    std::size_t Lay(const SContent& content, const SArea& area, std::vector<SHit>* hits)
    {
        std::size_t line = 0;
        const float space = Measure(" ");

        for (const SBlock& block : content) {
            if (const auto* paragraph = std::get_if<SParagraph>(&block)) {
                if (paragraph->markup.empty()) {
                    ++line;
                    continue;
                }

                for (const std::string& text : Wrap(paragraph->markup, area.width)) {
                    if (const auto y = RowAt(area, line)) {
                        Text(area.x, *y, text, area.width);
                    }

                    ++line;
                }
            } else if (const auto* table = std::get_if<STable>(&block)) {
                if (table->columns.empty()) {
                    continue;
                }

                // Each column but the last as wide as its widest, and a
                // space, the text of the next not touching it; and at least
                // as wide as it is in cells, an en a cell
                const float en = Measure("n");
                std::vector<float> widths(table->columns.size() - 1, 0);

                for (std::size_t column = 0; column < widths.size(); ++column) {
                    widths[column] = static_cast<float>(table->columns[column].cells) * en;
                }

                for (const auto& row : table->rows) {
                    for (std::size_t column = 0; column < widths.size() && column < row.size(); ++column) {
                        if (!row[column].empty()) {
                            widths[column] = std::max(widths[column], Measure(row[column]) + space);
                        }
                    }
                }

                for (std::size_t index = 0; index < table->rows.size(); ++index) {
                    const auto& row = table->rows[index];
                    const std::optional<std::string> link = index < table->links.size() ? table->links[index] : std::nullopt;
                    // the row chosen, every line of it, as a list shows
                    // what is selected, and its anchor
                    const bool chosen = table->chosen == index;
                    const std::optional<std::size_t> anchor = chosen ? table->anchor : std::nullopt;
                    float x = area.x;
                    const auto top = RowAt(area, line);

                    if (chosen && top) {
                        Piece(art.selection, {area.x, *top, area.width, static_cast<float>(cell_height)});
                    }

                    for (std::size_t column = 0; column < widths.size(); ++column) {
                        const SColumn& shape = table->columns[column];
                        x += static_cast<float>(shape.gap) * space;
                        const std::string_view text = column < row.size() ? std::string_view(row[column]) : std::string_view();

                        if (top) {
                            Text(shape.right ? x + widths[column] - space - Measure(text) : x, *top, text, area.x + area.width - x);
                        }

                        x += widths[column];
                    }

                    const SColumn& end = table->columns.back();
                    x += static_cast<float>(end.gap) * space;
                    const std::string_view text = table->columns.size() - 1 < row.size() ? std::string_view(row.back()) : std::string_view();
                    const float room = std::max(area.x + area.width - x, space);
                    std::vector<std::string> wrapped = text.empty() ? std::vector<std::string>{} : Wrap(text, room);

                    if (wrapped.empty()) {
                        wrapped.emplace_back();
                    }

                    // a row clicked the whole width, each line of it
                    for (std::size_t part = 0; part < wrapped.size(); ++part) {
                        if (const auto y = RowAt(area, line)) {
                            if (chosen && part > 0) {
                                Piece(art.selection, {area.x, *y, area.width, static_cast<float>(cell_height)});
                            }

                            Text(end.right && wrapped.size() == 1 ? area.x + area.width - Measure(wrapped[part]) : x, *y, wrapped[part],
                                 area.x + area.width - x);
                            Hit(hits, {area.x, *y, area.width, static_cast<float>(cell_height)}, link, anchor);
                        }

                        ++line;
                    }
                }
            } else if (const auto* flow = std::get_if<SFlow>(&block)) {
                if (flow->words.empty()) {
                    continue;
                }

                float used = 0;

                // Words in rows, as in cells: a joined word goes on with the
                // one before it, a separator neither begins nor ends a row
                std::vector<std::vector<std::size_t>> laid(1);

                for (std::size_t index = 0; index < flow->words.size(); ++index) {
                    const SWord& word = flow->words[index];
                    const float wide = Measure(word.markup);
                    const float gap = word.joined ? 0 : space;

                    if (word.separator && (used == 0 || used + gap + wide > area.width)) {
                        continue;
                    }

                    if (used > 0 && used + gap + wide > area.width) {
                        if (word.joined && laid.back().size() > 1) {
                            const std::size_t before = laid.back().back();
                            laid.back().pop_back();
                            used = Measure(flow->words[before].markup);
                            laid.emplace_back(1, before);
                        } else {
                            if (flow->words[laid.back().back()].separator) {
                                laid.back().pop_back();
                            }

                            laid.emplace_back();
                            used = 0;
                        }
                    }

                    used += (used > 0 ? gap : 0) + wide;
                    laid.back().push_back(index);
                }

                for (const auto& row : laid) {
                    const auto y = RowAt(area, line);
                    float x = area.x;

                    for (std::size_t at = 0; at < row.size(); ++at) {
                        const SWord& word = flow->words[row[at]];
                        const float wide = Measure(word.markup);
                        x += at > 0 && !word.joined ? space : 0;

                        if (y) {
                            const SDL_FRect rect{x, *y, wide, static_cast<float>(cell_height)};

                            if (word.inverse) {
                                Piece(art.selection, {x - space / 2, *y, wide + space, static_cast<float>(cell_height)});
                            }

                            Text(x, *y, word.markup, area.x + area.width - x);
                            Hit(hits, rect, word.link, word.anchor);
                        }

                        x += wide;
                    }

                    ++line;
                }
            } else if (const auto* row = std::get_if<SRow>(&block)) {
                if (const auto y = RowAt(area, line)) {
                    const SDL_FRect whole{area.x, *y, area.width, static_cast<float>(cell_height)};
                    const float wide = Measure(row->markup);
                    const float x = row->right ? area.x + area.width - wide : area.x + static_cast<float>(row->indent) * space;

                    if (row->highlight) {
                        Piece(art.selection, whole);
                    }

                    Text(x, *y, row->markup, area.x + area.width - x);
                    Hit(hits, whole, row->link, row->anchor);
                }

                ++line;
            } else if (const auto* input = std::get_if<SInput>(&block)) {
                if (const auto y = RowAt(area, line)) {
                    std::string shown = input->style;

                    for (const char c : input->text) {
                        shown += c == '<' ? std::string("<<") : std::string(1, c);
                    }

                    const float prompt = Measure(input->prompt);
                    Piece(art.input, {area.x + prompt, *y, area.width - prompt, static_cast<float>(cell_height)});
                    Text(area.x, *y, input->prompt, area.width);
                    const float after = area.x + prompt + space / 2;
                    Text(after, *y, shown, area.x + area.width - after);
                    const float caret = after + Measure(shown);
                    Text(caret, *y, input->caret.value_or("_"), area.x + area.width - caret, !input->caret);
                }

                ++line;
            } else if (const auto* list = std::get_if<SList>(&block)) {
                if (list->list == nullptr) {
                    continue;
                }

                const CList& items = *list->list;
                const std::size_t first = items.getScrollInfo() ? items.getScrollInfo()->offset.y : 0;
                const bool keys = std::ranges::any_of(std::views::iota(std::size_t{0}, items.getItems().size()), [&](std::size_t index) {
                    return items.getShortcut(index) != 0;
                });

                for (std::size_t index = first; index < items.getItems().size(); ++index) {
                    const auto y = RowAt(area, line);

                    if (area.draw && !y && line >= area.skip) {
                        break;
                    }

                    if (y) {
                        const SDL_FRect whole{area.x, *y, area.width, static_cast<float>(cell_height)};
                        const Uint8 alpha = items.isEnabled(index) ? 255 : 128;

                        if (items.getSelected() == index) {
                            Piece(art.selection, whole);
                        }

                        float x = area.x;

                        if (keys) {
                            if (const char32_t key = items.getShortcut(index)) {
                                Text(x, *y, std::string("<key>") + EncodeUTF8(key), area.width, true, alpha);
                            }

                            x += Measure("M ");
                        }

                        std::string label = items.getItems()[index];

                        if (!items.getMarkup()) {
                            std::string escaped;

                            for (const char c : label) {
                                escaped += c == '<' ? std::string("<<") : std::string(1, c);
                            }

                            label = std::move(escaped);
                        }

                        Text(x, *y, label, area.x + area.width - x, false, alpha);
                    }

                    ++line;
                }

                if (!area.draw) {
                    continue;
                }

                line = std::max(line, area.skip + area.rows);
            } else if (const auto* rule = std::get_if<SRule>(&block)) {
                const auto y = RowAt(area, line);

                if (area.width <= static_cast<float>(cell_width) * 1.5F) {
                    if (area.draw) {
                        const float top = static_cast<float>(area.row * static_cast<std::size_t>(cell_height));
                        Piece(art.divider, {area.x + (area.width - static_cast<float>(cell_width) / 2) / 2, top,
                                            static_cast<float>(cell_width) / 2, static_cast<float>(area.rows * static_cast<std::size_t>(cell_height))},
                              rule->faint ? 128 : 255);
                    }

                    line = std::max(line, area.skip + area.rows);
                } else {
                    if (y) {
                        Piece(art.divider, {area.x, *y + static_cast<float>(cell_height) / 4, area.width, static_cast<float>(cell_height) / 2},
                              rule->faint ? 128 : 255);
                    }

                    ++line;
                }
            } else if (const auto* split = std::get_if<SSplit>(&block)) {
                // As in cells, in rows down, in pixels across
                const std::size_t rows_left = area.rows > line - std::min(line, area.skip) ? area.rows - (line - std::min(line, area.skip)) : 0;
                const float total = split->across ? area.width : static_cast<float>(rows_left);
                std::vector<float> sizes(split->parts.size(), 0);
                float given = 0;
                std::size_t sharing = 0;
                const float unit = split->across ? static_cast<float>(cell_width) : 1.0F;

                for (std::size_t index = 0; index < split->parts.size(); ++index) {
                    const SPart& part = split->parts[index];

                    if (part.cells == 0 && part.percent == 0 && !part.fit) {
                        ++sharing;
                        continue;
                    }

                    float size = part.percent > 0 ? std::floor(total * static_cast<float>(part.percent) / 100) : total;

                    if (part.cells > 0) {
                        size = std::min(size, static_cast<float>(part.cells) * unit);
                    }

                    if (part.fit) {
                        float fitted = 0;

                        if (split->across) {
                            for (const SBlock& inner : part.content) {
                                if (const auto* fitting = std::get_if<SRow>(&inner)) {
                                    fitted = std::max(fitted, Measure(fitting->markup) + static_cast<float>(fitting->indent) * space);
                                }
                            }
                        } else {
                            fitted = static_cast<float>(Lay(part.content, {area.x, area.width, 0, 0, 0, false}, nullptr));
                        }

                        size = std::min(size, fitted);
                    }

                    size = std::min(size, total - given);

                    if (part.leaves > 0 && total - given - size < static_cast<float>(part.leaves) * unit) {
                        size = 0;
                    }

                    sizes[index] = size;
                    given += size;
                }

                for (std::size_t index = 0, shared = 0; index < split->parts.size(); ++index) {
                    const SPart& part = split->parts[index];

                    if (part.cells == 0 && part.percent == 0 && !part.fit) {
                        ++shared;
                        const float left = total - given;
                        sizes[index] = shared == sharing ? left : std::floor(left / static_cast<float>(sharing - shared + 1));
                        given += sizes[index];
                    }
                }

                if (area.draw) {
                    float at = 0;
                    const std::size_t start = area.row + (line - std::min(line, area.skip));

                    for (std::size_t index = 0; index < split->parts.size(); ++index) {
                        if (sizes[index] > 0) {
                            const SArea part = split->across ?
                                               SArea{area.x + at, sizes[index], start, rows_left, 0, true} :
                                               SArea{area.x, area.width, start + static_cast<std::size_t>(at), static_cast<std::size_t>(sizes[index]), 0, true};
                            Lay(split->parts[index].content, part, hits);
                        }

                        at += sizes[index];
                    }
                }

                line = std::max(line + 1, area.skip + area.rows);
            } else if (const auto* scroll = std::get_if<SScroll>(&block)) {
                const std::size_t rows_left = area.rows > line - std::min(line, area.skip) ? area.rows - (line - std::min(line, area.skip)) : 0;
                const std::size_t total = Lay(scroll->content, {area.x, area.width, 0, 0, 0, false}, nullptr);

                if (area.draw && scroll->state != nullptr) {
                    CScroll& state = *scroll->state;
                    state.Lay(total, rows_left);

                    // The anchor asked for brought into sight: all of it laid
                    // out, nothing drawn, to know which row it is on
                    if (state.reveal) {
                        std::vector<SHit> all;
                        measuring = true;
                        Lay(scroll->content, {area.x, area.width, 0, total, 0, true}, &all);
                        measuring = false;
                        const auto found = std::ranges::find(all, state.reveal, &SHit::anchor);

                        if (found != all.end()) {
                            const std::size_t row = found->area.corner.y;
                            const std::size_t first = state.getFirst();
                            state.setFirst(row < first ? row : row >= first + rows_left ? row + 1 - std::max<std::size_t>(rows_left, 1) : first);
                        }

                        state.reveal.reset();
                    }

                    Lay(scroll->content, {area.x, area.width, area.row + (line - std::min(line, area.skip)), rows_left, state.getFirst(), true}, hits);
                } else if (area.draw) {
                    Lay(scroll->content, {area.x, area.width, area.row + (line - std::min(line, area.skip)), rows_left, 0, true}, hits);
                }

                line = area.draw ? std::max(line + 1, area.skip + area.rows) : line + total;
            } else if (const auto* picture = std::get_if<SPicture>(&block)) {
                // In the room left below, drawn by the program
                const std::size_t rows_left = area.rows > line - std::min(line, area.skip) ? area.rows - (line - std::min(line, area.skip)) : 0;

                if (const auto y = RowAt(area, line); y && pictures && rows_left > 0 && !measuring) {
                    pictures(renderer, picture->name, picture->framed && framing ? *framing :
                             SDL_FRect{area.x, *y, area.width, static_cast<float>(rows_left * static_cast<std::size_t>(cell_height))});
                }

                line = area.draw ? std::max(line + 1, area.skip + area.rows) : line + 1;
            }
        }

        return line;
    }

    // ---- Frames ----------------------------------------------------------

    [[nodiscard]] const SFrameArt* FrameArt(std::string_view style) const
    {
        for (const auto& [name, frame] : art.frames) {
            if (name == style) {
                return &frame;
            }
        }

        return art.frames.empty() ? nullptr : &art.frames.front().second;
    }

    // A frame of the art given, round a rectangle of pixels; its look
    // brighter when it is the one on top
    void FrameOf(const SFrameArt& frame, const SDL_FRect& rect, bool focused)
    {
        SDL_Texture* image = Image(frame.image);

        if (image == nullptr) {
            Fill({rect.x, rect.y, rect.w, 2}, 0x8a6a40, 255);
            Fill({rect.x, rect.y + rect.h - 2, rect.w, 2}, 0x8a6a40, 255);
            Fill({rect.x, rect.y, 2, rect.h}, 0x8a6a40, 255);
            Fill({rect.x + rect.w - 2, rect.y, 2, rect.h}, 0x8a6a40, 255);
            return;
        }

        const Uint8 tint = focused ? 255 : 190;
        const auto tinted = [&](SDL_Texture* texture) {
            SDL_SetTextureColorMod(texture, tint, tint, tint);
        };
        const float scale = frame.scale;
        const SDL_FPoint size = SizeOf(image);

        // The frame within its image, and its corners within that, as large
        // as they are from where it begins
        const auto [in_left, in_top, in_right, in_bottom] = frame.inset;
        const SDL_FRect within{in_left, in_top, size.x - in_left - in_right, size.y - in_top - in_bottom};
        const float left = std::max(0.0F, frame.corners[0] - in_left);
        const float top = std::max(0.0F, frame.corners[1] - in_top);
        const float right = std::max(0.0F, frame.corners[2] - in_right);
        const float bottom = std::max(0.0F, frame.corners[3] - in_bottom);
        tinted(image);

        const std::array<SDL_Texture*, 4> strips{Image(frame.edges[0]), Image(frame.edges[1]), Image(frame.edges[2]), Image(frame.edges[3])};

        if (std::ranges::any_of(strips, [](SDL_Texture* strip) {
        return strip == nullptr;
    })) {
            SDL_RenderTexture9Grid(renderer, image, &within, left, right, top, bottom, scale, &rect);
        } else {
            // The edges repeated along, then the corners over their ends
            const float thick_x = SizeOf(strips[0]).y * scale;
            const float thick_y = SizeOf(strips[1]).x * scale;

            for (SDL_Texture* strip : strips) {
                tinted(strip);
            }

            const SDL_FRect top_edge{rect.x + left * scale, rect.y, rect.w - (left + right) * scale, thick_x};
            const SDL_FRect bottom_edge{rect.x + left * scale, rect.y + rect.h - thick_x, rect.w - (left + right) * scale, thick_x};
            const SDL_FRect left_edge{rect.x, rect.y + top * scale, thick_y, rect.h - (top + bottom) * scale};
            const SDL_FRect right_edge{rect.x + rect.w - thick_y, rect.y + top * scale, thick_y, rect.h - (top + bottom) * scale};
            SDL_RenderTextureTiled(renderer, strips[0], nullptr, scale, &top_edge);
            SDL_RenderTextureTiled(renderer, strips[2], nullptr, scale, &bottom_edge);
            SDL_RenderTextureTiled(renderer, strips[3], nullptr, scale, &left_edge);
            SDL_RenderTextureTiled(renderer, strips[1], nullptr, scale, &right_edge);

            const float far_x = size.x - in_right;
            const float far_y = size.y - in_bottom;
            const std::array<std::pair<SDL_FRect, SDL_FRect>, 4> corners{{
                    {{in_left, in_top, left, top}, {rect.x, rect.y, left * scale, top * scale}},
                    {{far_x - right, in_top, right, top}, {rect.x + rect.w - right * scale, rect.y, right * scale, top * scale}},
                    {{in_left, far_y - bottom, left, bottom}, {rect.x, rect.y + rect.h - bottom * scale, left * scale, bottom * scale}},
                    {{far_x - right, far_y - bottom, right, bottom}, {rect.x + rect.w - right * scale, rect.y + rect.h - bottom * scale, right * scale, bottom * scale}}
                }
            };

            for (const auto& [from, to] : corners) {
                SDL_RenderTexture(renderer, image, &from, &to);
            }
        }

        if (SDL_Texture* ornament = Image(frame.ornament)) {
            tinted(ornament);
            const SDL_FPoint at = SizeOf(ornament);
            const SDL_FRect to{rect.x + (rect.w - at.x * scale) / 2, rect.y - at.y * scale / 4, at.x * scale, at.y * scale};
            SDL_RenderTexture(renderer, ornament, nullptr, &to);
        }
    }

    // Within a window's frame: the whole of it but the row the frame's top
    // edge runs through the middle of (DrawFrame())
    [[nodiscard]] SDL_FRect WithinFrame(const SFrameLook& look)
    {
        const SDL_FRect rect = Px(look.frame);
        const float top_inset = FrameArt(look.style) != nullptr ? std::min(rect.h, static_cast<float>(cell_height) * 0.25F) : 0.0F;
        return {rect.x, rect.y + top_inset, rect.w, rect.h - top_inset};
    }

    // A window's frame, its title and buttons; `ground` false, without the
    // ground under it, to lay it again over what fills it
    void DrawFrame(const SFrameLook& look, bool ground = true)
    {
        const SDL_FRect rect = Px(look.frame);
        const SFrameArt* frame = FrameArt(look.style);

        // The ground: the map under it dimmed, as it shows through
        if (ground) {
            DrawGround(look.frame);
        }

        if (frame != nullptr) {
            // The title and close button occupy the first row. Run the top
            // edge through their middle, keeping the bottom edge in place.
            const float top_inset = std::min(rect.h, static_cast<float>(cell_height) * 0.25F);
            FrameOf(*frame, {rect.x, rect.y + top_inset, rect.w, rect.h - top_inset}, look.focused);
        }

        const float row = static_cast<float>(cell_height);
        const std::string title = std::string(look.focused ? "<#f0e0b0>" : "<#b0a080>") + look.title;
        const float wide = Measure(title);

        // The title on its plate, in the middle of the top, or after the
        // corner on the edge
        if (look.title.empty()) {
            // a window without a title has no plate for it
        } else if (frame != nullptr && Image(frame->plate) != nullptr) {
            const float ends = frame->plate_ends * frame->scale;
            const SDL_FRect plate{rect.x + (rect.w - wide - 2 * ends) / 2, rect.y - row * 0.25F, wide + 2 * ends, row * 1.5F};
            Piece({frame->plate, frame->plate_ends}, plate);
            Text(plate.x + ends, rect.y, "<#2a1a0a>" + look.title, wide + 1);
        } else {
            const float x = rect.x + row * 1.5F;
            Fill({x - 4, rect.y + 2, wide + 8, row - 4}, 0x000000, 160);
            Text(x, rect.y, title, std::max(0.0F, rect.w - row * 3));
        }

        if (look.closable) {
            if (SDL_Texture* close = Image(art.close)) {
                const SDL_FRect to{rect.x + rect.w - row * 1.6F, rect.y + row * 0.05F, row * 0.9F, row * 0.9F};
                SDL_RenderTexture(renderer, close, nullptr, &to);
            }
        }

        if (look.grip) {
            if (SDL_Texture* grip = Image(art.grip)) {
                const SDL_FRect to{rect.x + rect.w - row, rect.y + rect.h - row, row, row};
                SDL_RenderTexture(renderer, grip, nullptr, &to);
            }
        }

        if (look.tabs) {
            for (const STabLook& tab : *look.tabs) {
                const SDL_FRect box = Px(tab.box);
                Piece(tab.active ? art.tab_shown : art.tab_behind, box);
                const float name = Measure(tab.title, tab.active);
                Text(box.x + (box.w - name) / 2, box.y, (tab.active ? "<#2a1a0a>" : "<#d0c0a0>") + tab.title, box.w, tab.active);
            }
        }
    }

    void DrawScrollBar(const SScrollLook& bar)
    {
        const SDL_FRect track = Px(bar.track);
        const float cell = bar.vertical ? static_cast<float>(cell_height) : static_cast<float>(cell_width);
        Fill(track, 0x20140d, 255);
        const auto panel = [&](const SDL_FRect& box, bool active) {
            Fill(box, active ? 0x9a7043 : 0x58432f, 255);
            const float edge = 1.0F;
            Fill({box.x + edge, box.y + edge, std::max(0.0F, box.w - 2 * edge),
                  std::max(0.0F, box.h - 2 * edge)}, active ? 0x65472c : 0x32271d, 255);
        };
        const SDL_FRect thumb = bar.vertical ?
                                SDL_FRect{track.x, track.y + static_cast<float>(bar.start) * cell, track.w, static_cast<float>(bar.thumb) * cell} :
                                SDL_FRect{track.x + static_cast<float>(bar.start) * cell, track.y, static_cast<float>(bar.thumb) * cell, track.h};
        panel(thumb, bar.focused);
        if ((bar.vertical ? thumb.h : thumb.w) >= 12.0F) {
            if (bar.vertical) {
                Fill({thumb.x + thumb.w * 0.25F, thumb.y + thumb.h / 2, thumb.w * 0.5F, 1}, 0xc49b65, 255);
            } else {
                Fill({thumb.x + thumb.w / 2, thumb.y + thumb.h * 0.25F, 1, thumb.h * 0.5F}, 0xc49b65, 255);
            }
        }
        if (bar.buttons) {
            const float cell_w = static_cast<float>(cell_width);
            const float cell_h = static_cast<float>(cell_height);
            const SDL_FRect first{track.x, track.y, cell_w, cell_h};
            const SDL_FRect last{bar.vertical ? track.x : track.x + track.w - cell_w,
                                 bar.vertical ? track.y + track.h - cell_h : track.y, cell_w, cell_h};
            const auto button = [&](const SDL_FRect& box, bool forward, bool enabled) {
                panel(box, bar.focused && enabled);
                SDL_SetRenderDrawColor(renderer, enabled ? 235 : 130, enabled ? 201 : 105, enabled ? 145 : 80, 255);
                const float cx = box.x + box.w / 2, cy = box.y + box.h / 2;
                const float radius = std::max(2.0F, std::min(box.w, box.h) * 0.22F);
                const float direction = forward ? 1.0F : -1.0F;
                if (bar.vertical) {
                    SDL_RenderLine(renderer, cx - radius, cy - direction * radius / 2, cx, cy + direction * radius / 2);
                    SDL_RenderLine(renderer, cx, cy + direction * radius / 2, cx + radius, cy - direction * radius / 2);
                } else {
                    SDL_RenderLine(renderer, cx - direction * radius / 2, cy - radius, cx + direction * radius / 2, cy);
                    SDL_RenderLine(renderer, cx + direction * radius / 2, cy, cx - direction * radius / 2, cy + radius);
                }
            };
            button(first, false, bar.can_back);
            button(last, true, bar.can_forward);
        }
    }

    void DrawPopup(const SPopupLook& popup, const SContent& content)
    {
        const SDL_FRect rect = Px(popup.box);

        if (SDL_Texture* panel = Image(art.tooltip.image)) {
            // The parchment darkened, for light text on it
            SDL_SetTextureColorMod(panel, 120, 105, 90);
            SDL_RenderTexture9Grid(renderer, panel, nullptr, art.tooltip.ends, art.tooltip.ends, art.tooltip.ends, art.tooltip.ends,
                                   art.pieces_scale, &rect);
        } else {
            Fill(rect, 0x201810, 235);
        }

        if (!popup.title.empty()) {
            Text(rect.x + static_cast<float>(cell_width), rect.y, popup.title, rect.w - 2 * static_cast<float>(cell_width));
        }

        const SRect inner = popup.box.Inset(1);
        const SDL_FRect at = Px(inner);
        Lay(content, {at.x, at.w, inner.corner.y, inner.size.y, 0, true}, nullptr);
    }

    // Text laid in a box over what is drawn, without a panel, each run of
    // it in a dark glow (CPainter::Caption())
    void DrawCaption(const SRect& box, const SContent& content)
    {
        const SDL_FRect at = Px(box);
        glowing = true;
        Lay(content, {at.x, at.w, box.corner.y, box.size.y, 0, true}, nullptr);
        glowing = false;
    }

    // What the windows' painter was asked to draw, kept until the grid is
    // drawn
    class CPixelPainter final : public CPainter
    {
    private:
        CSdlConsole& console;
        std::vector<std::function<void()>> drawing;
        // The frame of the window last framed, whose inside comes next
        std::optional<SFrameLook> framed;

    public:
        explicit CPixelPainter(CSdlConsole& a_console) : console(a_console) {}

        // The ground is laid with the frame
        void Clear(const SRect&) override {}

        void Frame(const SFrameLook& look) override
        {
            framed = look;
            drawing.emplace_back([this, look] {
                console.DrawFrame(look);
            });
        }

        void Inside(CWindow& window, const SRect& inside) override
        {
            window.Prepare(inside);
            const SContent content = window.Shown();
            // a picture that fills the window, the frame laid over it again
            const bool fills = framed && std::ranges::any_of(content, [](const SBlock & block) {
                const auto* picture = std::get_if<SPicture>(&block);
                return picture != nullptr && picture->framed;
            });
            drawing.emplace_back([this, &window, content, inside, look = fills ? framed : std::nullopt] {
                window.hits.clear();
                const SDL_FRect at = console.Px(inside);

                if (look) {
                    console.framing = console.WithinFrame(*look);
                }

                console.Lay(content, {at.x, at.w, inside.corner.y, inside.size.y, 0, true}, &window.hits);
                console.framing.reset();

                if (look) {
                    console.DrawFrame(*look, false);
                }
            });
            framed.reset();
        }

        void ScrollBar(const SScrollLook& bar) override
        {
            drawing.emplace_back([this, bar] {
                console.DrawScrollBar(bar);
            });
        }

        void Popup(const SPopupLook& popup, const SContent& content) override
        {
            drawing.emplace_back([this, popup, content] {
                console.DrawPopup(popup, content);
            });
        }

        void Caption(const SRect& box, const SContent& content) override
        {
            drawing.emplace_back([this, box, content] {
                console.DrawCaption(box, content);
            });
        }

        // Draws what was asked for, and forgets it
        void Replay()
        {
            for (const auto& draw : drawing) {
                draw();
            }

            drawing.clear();
        }
    };

    std::optional<CPixelPainter> painter;

    // The cell under a point of the window
    Position CellAt(float window_x, float window_y) const
    {
        const SPoint point = PointAt(window_x, window_y);
        return Position(static_cast<std::size_t>(std::max(0.0F, point.x) / static_cast<float>(cell_width)),
                        static_cast<std::size_t>(std::max(0.0F, point.y) / static_cast<float>(cell_height)));
    }

    // The point of what is drawn under a point of the window
    SPoint PointAt(float window_x, float window_y) const
    {
        SPoint point;
        SDL_RenderCoordinatesFromWindow(renderer, window_x, window_y, &point.x, &point.y);
        return point;
    }

    SMouse Mouse(EMouseAction action, EMouseButton button, float window_x, float window_y) const
    {
        const SDL_Keymod mods = SDL_GetModState();
        return SMouse{action, button, CellAt(window_x, window_y), (mods & SDL_KMOD_SHIFT) != 0, (mods & SDL_KMOD_ALT) != 0,
                      (mods & SDL_KMOD_CTRL) != 0, PointAt(window_x, window_y)};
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
            Present();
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
                                                  button, event.button.x, event.button.y)});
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
            const SKey moved{.type = EKey::Mouse,
                             .mouse = Mouse(held == EMouseButton::None ? EMouseAction::Move : EMouseAction::Drag, held,
                                            event.motion.x, event.motion.y)};

            // Moves one after another are one move, to where the mouse
            // came last: a program that draws a frame for each is not
            // left behind by a mouse swept across many cells
            if (!pending.empty() && pending.back().type == EKey::Mouse && pending.back().mouse.action == moved.mouse.action &&
                    pending.back().mouse.button == moved.mouse.button) {
                pending.back() = moved;
            } else {
                pending.push_back(moved);
            }

            break;
        }

        case SDL_EVENT_MOUSE_WHEEL: {
            if (event.wheel.y == 0) {
                break;
            }

            const bool up = (event.wheel.y > 0) != (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
            pending.push_back({.type = EKey::Mouse,
                               .mouse = Mouse(up ? EMouseAction::ScrollUp : EMouseAction::ScrollDown, EMouseButton::None,
                                              event.wheel.mouse_x, event.wheel.mouse_y)});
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
                std::span<const std::filesystem::path> bold_font_files, float points, SWindowArt window_art = {})
        : art(std::move(window_art))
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

            // The windows' font, if one is given, as high as a row of the
            // grid at most, the others behind it for what it lacks
            const auto open_ui = [&](const std::filesystem::path& file) -> TTF_Font* {
                TTF_Font* font = TTF_OpenFont(file.string().c_str(), art.points > 0 ? art.points * density : points * density);

                if (font != nullptr && art.points <= 0) {
                    const float fits = static_cast<float>(cell_height) * 0.95F / static_cast<float>(std::max(1, TTF_GetFontHeight(font)));
                    TTF_SetFontSize(font, points * density * fits);
                }

                return font;
            };

            for (const std::filesystem::path& file : art.fonts) {
                if (TTF_Font* font = open_ui(file)) {
                    if (ui == nullptr) {
                        ui = font;
                    } else {
                        TTF_AddFallbackFont(ui, font);
                        ui_fallbacks.push_back(font);
                    }
                }
            }

            for (const std::filesystem::path& file : art.bold_fonts) {
                if (ui_bold == nullptr) {
                    ui_bold = open_ui(file);
                }
            }

            if (ui_bold != nullptr) {
                for (TTF_Font* fallback : ui_fallbacks) {
                    TTF_AddFallbackFont(ui_bold, fallback);
                }
            }

            // each set in italics once, slanted by SDL_ttf where the font
            // has none of its own
            const auto slanted = [&](TTF_Font* upright) -> TTF_Font* {
                TTF_Font* font = upright != nullptr ? TTF_CopyFont(upright) : nullptr;

                if (font != nullptr) {
                    TTF_SetFontStyle(font, TTF_STYLE_ITALIC);

                    for (TTF_Font* fallback : ui_fallbacks) {
                        TTF_AddFallbackFont(font, fallback);
                    }
                }

                return font;
            };
            ui_italic = slanted(ui);
            ui_bold_italic = slanted(ui_bold);

            if (ui != nullptr) {
                painter.emplace(*this);
            }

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
        for (SDL_Texture* texture : images | std::views::values) {
            if (texture != nullptr) {
                SDL_DestroyTexture(texture);
            }
        }

        images.clear();

        for (SDL_Texture* texture : runs | std::views::values) {
            if (texture != nullptr) {
                SDL_DestroyTexture(texture);
            }
        }

        runs.clear();

        for (SDL_Texture* texture : glows | std::views::values) {
            if (texture != nullptr) {
                SDL_DestroyTexture(texture);
            }
        }

        glows.clear();
        DropTitle();

        if (canvas != nullptr) {
            SDL_DestroyTexture(canvas);
            canvas = nullptr;
        }

        if (grounds != nullptr) {
            SDL_DestroyTexture(grounds);
            grounds = nullptr;
        }

        for (TTF_Font* font : ui_fallbacks) {
            if (ui != nullptr) {
                TTF_RemoveFallbackFont(ui, font);
            }

            for (TTF_Font* styled : {ui_bold, ui_italic, ui_bold_italic}) {
                if (styled != nullptr) {
                    TTF_RemoveFallbackFont(styled, font);
                }
            }
        }

        for (TTF_Font* font : {ui, ui_bold, ui_italic, ui_bold_italic}) {
            if (font != nullptr) {
                TTF_CloseFont(font);
            }
        }

        for (TTF_Font* font : ui_fallbacks) {
            TTF_CloseFont(font);
        }

        ui = nullptr;
        ui_bold = nullptr;
        ui_italic = nullptr;
        ui_bold_italic = nullptr;
        ui_fallbacks.clear();
        painter.reset();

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

            // all that waits, for moves in a row to be taken as one
            while (!closed && SDL_PollEvent(&event)) {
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
        last = screen;

        // The frame drawn into the canvas, as large as the window
        int width = 0;
        int height = 0;
        SDL_GetCurrentRenderOutputSize(renderer, &width, &height);

        if (canvas != nullptr) {
            const SDL_FPoint size = SizeOf(canvas);

            if (static_cast<int>(size.x) != width || static_cast<int>(size.y) != height) {
                SDL_DestroyTexture(canvas);
                canvas = nullptr;
            }
        }

        if (canvas == nullptr && width > 0 && height > 0) {
            canvas = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, width, height);
        }

        SDL_SetRenderTarget(renderer, canvas);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        DrawGrid();

        if (painter) {
            painter->Replay();
        }

        Present();
    }

    /// Draws `draw` under the cells of `cells`, in place of their glyphs, from the next
    /// screen shown on: it is given the renderer and the cells' rectangle in pixels, clipped
    /// to it, cleared to the background. The windows are drawn over it as over the cells.
    void SetLayer(const SRect& cells, std::function<void(SDL_Renderer*, const SDL_FRect&)> draw)
    {
        layer_cells = cells;
        layer = std::move(draw);
    }

    /// Draws the pictures in windows' content (SPicture) with `draw`: it is given the renderer,
    /// the picture's name and the room it has in pixels, over the window's ground.
    void SetPictures(std::function<void(SDL_Renderer*, std::string_view, const SDL_FRect&)> draw)
    {
        pictures = std::move(draw);
    }

    /// Words said aloud over someone's head, drawn while the layer under
    /// the cells is (SetLayer()): wrapped to a narrow column, each line
    /// centred over the point (`x`, `y`) of the window's pixels, the last
    /// standing on it, in the windows' font and a dark glow. All of it
    /// stays within `within`, shifted in from its sides, and down from its
    /// top where there is no room above the point.
    void Speech(float x, float y, std::string_view markup, const SDL_FRect& within)
    {
        if (ui == nullptr || markup.empty()) {
            return;
        }

        const auto margin = static_cast<float>(cell_width);
        const float column = std::min(20.0F * static_cast<float>(cell_width), within.w - 2 * margin);

        if (column <= 0) {
            return;
        }

        const std::vector<std::string> lines = Wrap(markup, column);
        const auto line_height = static_cast<float>(cell_height);
        const float high = static_cast<float>(lines.size()) * line_height;
        const float top = std::max(within.y + margin, std::min(y - high - line_height / 4, within.y + within.h - margin - high));
        // each line clipped to itself, then what was clipped to before again
        SDL_Rect clipped{};
        const bool clipping = SDL_RenderClipEnabled(renderer) && SDL_GetRenderClipRect(renderer, &clipped);
        glowing = true;

        for (std::size_t i = 0; i < lines.size(); ++i) {
            const float wide = Measure(lines[i]);
            const float left = std::max(within.x + margin, std::min(x - wide / 2, within.x + within.w - margin - wide));
            Text(left, top + static_cast<float>(i) * line_height, lines[i], wide + 1);
        }

        glowing = false;
        SDL_SetRenderClipRect(renderer, clipping ? &clipped : nullptr);
    }

    /// A name written on a map, drawn while the layer under the cells is
    /// (SetLayer()) or a picture (SetPictures()): one line, centred on the
    /// point (`x`, `y`) of the window's pixels - or beginning at it, `from`
    /// it - in the windows' font and a dark glow, kept within `within`.
    void Label(float x, float y, std::string_view markup, const SDL_FRect& within, bool from = false)
    {
        if (ui == nullptr || markup.empty()) {
            return;
        }

        const float wide = Measure(markup);
        const auto line_height = static_cast<float>(cell_height);
        const float left = std::max(within.x, std::min(from ? x : x - wide / 2, within.x + within.w - wide));
        const float top = std::max(within.y, std::min(y - line_height / 2, within.y + within.h - line_height));
        SDL_Rect clipped{};
        const bool clipping = SDL_RenderClipEnabled(renderer) && SDL_GetRenderClipRect(renderer, &clipped);
        glowing = true;
        Text(left, top, markup, wide + 1);
        glowing = false;
        SDL_SetRenderClipRect(renderer, clipping ? &clipped : nullptr);
    }

    /// A title over the layer under the cells, drawn while it is
    /// (SetLayer()): one line of plain text, large, `times` the size of the
    /// windows' text - smaller if it would not fit - in the middle of
    /// `within`, in the windows' font and a dark glow. The `share` of it,
    /// from its left, from 0 to 1, is in the colour `reached`, the rest in
    /// `ahead`: how far something waited for has come.
    void Title(const SDL_FRect& within, std::string_view text, float share, std::uint32_t reached, std::uint32_t ahead, float times = 3)
    {
        if (ui == nullptr || text.empty()) {
            return;
        }

        // as large as asked, and as fits with a tenth of the width free
        float points = TTF_GetFontSize(ui) * times;
        int wide = 0;
        int high = 0;
        TTF_GetStringSize(ui, text.data(), text.size(), &wide, &high);

        if (const float room = within.w * 0.9F; static_cast<float>(wide) * times > room && wide > 0) {
            points *= room / (static_cast<float>(wide) * times);
        }

        points = std::max(1.0F, std::floor(points));

        if (titled.text != text || titled.points != points) {
            DropTitle();
            titled.text = text;
            titled.points = points;
            titled.reach = std::max(2, static_cast<int>(static_cast<float>(GlowReach()) * points / TTF_GetFontSize(ui)));

            if (TTF_Font* font = TTF_CopyFont(ui)) {
                TTF_SetFontSize(font, points);

                if (SDL_Surface* surface = TTF_RenderText_Blended(font, text.data(), text.size(), SDL_Color{255, 255, 255, 255})) {
                    titled.letters = SDL_CreateTextureFromSurface(renderer, surface);
                    SDL_DestroySurface(surface);
                }

                titled.glow = GlowOf(font, text, titled.reach);
                TTF_CloseFont(font);
            }
        }

        if (titled.letters == nullptr) {
            return;
        }

        const SDL_FPoint size = SizeOf(titled.letters);
        const SDL_FRect at{std::floor(within.x + (within.w - size.x) / 2), std::floor(within.y + (within.h - size.y) / 2), size.x, size.y};

        if (titled.glow != nullptr) {
            const SDL_FPoint around = SizeOf(titled.glow);
            const SDL_FRect about{at.x - static_cast<float>(titled.reach), at.y - static_cast<float>(titled.reach), around.x, around.y};
            SDL_RenderTexture(renderer, titled.glow, nullptr, &about);
        }

        const float split = std::clamp(share, 0.0F, 1.0F) * size.x;
        const auto part = [&](float from, float to, std::uint32_t colour) {
            if (to <= from) {
                return;
            }

            const SDL_FRect of{from, 0, to - from, size.y};
            const SDL_FRect on{at.x + from, at.y, to - from, size.y};
            SDL_SetTextureColorMod(titled.letters, static_cast<Uint8>(colour >> 16), static_cast<Uint8>(colour >> 8), static_cast<Uint8>(colour));
            SDL_RenderTexture(renderer, titled.letters, &of, &on);
        };
        part(0, split, reached);
        part(split, size.x, ahead);
    }

    /// The cells drawn as glyphs again
    void ClearLayer()
    {
        layer_cells.reset();
        layer = nullptr;
    }

    /// A cell's rectangle in pixels, for what a layer draws to line up with the cells
    [[nodiscard]] SDL_FRect CellRect(const SRect& cells) const
    {
        return Px(cells);
    }

    [[nodiscard]] CPainter* WindowPainter() override
    {
        return painter ? &*painter : nullptr;
    }

    // The whole screen is drawn every time
    void Invalidate() override {}
};

} // namespace RL
