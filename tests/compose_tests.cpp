// Tests of what RTUI's rtui.screen sends to a terminal, and of
// rtui.display: what goes out, played on a terminal of its own, has to
// show the screen, whether it is all of it or only what changed

import rtui.display;
import rtui.screen;
import rtui.utf8;
import rltests.check;
import stc;
import std;

using RL::tests::Check;

namespace
{

// A cell as a terminal shows it: no colour of its own is the terminal's
struct SShownCell {
    char32_t glyph = U' ';
    std::optional<std::uint32_t> colour;
    bool bold = false;
    bool inverse = false;
};

// A terminal of the kind that frames are sent to, as strict as can be: it
// knows the escape sequences CScreen sends and nothing else, and tells of
// the first thing it is sent that it does not know, or that a terminal
// would take some other way than meant.
class CVirtualTerminal
{
private:
    RL::Size size;
    std::vector<SShownCell> cells;

    // The cursor; past the last column after a glyph was written there,
    // until the next one wraps to the next line
    std::size_t x = 0;
    std::size_t y = 0;
    bool wrap_pending = false;

    std::optional<std::uint32_t> colour;
    bool bold = false;
    bool inverse = false;
    bool synchronized = false;

    unsigned resizes = 0;
    int writes = 0;
    std::string error;

    void Fail(std::string what)
    {
        if (error.empty()) {
            error = std::move(what);
        }
    }

    void Erase(std::size_t from, std::size_t count)
    {
        if (inverse) {
            Fail("erasing while inverse is on, which terminals fill each their own way");
        }

        const std::size_t end = std::min(size.x, from + count);

        for (std::size_t column = from; column < end; ++column) {
            cells[y * size.x + column] = SShownCell{};
        }
    }

    void Graphics(const std::vector<unsigned>& params)
    {
        if (params.empty()) {
            colour.reset();
            bold = inverse = false;
            return;
        }

        for (std::size_t i = 0; i < params.size(); ++i) {
            switch (params[i]) {
            case 0:
                colour.reset();
                bold = inverse = false;
                break;

            case 1:
                bold = true;
                break;

            case 22:
                bold = false;
                break;

            case 7:
                inverse = true;
                break;

            case 27:
                inverse = false;
                break;

            case 38:
                if (i + 4 < params.size() && params[i + 1] == 2) {
                    if (params[i + 2] > 255 || params[i + 3] > 255 || params[i + 4] > 255) {
                        Fail("a colour channel above 255");
                    }

                    colour = (params[i + 2] << 16) | (params[i + 3] << 8) | params[i + 4];
                    i += 4;
                } else if (i + 2 < params.size() && params[i + 1] == 5) {
                    if (params[i + 2] > 255) {
                        Fail("a colour above 255 of 256");
                    }

                    colour = params[i + 2];
                    i += 2;
                } else {
                    Fail("a colour of a kind not known");
                    return;
                }

                break;

            default:
                Fail(std::format("graphics rendition {} not known", params[i]));
                return;
            }
        }
    }

    // Plays an escape sequence from just after its ESC; returns its length
    std::size_t Escape(std::string_view text)
    {
        if (text.empty() || text[0] != '[') {
            Fail("an escape that is no control sequence");
            return text.size();
        }

        std::size_t pos = 1;
        const bool is_private = pos < text.size() && text[pos] == '?';
        pos += is_private;

        std::vector<unsigned> params;
        std::optional<unsigned> number;

        while (pos < text.size() && ((text[pos] >= '0' && text[pos] <= '9') || text[pos] == ';')) {
            if (text[pos] == ';') {
                params.push_back(number.value_or(0));
                number.reset();
            } else {
                number = number.value_or(0) * 10 + static_cast<unsigned>(text[pos] - '0');
            }

            ++pos;
        }

        if (number || !params.empty()) {
            params.push_back(number.value_or(0));
        }

        if (pos >= text.size()) {
            Fail("a control sequence cut off");
            return text.size();
        }

        const char final_byte = text[pos];
        const auto param = [&](std::size_t index) -> std::size_t {
            return index < params.size() && params[index] > 0 ? params[index] : 1;
        };

        if (is_private) {
            if (params != std::vector<unsigned> {2026} || (final_byte != 'h' && final_byte != 'l')) {
                Fail("a private mode not known");
            } else if ((final_byte == 'h') == synchronized) {
                Fail("synchronized output begun or ended twice");
            } else {
                synchronized = final_byte == 'h';
            }

            return pos + 1;
        }

        switch (final_byte) {
        case 'H':
            if (param(0) > size.y || param(1) > size.x) {
                Fail("the cursor moved off the terminal");
            }

            y = std::min(param(0), size.y) - 1;
            x = std::min(param(1), size.x) - 1;
            wrap_pending = false;
            break;

        case 'C':
            if (x + param(0) >= size.x) {
                Fail("the cursor moved forward past the last column");
            }

            x = std::min(x + param(0), size.x - 1);
            wrap_pending = false;
            break;

        case 'X':
            Erase(x, param(0));
            break;

        case 'K':
            if (!params.empty() && params[0] != 0) {
                Fail("erasing in line other than to its end");
            }

            Erase(x, size.x - x);
            break;

        case 'm':
            Graphics(params);
            break;

        default:
            Fail(std::format("control sequence ending in '{}' not known", final_byte));
            break;
        }

        return pos + 1;
    }

