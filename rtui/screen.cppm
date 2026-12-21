//////////////////////////////////////////////////////////////////////////
// Screen
//
// A grid of coloured glyphs that is drawn into and then sent to a
// terminal as a whole, as ANSI escape sequences with colours from stc.
//
// Text can carry its colours as markup: "<#ffd24a>" switches to a colour
// given outright, "<name>" to one registered with RegisterTag(), and "<<"
// is a literal '<'. A registered tag may also set its text in italics,
// which those who draw it in a font can honour (ForEachRun()); in cells it
// is its colour alone. Anything else in angle brackets stays as written. Text
// with markup is wrapped to a width between words, keeping its colour
// across the breaks.
//
// A cell is bold or inverse on top of its colour, for text that has to
// stand out from the rest: an inverse space is a filled cell.
//////////////////////////////////////////////////////////////////////////

module;

export module rtui.screen;

export import rl.position;
import rtui.utf8;
import stc;
import std;

export namespace RL
{

// The colour of text that asks for none, and of empty cells
constexpr std::uint32_t default_text_colour = 0xC0C0C0;

// The colour at a percentage of its brightness, e.g. for what is
// remembered but out of sight
[[nodiscard]] constexpr std::uint32_t Dim(std::uint32_t rgb, int percent) noexcept
{
    const std::uint32_t factor = static_cast<std::uint32_t>(std::clamp(percent, 0, 100));
    const std::uint32_t r = (((rgb >> 16) & 0xFF) * factor) / 100;
    const std::uint32_t g = (((rgb >> 8) & 0xFF) * factor) / 100;
    const std::uint32_t b = ((rgb & 0xFF) * factor) / 100;

    return (r << 16) | (g << 8) | b;
}

// A colour moved towards another by a percentage: 0 is the first, 100 the
// second; e.g. to tint what a fire lights with the fire's colour
[[nodiscard]] constexpr std::uint32_t Blend(std::uint32_t rgb, std::uint32_t towards, int percent) noexcept
{
    const std::uint32_t weight = static_cast<std::uint32_t>(std::clamp(percent, 0, 100));
    const std::uint32_t inv_weight = 100 - weight;

    const std::uint32_t r = (((rgb >> 16) & 0xFF) * inv_weight + ((towards >> 16) & 0xFF) * weight) / 100;
    const std::uint32_t g = (((rgb >> 8) & 0xFF) * inv_weight + ((towards >> 8) & 0xFF) * weight) / 100;
    const std::uint32_t b = ((rgb & 0xFF) * inv_weight + (towards & 0xFF) * weight) / 100;

    return (r << 16) | (g << 8) | b;
}

// A rectangle of cells: its top left corner and its size
struct SRect {
    Position corner{0, 0};
    Size size{0, 0};

    constexpr SRect() noexcept = default;
    constexpr SRect(Position c, Size s) noexcept : corner(c), size(s) {}

    // The column and row just past it
    [[nodiscard]] constexpr std::size_t Right() const noexcept
    {
        return corner.x + size.x;
    }

    [[nodiscard]] constexpr std::size_t Bottom() const noexcept
    {
        return corner.y + size.y;
    }

    [[nodiscard]] constexpr bool Empty() const noexcept
    {
        return size.x == 0 || size.y == 0;
    }

    [[nodiscard]] constexpr bool Contains(Position pos) const noexcept
    {
        return pos.x >= corner.x && pos.y >= corner.y && pos.x < Right() && pos.y < Bottom();
    }

    [[nodiscard]] constexpr bool Contains(std::size_t x, std::size_t y) const noexcept
    {
        return x >= corner.x && y >= corner.y && x < Right() && y < Bottom();
    }

    // What it has in common with another
    [[nodiscard]] constexpr SRect Intersection(const SRect& other) const noexcept
    {
        const std::size_t left = std::max(corner.x, other.corner.x);
        const std::size_t top = std::max(corner.y, other.corner.y);
        const std::size_t right = std::min(Right(), other.Right());
        const std::size_t bottom = std::min(Bottom(), other.Bottom());

        if (right <= left || bottom <= top) {
            return {Position(left, top), Size(0, 0)};
        }

        return {Position(left, top), Size(right - left, bottom - top)};
    }