    void Glyph(char32_t glyph)
    {
        if (glyph < U' ' || glyph == U'\x7F') {
            Fail("a control code written as text");
            return;
        }

        if (wrap_pending) {
            // Composing never means to wrap: what follows the last column
            // would end up a line further down, or scroll the terminal
            Fail("a glyph written past the last column");
            wrap_pending = false;
            x = 0;
            ++y;

            if (y >= size.y) {
                y = size.y - 1;
            }
        }

        cells[y * size.x + x] = SShownCell{glyph, colour, bold, inverse};

        if (x + 1 < size.x) {
            ++x;
        } else {
            wrap_pending = true;
        }
    }

public:
    // Full of a glyph, as if something else were left on it
    CVirtualTerminal(RL::Size a_size, char32_t fill = U'~')
        : size(a_size), cells(a_size.x * a_size.y, SShownCell{fill, std::nullopt, false, false})
    {
    }

    void Write(std::string_view text)
    {
        ++writes;
        std::size_t pos = 0;

        while (pos < text.size()) {
            if (text[pos] == '\x1b') {
                pos += 1 + Escape(text.substr(pos + 1));
                continue;
            }

            const RL::SDecodedUTF8 decoded = RL::DecodeUTF8(text.substr(pos));

            if (!decoded.complete) {
                Fail("UTF-8 cut off");
                break;
            }

            Glyph(decoded.code_point);
            pos += decoded.length;
        }

        if (synchronized) {
            Fail("a frame left synchronized output on");
        }

        if (colour || bold || inverse) {
            Fail("a frame left its colour or attributes on");
        }
    }

    [[nodiscard]] unsigned getResizeCount() const noexcept
    {
        return resizes;
    }

    // Changes size, keeping nothing of what it showed but a glyph all over,
    // as a terminal that reflows its lines might leave it
    void Resize(RL::Size a_size, char32_t fill = U'~')
    {
        size = a_size;
        cells.assign(size.x * size.y, SShownCell{fill, std::nullopt, false, false});
        x = y = 0;
        wrap_pending = false;
        ++resizes;
    }

    [[nodiscard]] int Writes() const noexcept
    {
        return writes;
    }

    [[nodiscard]] const std::string& Error() const noexcept
    {
        return error;
    }

    // Whether it shows a screen from its top left corner, all that can be
    // seen of it, and what is beside the screen as it was before; if not,
    // where not
    [[nodiscard]] std::string Differences(const RL::CScreen& screen, bool true_color, char32_t beside = U'~') const
    {
        const RL::Size screen_size = screen.getSize();

        for (std::size_t row = 0; row < size.y; ++row) {
            for (std::size_t column = 0; column < size.x; ++column) {
                const SShownCell& is = cells[row * size.x + column];

                if (row >= screen_size.y || column >= screen_size.x) {
                    if (is.glyph != beside) {
                        return std::format("({}, {}) beside the screen was written to", column, row);
                    }

                    continue;
                }

                const RL::SCell& meant = screen.At(column, row);

                // A blank is a blank in any colour, bold or not
                if (meant.glyph == U' ' && !meant.inverse) {
                    if (is.glyph != U' ' || is.inverse) {
                        return std::format("({}, {}) is not blank", column, row);
                    }

                    continue;
                }

                const std::uint32_t meant_colour = true_color ? std::uint32_t{meant.rgb} :
                                                   static_cast<std::uint32_t>(stc::rgb_fg(meant.rgb).code);

                if (is.glyph != meant.glyph) {
                    return std::format("({}, {}) shows U+{:04X}, not U+{:04X}", column, row,
                                       static_cast<std::uint32_t>(is.glyph), static_cast<std::uint32_t>(meant.glyph));
                }

                if (is.inverse != meant.inverse || (meant.glyph != U' ' && is.bold != meant.bold)) {
                    return std::format("({}, {}) is not as bold or inverse as meant", column, row);
                }

                if (is.colour != meant_colour) {
                    return std::format("({}, {}) shows colour {:06x}, not {:06x}", column, row,
                                       is.colour.value_or(0xFFFFFFFF), meant_colour);
                }
            }
        }

        return {};
    }
};

// Numbers from a seed, the same on every standard library
class CDraws
{
private:
    std::mt19937 engine;

public:
    explicit CDraws(std::uint32_t seed) : engine(seed) {}

    std::size_t Below(std::size_t n)
    {
        return static_cast<std::size_t>(engine() % n);
    }

    bool OneIn(std::size_t n)
    {
        return Below(n) == 0;
    }
};

// Colours alike and unlike: some of them the same of 256, some next to
// each other, some far apart
constexpr std::array<std::uint32_t, 8> colours = {
    0x0000FE, 0x0000FF, 0xC0C0C0, 0x123456, 0x808080, 0xFFD24A, 0x3B6327, 0x000000
};

constexpr std::array<char32_t, 8> glyphs = {U' ', U' ', U' ', U'a', U'b', U'#', U'♣', U'ä'};

RL::SCell RandomCell(CDraws& draws)
{
    return RL::SCell{
        glyphs[draws.Below(glyphs.size())],
        draws.OneIn(5) ? static_cast<std::uint32_t>(draws.Below(0x1000000)) : colours[draws.Below(colours.size())],
        draws.OneIn(4),
        draws.OneIn(6)
    };
}

// A change from one frame to the next, as drawing makes them: a few cells,
// a run of them, a row cut short, or the whole screen drawn anew
void Change(RL::CScreen& screen, CDraws& draws)
{
    const RL::Size size = screen.getSize();
    const std::span<RL::SCell> cells = screen.getCells();

    switch (draws.Below(5)) {
    case 0:
        for (std::size_t n = draws.Below(4) + 1; n > 0; --n) {
            cells[draws.Below(cells.size())] = RandomCell(draws);
        }

        break;

    case 1: {
        const std::size_t row = draws.Below(size.y);
        const std::size_t from = draws.Below(size.x);
        const RL::SCell cell = RandomCell(draws);

        for (std::size_t column = from; column < size.x && column < from + draws.Below(12) + 1; ++column) {
            cells[row * size.x + column] = RL::SCell{draws.OneIn(3) ? U' ' : U'x', cell.rgb, cell.bold, cell.inverse};
        }

        break;
    }

    case 2: {
        const std::size_t row = draws.Below(size.y);

        for (std::size_t column = draws.Below(size.x); column < size.x; ++column) {
            cells[row * size.x + column] = draws.OneIn(8) ? RandomCell(draws) : RL::SCell{};
        }

        break;
    }

    case 3:

        // Blanks only in another colour or bold, which shows as nothing
        for (RL::SCell& cell : cells) {
            if (cell.glyph == U' ' && !cell.inverse && draws.OneIn(3)) {
                cell.rgb = colours[draws.Below(colours.size())];
                cell.bold = draws.OneIn(2);
            }
        }

        break;

    default:
        for (RL::SCell& cell : cells) {
            cell = RandomCell(draws);
        }

        break;
    }
}

// Plays frames composed in turn, each over the one before, on a terminal,
// in a mode of colour; tells of the first that the terminal does not show
// as meant
void PlayFrames(RL::Size size, std::size_t extra_columns, bool true_color, std::uint32_t seed, int frames)
{
    CDraws draws(seed);
    RL::CScreen screen(size);

    for (RL::SCell& cell : screen.getCells()) {
        cell = RandomCell(draws);
    }

    CVirtualTerminal terminal(RL::Size(size.x + extra_columns, size.y));
    terminal.Write(screen.Compose(true_color));
    const std::string what = std::format("{}x{} (+{}), {} colour, seed {}", size.x, size.y, extra_columns,
                                         true_color ? "24-bit" : "256", seed);

    std::string differences = terminal.Differences(screen, true_color);
    Check(terminal.Error().empty() && differences.empty(),
          std::format("a whole frame shows the screen, {}: {}{}", what, terminal.Error(), differences));

    for (int frame = 1; frame <= frames && differences.empty() && terminal.Error().empty(); ++frame) {
        const RL::CScreen before = screen;
        Change(screen, draws);
        terminal.Write(screen.Compose(true_color, &before));
        differences = terminal.Differences(screen, true_color);
        Check(terminal.Error().empty() && differences.empty(),
              std::format("frame {} over the one before shows the screen, {}: {}{}", frame, what, terminal.Error(),
                          differences));
    }
}

} // namespace