    // Smaller by a number of cells on every side
    [[nodiscard]] constexpr SRect Inset(std::size_t cells) const noexcept
    {
        if (size.x <= 2 * cells || size.y <= 2 * cells) {
            return {Position(corner.x + std::min(cells, size.x), corner.y + std::min(cells, size.y)), Size(0, 0)};
        }

        return {Position(corner.x + cells, corner.y + cells), Size(size.x - 2 * cells, size.y - 2 * cells)};
    }

    constexpr bool operator==(const SRect&) const noexcept = default;
};

// How far something that scrolls is scrolled: how large all of it is,
// how much of it shows, and where what shows begins - in cells, or in
// rows and columns of what scrolls.
struct SScrollInfo {
    Size content{0, 0};
    Size viewport{0, 0};
    Position offset{0, 0};
};

struct SCell {
    char32_t glyph = U' ';
    std::uint32_t rgb : 24 = default_text_colour;

    // How the cell is drawn on top of its colour: bold as heavier text,
    // inverse with the colour as the background and the terminal's own
    // as the text
    bool bold : 1 = false;
    bool inverse : 1 = false;
    std::uint8_t reserved : 6 = 0;

    // The colour of the ground under it, e.g. the light lying there: none
    // (0) where it has the terminal's own. A terminal shows it only where
    // it draws in 24-bit colour; an inverse cell has its colour as its
    // background instead.
    std::uint32_t background : 24 = 0;
    std::uint8_t spare : 8 = 0;

    // At run time all twelve bytes at once. Clang cannot bit_cast a type
    // with bit-fields in a constant expression, so there the fields are
    // compared one by one, which comes to the same.
    constexpr bool operator==(const SCell& other) const noexcept
    {
        if (std::is_constant_evaluated()) {
            return glyph == other.glyph && rgb == other.rgb && bold == other.bold && inverse == other.inverse &&
                   reserved == other.reserved && background == other.background && spare == other.spare;
        }

        return std::bit_cast<std::array<std::uint32_t, 3>>(*this) == std::bit_cast<std::array<std::uint32_t, 3>>(other);
    }
};

static_assert(sizeof(SCell) == 12);
static_assert(std::is_trivially_copyable_v<SCell>);
static_assert(SCell{} == SCell{});
static_assert(SCell{U'a', 0x123456, true, false} != SCell{U'a', 0x123456, false, false});

class CScreen
{
private:
    Size size = Size(0, 0);
    std::vector<SCell> cells;
    std::uint32_t text_colour = default_text_colour;
    std::map<std::string, std::uint32_t, std::less<>> tags;
    std::set<std::string, std::less<>> italic_tags;

    // Where drawing goes; anything outside is dropped
    std::optional<SRect> clip;

    // The colour a tag names, if it is one
    [[nodiscard]] std::optional<std::uint32_t> TagColour(std::string_view name) const
    {
        if (name.size() == 7 && name[0] == '#') {
            std::uint32_t rgb{};
            const auto[end, error] = std::from_chars(name.data() + 1, name.data() + name.size(), rgb, 16);

            if (error == std::errc() && end == name.data() + name.size()) {
                return rgb;
            }

            return std::nullopt;
        }

        if (const auto it = tags.find(name); it != tags.end()) {
            return it->second;
        }

        return std::nullopt;
    }

    // The last tag of a colour in text with markup, as written; or the one
    // given, if there is none
    [[nodiscard]] std::string LastTag(std::string_view markup, std::string before) const
    {
        std::size_t pos = markup.find('<');

        while (pos != std::string_view::npos) {
            if (markup.substr(pos, 2) == "<<") {
                pos = markup.find('<', pos + 2);
                continue;
            }

            const std::size_t close = markup.find('>', pos + 1);

            if (close == std::string_view::npos) {
                break;
            }

            if (TagColour(markup.substr(pos + 1, close - pos - 1))) {
                before = std::string(markup.substr(pos, close - pos + 1));
            }

            pos = markup.find('<', pos + 1);
        }

        return before;
    }