void TestComposeReplay()
{
    // Screens narrow and wide, a single cell and a single row or column;
    // some on a terminal as wide, some on a wider one, whose columns beside
    // the screen nothing may touch
    const std::array<RL::Size, 7> sizes = {
        RL::Size(1, 1), RL::Size(5, 1), RL::Size(1, 4), RL::Size(7, 3), RL::Size(16, 5), RL::Size(40, 6), RL::Size(80, 3)
    };

    std::uint32_t seed = 1;

    for (const bool true_color : {
                true, false
            }) {
        for (const RL::Size size : sizes) {
            for (const std::size_t extra : {
                        std::size_t{0}, std::size_t{3}
                    }) {
                for (int run = 0; run < 6; ++run) {
                    PlayFrames(size, extra, true_color, seed++, 40);
                }
            }
        }
    }

    // A blank screen over one full of glyphs, and back, cell by cell
    for (const bool true_color : {
                true, false
            }) {
        RL::CScreen full(RL::Size(20, 2));
        full.Print(0, 0, "<#ffd24a>abcdefghijklmnopqrst");
        full.Put(19, 1, U' ', 0x123456, false, true);
        const RL::CScreen blank(RL::Size(20, 2));

        CVirtualTerminal terminal(RL::Size(23, 2));
        terminal.Write(full.Compose(true_color));
        terminal.Write(blank.Compose(true_color, &full));
        Check(terminal.Error().empty() && terminal.Differences(blank, true_color).empty(),
              "a blank screen over a full one shows blank");
        terminal.Write(full.Compose(true_color, &blank));
        Check(terminal.Error().empty() && terminal.Differences(full, true_color).empty(),
              "a full screen over a blank one shows full");
    }
}

void TestDisplay()
{
    RL::CScreen screen(RL::Size(10, 3));
    screen.Print(0, 0, "<#ffd24a>Rogue");
    screen.Print(2, 2, "Valley");

    CVirtualTerminal terminal(RL::Size(10, 3));
    RL::CDisplay display(true);
    Check(display.isTrueColor(), "a display keeps its mode of colour");

    display.Show(terminal, screen);
    Check(terminal.Writes() == 1 && terminal.Differences(screen, true).empty(), "the first screen goes out whole");

    display.Show(terminal, screen);
    Check(terminal.Writes() == 1, "a screen as shown already writes nothing");

    screen.Put(4, 1, U'x', 0x123456);
    display.Show(terminal, screen);
    Check(terminal.Writes() == 2 && terminal.Differences(screen, true).empty(), "a change goes out");

    // Something else wrote to the terminal, as the display is told
    terminal.Write("\x1b[1;1Hzzz");
    display.Invalidate();
    display.Show(terminal, screen);
    Check(terminal.Differences(screen, true).empty(), "after Invalidate() the screen goes out whole");

    // A resize to the same size, as when the terminal was made smaller and
    // then larger again between two frames, its lines reflowed meanwhile
    terminal.Resize(RL::Size(10, 3), U'?');
    display.Show(terminal, screen);
    Check(terminal.Differences(screen, true).empty(), "after a resize the screen goes out whole, even at the same size");

    // A screen of another size, on a terminal resized to it
    RL::CScreen wider(RL::Size(12, 3));
    wider.Print(0, 1, "wider");
    terminal.Resize(RL::Size(12, 3));
    display.Show(terminal, wider);
    Check(terminal.Differences(wider, true).empty(), "a screen of another size goes out whole");

    // A screen of another size without a resize told, as at the start of
    // a sleep drawn on a screen of its own
    RL::CScreen narrower(RL::Size(8, 3));
    narrower.Print(0, 0, "narrow");
    CVirtualTerminal same(RL::Size(12, 3), U' ');
    RL::CDisplay other(false);
    other.Show(same, wider);
    other.Show(same, narrower);
    Check(same.Error().empty() && same.Differences(narrower, false, U' ').empty(),
          "a smaller screen is composed whole, not over the larger one");

    Check(terminal.Error().empty(), std::format("the display sends only what a terminal knows: {}", terminal.Error()));
}