    // Walks through text with markup and calls `put` with each glyph, the
    // colour it is to be drawn in, and whether in italics
    template <typename Put>
    void ForEachStyledGlyph(std::string_view markup, std::uint32_t rgb, Put&& put) const
    {
        std::size_t pos = 0;
        bool italic = false;

        while (pos < markup.size()) {
            if (markup[pos] == '<') {
                if (markup.substr(pos, 2) == "<<") {
                    put(U'<', rgb, italic);
                    pos += 2;
                    continue;
                }

                const std::size_t close = markup.find('>', pos + 1);

                if (close != std::string_view::npos) {
                    const std::string_view name = markup.substr(pos + 1, close - pos - 1);

                    if (const auto tag = TagColour(name)) {
                        rgb = *tag;
                        italic = italic_tags.contains(name);
                        pos = close + 1;
                        continue;
                    }
                }
            }

            const SDecodedUTF8 decoded = DecodeUTF8(markup.substr(pos));
            put(decoded.code_point, rgb, italic);
            pos += decoded.length;
        }
    }

    // Walks through text with markup and calls `put` with each glyph and
    // the colour it is to be drawn in
    template <typename Put>
    void ForEachGlyph(std::string_view markup, std::uint32_t rgb, Put&& put) const
    {
        ForEachStyledGlyph(markup, rgb, [&](char32_t glyph, std::uint32_t colour, bool) {
            put(glyph, colour);
        });
    }

    // Writes decimal digits of an unsigned integer and returns the pointer past them
    static char* AppendUInt(char* dst, std::size_t value) noexcept
    {
        return std::to_chars(dst, dst + 20, value).ptr;
    }

    // Fast decimal writer for 0..255
    static char* AppendByte(char* dst, unsigned value) noexcept
    {
        if (value >= 100) {
            *dst++ = static_cast<char>('0' + value / 100);
            value %= 100;
            *dst++ = static_cast<char>('0' + value / 10);
            *dst++ = static_cast<char>('0' + value % 10);
        } else if (value >= 10) {
            *dst++ = static_cast<char>('0' + value / 10);
            *dst++ = static_cast<char>('0' + value % 10);
        } else {
            *dst++ = static_cast<char>('0' + value);
        }

        return dst;
    }

    static void MoveCursor(std::string& out, std::size_t& cursor_x, std::size_t& cursor_y, std::size_t x, std::size_t y)
    {
        char buf[48];
        char* p = buf;
        *p++ = '\x1b';
        *p++ = '[';

        if (cursor_y == y && cursor_x < x) {
            const std::size_t dx = x - cursor_x;

            if (dx > 1) {
                p = AppendUInt(p, dx);
            }

            *p++ = 'C';
        } else if (x == 0 && y == 0) {
            *p++ = 'H';
        } else if (x == 0) {
            p = AppendUInt(p, y + 1);
            *p++ = ';';
            *p++ = 'H';
        } else {
            p = AppendUInt(p, y + 1);
            *p++ = ';';
            p = AppendUInt(p, x + 1);
            *p++ = 'H';
        }

        out.append(buf, static_cast<std::size_t>(p - buf));
        cursor_x = x;
        cursor_y = y;
    }

public:
    CScreen() = default;

    explicit CScreen(Size a_size)
    {
        Resize(a_size);
    }

    // Changes the size, clearing the screen if it is a different one
    void Resize(Size a_size)
    {
        if (a_size != size) {
            size = a_size;
            cells.assign(size.x * size.y, SCell{});
        }
    }

    void Clear()
    {
        std::ranges::fill(cells, SCell{});
    }

    [[nodiscard]] Size getSize() const noexcept
    {
        return size;
    }

    // Makes "<name>" in markup switch to a colour, and to italics or out
    // of them, or changes the colour of a tag registered before
    void RegisterTag(std::string_view name, std::uint32_t rgb, bool italic = false)
    {
        if (auto it = tags.find(name); it != tags.end()) {
            it->second = rgb;
        } else {
            tags.emplace(name, rgb);
        }

        if (italic) {
            italic_tags.emplace(name);
        } else if (const auto it = italic_tags.find(name); it != italic_tags.end()) {
            italic_tags.erase(it);
        }
    }

    // The colour text starts in when Print() is given none
    void setTextColour(std::uint32_t rgb)
    {
        text_colour = rgb;
    }

    [[nodiscard]] std::uint32_t getTextColour() const noexcept
    {
        return text_colour;
    }

    // How many cells text with markup takes once printed
    // Walks through text with markup and calls `put` with each run of it in
    // one colour, as UTF-8, and that colour - and, if `put` takes it,
    // whether it is in italics: to draw it otherwise than in cells, in a
    // font of any width, say
    template <typename Put>
    void ForEachRun(std::string_view markup, std::uint32_t rgb, Put&& put) const
    {
        std::string run;
        std::uint32_t colour = rgb;
        bool italic = false;
        const auto flush = [&] {
            if constexpr (std::invocable<Put&, std::string_view, std::uint32_t, bool>) {
                put(std::string_view(run), colour, italic);
            } else {
                put(std::string_view(run), colour);
            }
        };

        ForEachStyledGlyph(markup, rgb, [&](char32_t glyph, std::uint32_t glyph_colour, bool glyph_italic) {
            if ((glyph_colour != colour || glyph_italic != italic) && !run.empty()) {
                flush();
                run.clear();
            }

            colour = glyph_colour;
            italic = glyph_italic;
            run += EncodeUTF8(glyph);
        });

        if (!run.empty()) {
            flush();
        }
    }

    // The tag of the colour text with markup ends in, as written, to begin
    // the next line of it with; none if it has none
    [[nodiscard]] std::string EndingTag(std::string_view markup) const
    {
        return LastTag(markup, {});
    }

    [[nodiscard]] std::size_t TextWidth(std::string_view markup) const
    {
        std::size_t width = 0;
        ForEachGlyph(markup, 0, [&width](char32_t, std::uint32_t) {
            ++width;
        });

        return width;
    }

    // Breaks text with markup into lines no wider than given, between
    // words. A line starts in the colour the one before it ended in, so a
    // colour carries on across the break. A word wider than the width has a
    // line of its own.
    [[nodiscard]] std::vector<std::string> WrapText(std::string_view markup, std::size_t width) const
    {
        std::vector<std::string> lines;
        std::string line;
        std::size_t current_width = 0;

        // The colour the lines so far ended in, as its tag
        std::string colour;
        std::size_t pos = 0;

        while (pos < markup.size()) {
            const std::size_t end = std::min(markup.find(' ', pos), markup.size());
            const std::string_view word = markup.substr(pos, end - pos);
            pos = end + 1;

            if (word.empty()) {
                continue;
            }

            const std::size_t word_width = TextWidth(word);

            if (!line.empty() && current_width + 1 + word_width > width) {
                lines.push_back(std::move(line));
                colour = LastTag(lines.back(), colour);
                line = colour;
                line.append(word);
                current_width = word_width;
            } else {
                if (line.empty()) {
                    line.assign(word);
                    current_width = word_width;
                } else {
                    line += ' ';
                    line.append(word);
                    current_width += 1 + word_width;
                }
            }
        }

        if (!line.empty()) {
            lines.push_back(std::move(line));
        }

        return lines;
    }

    [[nodiscard]] const SCell& At(std::size_t x, std::size_t y) const
    {
        if (x >= size.x || y >= size.y) {
            throw std::out_of_range(std::format("cell ({}, {}) is not on the screen", x, y));
        }

        return cells[y * size.x + x];
    }

    // Keeps drawing within a rectangle, e.g. a window's: what falls
    // outside it is dropped, as if it were off the screen
    void setClip(const SRect& rect)
    {
        clip = rect;
    }

    // Lets drawing go anywhere on the screen again
    void resetClip()
    {
        clip.reset();
    }

    // The active clip rectangle, if any
    [[nodiscard]] const std::optional<SRect>& getClip() const noexcept
    {
        return clip;
    }

    // Direct access to the underlying cell buffer
    [[nodiscard]] std::span<SCell> getCells() noexcept
    {
        return cells;
    }

    [[nodiscard]] std::span<const SCell> getCells() const noexcept
    {
        return cells;
    }

    // Draws a glyph directly by flat cell index without bounds checking.
    // Caller must ensure index < cells.size().
    void PutUnchecked(std::size_t index, char32_t glyph, std::uint32_t rgb, bool bold = false, bool inverse = false) noexcept
    {
        cells[index] = SCell{glyph < U' ' || glyph == U'\x7F' ? U' ' : glyph, rgb, bold, inverse};
    }

    // Draws a cell as it is, the ground under it too, by flat cell index
    // without bounds checking; a control code as a blank
    void PutCellUnchecked(std::size_t index, SCell cell) noexcept
    {
        if (cell.glyph < U' ' || cell.glyph == U'\x7F') {
            cell.glyph = U' ';
        }

        cells[index] = cell;
    }

    // Lays a colour on the ground under a cell, which shows where the
    // terminal draws in 24-bit colour; none (0) takes it away. Off the
    // screen or outside the clip rectangle nothing changes.
    void setBackground(std::size_t x, std::size_t y, std::uint32_t rgb)
    {
        if (x < size.x && y < size.y && (!clip || clip->Contains(x, y))) {
            cells[y * size.x + x].background = rgb & 0xFFFFFF;
        }
    }

    // Draws a glyph directly without bounds or clip checking.
    // Caller must ensure x < size.x and y < size.y, and respect any clipping.
    void PutUnchecked(std::size_t x, std::size_t y, char32_t glyph, std::uint32_t rgb, bool bold = false, bool inverse = false) noexcept
    {
        PutUnchecked(y * size.x + x, glyph, rgb, bold, inverse);
    }

    // Draws a glyph; off the screen or outside the clip rectangle it is
    // dropped. Control codes are drawn as blanks, so that they cannot reach
    // the terminal. Bold and inverse hold for the whole glyph.
    void Put(std::size_t x, std::size_t y, char32_t glyph, std::uint32_t rgb, bool bold = false, bool inverse = false)
    {
        if (x < size.x && y < size.y && (!clip || clip->Contains(x, y))) {
            PutUnchecked(x, y, glyph, rgb, bold, inverse);
        }
    }

    // Draws text with markup from (x, y) to the right, cut off at the edge
    // of the screen or the clip rectangle. Returns the column after the text.
    std::size_t Print(std::size_t x, std::size_t y, std::string_view markup, std::uint32_t rgb,
                      bool bold = false, bool inverse = false)
    {
        ForEachGlyph(markup, rgb, [&](char32_t glyph, std::uint32_t colour) {
            Put(x++, y, glyph, colour, bold, inverse);
        });

        return x;
    }

    std::size_t Print(std::size_t x, std::size_t y, std::string_view markup)
    {
        return Print(x, y, markup, text_colour);
    }

    // Prints text with markup from a character of it on, the ones before
    // left out, as when it is scrolled sideways, and no more than so many
    // characters of it, the rest cut off: what is printed is in the colour
    // the text has there
    std::size_t Print(std::size_t x, std::size_t y, std::string_view markup, std::size_t skip, std::uint32_t rgb,
                      bool bold = false, bool inverse = false, std::size_t width = std::numeric_limits<std::size_t>::max())
    {
        std::size_t skipped = 0;
        std::size_t printed = 0;

        ForEachGlyph(markup, rgb, [&](char32_t glyph, std::uint32_t colour) {
            if (skipped < skip) {
                ++skipped;
                return;
            }

            if (printed < width) {
                Put(x++, y, glyph, colour, bold, inverse);
                ++printed;
            }
        });

        return x;
    }

    // Everything needed to show the whole screen on a terminal, from the
    // top left corner. Colours go out as 24-bit values or as the nearest
    // of 256, and only when they change, which keeps a frame small enough
    // to be written at once; bold and inverse likewise, as escape sequences
    // of their own, and the cells' backgrounds, in 24-bit colour only. When a previous displayed screen is supplied, only
    // changed cells are emitted; a size change forces a complete redraw.
    void Compose(std::string& out, bool true_color, const CScreen* previous = nullptr) const
    {
        if (previous) {
            Compose(out, true_color, previous->size, previous->cells);
        } else {
            ComposeOver(out, true_color, nullptr);
        }
    }

    // The same, with what the terminal shows given as the cells of a screen
    // of a size, e.g. as kept by a CDisplay: cells of another size, or too
    // few for it, bring a complete redraw
    void Compose(std::string& out, bool true_color, Size previous_size, std::span<const SCell> previous_cells) const
    {
        const bool matches = previous_size == size && previous_cells.size() == cells.size();
        ComposeOver(out, true_color, matches ? previous_cells.data() : nullptr);
    }

    [[nodiscard]] std::string Compose(bool true_color, const CScreen* previous = nullptr) const
    {
        std::string out;
        Compose(out, true_color, previous);
        return out;
    }

private:
    // Composes the frame over the cells the terminal shows, as many as this
    // screen has, or over a terminal that shows nothing known, given none
    void ComposeOver(std::string& out, bool true_color, const SCell* shown) const
    {
        out.clear();

        if (shown && std::equal(cells.begin(), cells.end(), shown)) {
        return;
    }

    const bool incremental = shown != nullptr;
    const std::size_t reserve_bytes = incremental ? (size.x * size.y * 3 + 64) :
                                      (size.x * size.y * (true_color ? 12 : 6) + 64);

        if (out.capacity() < reserve_bytes) {
            out.reserve(reserve_bytes);
        }

        out += "\x1b[?2026h";

        std::optional<std::uint32_t> current;
        bool bold = false;
        bool inverse = false;

        // The background written last, none (0) for the terminal's own; a
        // cell's own, where there is one to write: in 24-bit colour, and
        // not for an inverse cell, whose colour is its background
        std::uint32_t ground = 0;
        const auto ground_of = [true_color](const SCell & cell) -> std::uint32_t {
            return true_color && !cell.inverse ? cell.background : 0;
        };
        constexpr std::size_t npos = std::numeric_limits<std::size_t>::max();
        std::size_t cursor_x = npos;
        std::size_t cursor_y = npos;

        const auto resolve_colour = [true_color](std::uint32_t rgb) -> std::uint32_t {
            return true_color ? rgb : static_cast<std::uint32_t>(stc::rgb_fg(rgb).code);
        };

        const auto emit_cell = [&](std::size_t x, std::size_t y, const SCell & cell) {
            if (cursor_y != y || cursor_x != x) {
                bool coalesced = false;

                if (incremental && cursor_y == y && cursor_x < x && x - cursor_x <= 4) {
                    coalesced = true;

                    for (std::size_t gx = cursor_x; gx < x; ++gx) {
                        const SCell& gap = cells[y * size.x + gx];

                        if (gap.glyph < U' ' || gap.glyph >= 0x7F || gap.bold != bold || gap.inverse != inverse ||
                                ground_of(gap) != ground ||
                                ((gap.glyph != U' ' || gap.inverse) && (!current || resolve_colour(gap.rgb) != *current))) {
                            coalesced = false;
                            break;
                        }
                    }

                    if (coalesced) {
                        for (std::size_t gx = cursor_x; gx < x; ++gx) {
                            out += static_cast<char>(cells[y * size.x + gx].glyph);
                        }

                        cursor_x = x;
                    }
                }

                if (!coalesced) {
                    MoveCursor(out, cursor_x, cursor_y, x, y);
                }
            }

            const bool bold_changed = (cell.bold != bold);
            const bool inverse_changed = (cell.inverse != inverse);

            // An inverse space is a filled cell, so it needs its colour
            // even though no glyph is written
            const bool has_colour = (cell.glyph != U' ' || cell.inverse);
            const std::uint32_t resolved = has_colour ? resolve_colour(cell.rgb) : 0;
            const bool need_colour = has_colour && (!current || resolved != *current);
            const std::uint32_t cell_ground = ground_of(cell);
            const bool ground_changed = cell_ground != ground;

            if (bold_changed || inverse_changed || need_colour || ground_changed) {
                char buf[64];
                char* p = buf;
                *p++ = '\x1b';
                *p++ = '[';
                bool sep = false;

                if (bold_changed) {
                    if (cell.bold) {
                        *p++ = '1';
                    } else {
                        *p++ = '2';
                        *p++ = '2';
                    }

                    bold = cell.bold;
                    sep = true;
                }

                if (inverse_changed) {
                    if (sep) {
                        *p++ = ';';
                    }

                    if (cell.inverse) {
                        *p++ = '7';
                    } else {
                        *p++ = '2';
                        *p++ = '7';
                    }

                    inverse = cell.inverse;
                    sep = true;
                }

                if (need_colour) {
                    if (sep) {
                        *p++ = ';';
                    }

                    *p++ = '3';
                    *p++ = '8';
                    *p++ = ';';

                    if (true_color) {
                        *p++ = '2';
                        *p++ = ';';
                        p = AppendByte(p, (cell.rgb >> 16) & 0xFF);
                        *p++ = ';';
                        p = AppendByte(p, (cell.rgb >> 8) & 0xFF);
                        *p++ = ';';
                        p = AppendByte(p, cell.rgb & 0xFF);
                    } else {
                        *p++ = '5';
                        *p++ = ';';
                        p = AppendByte(p, static_cast<unsigned>(resolved));
                    }

                    current = resolved;
                    sep = true;
                }

                if (ground_changed) {
                    if (sep) {
                        *p++ = ';';
                    }

                    *p++ = '4';

                    if (cell_ground == 0) {
                        *p++ = '9';
                    } else {
                        *p++ = '8';
                        *p++ = ';';
                        *p++ = '2';
                        *p++ = ';';
                        p = AppendByte(p, (cell_ground >> 16) & 0xFF);
                        *p++ = ';';
                        p = AppendByte(p, (cell_ground >> 8) & 0xFF);
                        *p++ = ';';
                        p = AppendByte(p, cell_ground & 0xFF);
                    }

                    ground = cell_ground;
                }

                *p++ = 'm';
                out.append(buf, static_cast<std::size_t>(p - buf));
            }

            AppendUTF8(out, cell.glyph);
            cursor_x = x + 1;
        };

        for (std::size_t y = 0; y < size.y; ++y) {
        const std::size_t row_start = y * size.x;
        std::size_t trim_end = size.x;

        while (trim_end > 0) {
                const SCell& tail = cells[row_start + trim_end - 1];

                if (tail.glyph != U' ' || tail.inverse || ground_of(tail) != 0) {
                    break;
                }

                --trim_end;
            }

            for (std::size_t x = 0; x < trim_end; ++x) {
                const SCell& cell = cells[row_start + x];

                if (incremental && cell == shown[row_start + x]) {
                    continue;
                }

                emit_cell(x, y, cell);
            }

            if (trim_end < size.x) {
                std::size_t trailing_to_emit = size.x - trim_end;

                if (incremental) {
                    trailing_to_emit = 0;

                    for (std::size_t x = trim_end; x < size.x; ++x) {
                        if (cells[row_start + x] != shown[row_start + x]) {
                            ++trailing_to_emit;
                        }
                    }
                }

                if (trailing_to_emit > (inverse ? 8u : 3u)) {
                    if (cursor_y != y || cursor_x != trim_end) {
                        MoveCursor(out, cursor_x, cursor_y, trim_end, y);
                    }

                    if (inverse) {
                        out += "\x1b[27m";
                        inverse = false;
                    }

                    // (erased cells take the background written last)
                    if (ground != 0) {
                        out += "\x1b[49m";
                        ground = 0;
                    }

                    // ECH is bounded by this screen's width, unlike EL,
                    // which would erase the rest of a wider terminal.
                    char buf[24];
                    char* p = buf;
                    *p++ = '\x1b';
                    *p++ = '[';
                    p = AppendUInt(p, size.x - trim_end);
                    *p++ = 'X';
                    out.append(buf, static_cast<std::size_t>(p - buf));
                } else if (trailing_to_emit > 0) {
                    for (std::size_t x = trim_end; x < size.x; ++x) {
                        const SCell& cell = cells[row_start + x];

                        if (incremental && cell == shown[row_start + x]) {
                            continue;
                        }

                        emit_cell(x, y, cell);
                    }
                }
            }
        }

        out += "\x1b[0m\x1b[?2026l";
    }
};

} // namespace RL
