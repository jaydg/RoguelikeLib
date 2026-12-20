//////////////////////////////////////////////////////////////////////////
// Content
//
// What a window shows, described rather than drawn: paragraphs of text and
// tables, in the colour markup of rtui.screen; flows of words, some of them
// links to click; single rows; a line to type in; lists to choose from;
// rules between parts; parts side by side or one above another; and parts
// that scroll. Whoever
// draws it lays it out in the room there is: in the cells of a terminal,
// which LayOutCells() and PaintCells() do, or in pixels in a font of any
// width, so that one description serves both. Nothing in it counts on a
// monospaced font: text is wrapped by whoever draws it, and columns are
// aligned by them, not by padding with spaces.
//////////////////////////////////////////////////////////////////////////

module;

export module rtui.content;

export import rtui.listing;
export import rtui.mouse;
export import rtui.screen;
import std;

export namespace RL
{

/// Text, wrapped to the width there is; empty, an empty line.
struct SParagraph {
    std::string markup;
};

/// A column of a table: how wide it is at least, in cells, where text is
/// drawn in cells - one wider is not cut short, but pushes the columns
/// after it on; whether its text keeps to its right edge; and how many
/// cells are left free before it.
struct SColumn {
    std::size_t cells = 0;
    bool right = false;
    std::size_t gap = 0;
};

/// Rows of text in columns. The last column takes what room is left and
/// wraps its text in it; the rows of its other columns stand by the first
/// line of it. What clicking a row stands for, a link, row by row: a row
/// past the end of them, or with none, stands for nothing. The row chosen,
/// if one is, shown inverse the whole width, every line of it, as a list
/// shows what is selected; and a mark to find it by, an anchor, for a part
/// that scrolls to bring it into sight.
struct STable {
    std::vector<SColumn> columns;
    std::vector<std::vector<std::string>> rows;
    std::vector<std::optional<std::string>> links = {};
    std::optional<std::size_t> chosen = std::nullopt;
    std::optional<std::size_t> anchor = std::nullopt;
};

/// A list to choose from, which keeps what is selected and how far it is
/// scrolled itself; it takes all the room left below what comes before it.
struct SList {
    CList* list = nullptr;
};

/// A line between parts: upright in a part one cell wide, which it runs
/// the length of, else across, a row of its own; faint, or in the colour
/// of text.
struct SRule {
    bool faint = false;
};

/// A word of a flow, as markup: whether it follows the word before
/// without a space, like a full stop after a keyword; whether it only sets
/// apart the words before and after it, like a dot between words, and is
/// left out where a row breaks; what clicking it stands for, a link; a
/// mark to find it by, an anchor, the same for the words of one name; and
/// whether it is shown inverse, as chosen - with the space before it, if
/// the word before it is too, and of its anchor.
struct SWord {
    std::string markup;
    bool joined = false;
    bool separator = false;
    std::optional<std::string> link = std::nullopt;
    std::optional<std::size_t> anchor = std::nullopt;
    bool inverse = false;
};

/// Words laid out in rows, a space between two, wrapped between words: a
/// word joined to the one before it goes to the next row with it, if it
/// does not fit.
struct SFlow {
    std::vector<SWord> words;
};

/// A row of text, cut off at the edge rather than wrapped: set in so many
/// cells, or kept to the right edge; shown inverse the whole width, as
/// chosen; what clicking anywhere on it stands for; and a mark to find it
/// by, an anchor.
struct SRow {
    std::string markup;
    std::size_t indent = 0;
    bool right = false;
    bool highlight = false;
    std::optional<std::string> link = std::nullopt;
    std::optional<std::size_t> anchor = std::nullopt;
};

/// A line to type in: a prompt, as markup; what is typed, as it is, in a
/// colour of its own if it is given one, as markup ("<value>"); and where
/// the next character goes - by default a bold underscore in the colour of
/// text, or markup of its own.
struct SInput {
    std::string prompt;
    std::string text;
    std::string style = {};
    std::optional<std::string> caret = std::nullopt;
};

/// How far a part that scrolls is scrolled, kept from one drawing to the
/// next: its first row shown, how many rows there are and how many show;
/// following its last row, while scrolled to it, if it is told so; and an
/// anchor to bring into sight the next time it is drawn.
class CScroll
{
private:
    std::size_t first = 0;
    std::size_t rows = 0;
    std::size_t room = 0;
    bool follows = false;

public:
    std::optional<std::size_t> reveal;

    explicit CScroll(bool a_follows = false) : follows(a_follows) {}

    /// The first row shown when scrolled as far down as it goes.
    [[nodiscard]] std::size_t Last() const
    {
        return rows > room ? rows - room : 0;
    }

    /// Laid out anew: so many rows, so many of them showing.
    void Lay(std::size_t a_rows, std::size_t a_room)
    {
        const bool latest = follows && first >= Last();
        rows = a_rows;
        room = a_room;
        first = latest ? Last() : std::min(first, Last());
    }

    /// Scrolled by so many rows, back with fewer than none.
    void ScrollBy(std::int64_t by)
    {
        const std::size_t steps = static_cast<std::size_t>(by < 0 ? -by : by);
        first = by < 0 ? first - std::min(first, steps) : std::min(first + steps, Last());
    }

    void setFirst(std::size_t row)
    {
        first = std::min(row, Last());
    }

    /// To the first row, or the last, with the next drawing as well.
    void ToFirst()
    {
        first = 0;
    }

    void ToLast()
    {
        first = std::numeric_limits<std::size_t>::max();
    }

    [[nodiscard]] std::size_t getFirst() const
    {
        return first;
    }

    [[nodiscard]] std::size_t getRows() const
    {
        return rows;
    }

    [[nodiscard]] std::size_t getRoom() const
    {
        return room;
    }
};

struct SPart;

/// Parts side by side (`across`) or one above another, taking all the
/// room left below what comes before them.
struct SSplit {
    bool across = false;
    std::vector<SPart> parts;
};

struct SScroll;

/// A picture the program draws itself, by its name, in the room left
/// below what comes before it, where content is drawn in pixels (see
/// CSdlConsole::SetPictures()). Where it is drawn in cells, the room is
/// left empty.
struct SPicture {
    std::string name;
    /// Drawn over the whole of the window within its frame rather than in
    /// the room left, and the frame laid over it again, so that the frame
    /// cuts it off: for a window that shows the picture alone
    bool framed = false;
};

using SBlock = std::variant<SParagraph, STable, SFlow, SRow, SInput, SList, SRule, SSplit, SScroll, SPicture>;

/// What a window shows, one block below another.
using SContent = std::vector<SBlock>;

/// A part of a split, and how much of it: so many cells, where text is
/// drawn in cells; so many per cent of the split; the smaller of the two,
/// given both; as much as its content takes, `fit`; or, given none, a
/// share of what the others leave. A part that would leave the others
/// fewer cells than `leaves` is left out.
struct SPart {
    std::size_t cells = 0;
    unsigned percent = 0;
    SContent content;
    bool fit = false;
    std::size_t leaves = 0;
};

/// Content that scrolls in the room left below what comes before it, as
/// far as its state says.
struct SScroll {
    CScroll* state = nullptr;
    SContent content;
};

/// Where a link or an anchor was drawn last, on the screen.
struct SHit {
    SRect area;
    std::optional<std::string> link;
    std::optional<std::size_t> anchor;

    // Where it is in pixels, where it was drawn in them: its cells are
    // then only as near as cells come to it, overlapping its neighbours'
    struct SPixels {
        float x = 0;
        float y = 0;
        float w = 0;
        float h = 0;
    };

    std::optional<SPixels> pixels;

    // Whether it is where the mouse is, in a cell and, if it is known, at
    // a point: by its pixels where both have them, or else by its cells
    [[nodiscard]] bool IsAt(Position cell, const std::optional<SPoint>& point) const
    {
        if (pixels && point) {
            return point->x >= pixels->x && point->x < pixels->x + pixels->w &&
                   point->y >= pixels->y && point->y < pixels->y + pixels->h;
        }

        return area.Contains(cell);
    }
};

/// The words of a flow in rows no wider than given, by their places in it.
[[nodiscard]] std::vector<std::vector<std::size_t>> FlowRows(const CScreen& screen, const std::vector<SWord>& words,
                                                             std::size_t width)
{
    std::vector<std::vector<std::size_t>> rows(1);
    std::size_t used = 0;

    for (std::size_t index = 0; index < words.size(); ++index) {
        const SWord& word = words[index];
        const std::size_t length = screen.TextWidth(word.markup);
        const std::size_t gap = word.joined ? 0 : 1;

        if (word.separator && (used == 0 || used + gap + length > width)) {
            continue;
        }

        if (used > 0 && used + gap + length > width) {
            if (word.joined && rows.back().size() > 1) {
                const std::size_t before = rows.back().back();
                rows.back().pop_back();
                used = screen.TextWidth(words[before].markup);
                rows.emplace_back(1, before);
            } else {
                if (words[rows.back().back()].separator) {
                    rows.back().pop_back();
                }

                rows.emplace_back();
                used = 0;
            }
        }

        used += (used > 0 ? gap : 0) + length;
        rows.back().push_back(index);
    }

    return rows;
}

/// The content laid out in cells, `width` of them wide: a line of markup
/// for each row, as CScreen::Print() takes it.
[[nodiscard]] std::vector<std::string> LayOutCells(const CScreen& screen, const SContent& content, std::size_t width)
{
    std::vector<std::string> lines;

    for (const SBlock& block : content) {
        // Only paragraphs and tables are lines of markup: the rest is drawn,
        // by PaintCells()
        if (!std::holds_alternative<SParagraph>(block) && !std::holds_alternative<STable>(block)) {
            continue;
        }

        if (const auto* paragraph = std::get_if<SParagraph>(&block)) {
            if (paragraph->markup.empty()) {
                lines.emplace_back();
                continue;
            }

            for (std::string& line : screen.WrapText(paragraph->markup, width)) {
                lines.push_back(std::move(line));
            }

            continue;
        }

        const STable& table = std::get<STable>(block);

        if (table.columns.empty()) {
            continue;
        }

        for (const std::vector<std::string>& row : table.rows) {
            std::string first;
            std::size_t used = 0;

            // The columns before the last, each padded to its width
            for (std::size_t column = 0; column + 1 < table.columns.size(); ++column) {
                const SColumn& shape = table.columns[column];
                const std::string_view text = column < row.size() ? std::string_view(row[column]) : std::string_view();
                const std::size_t wide = screen.TextWidth(text);
                const std::size_t padding = shape.cells > wide ? shape.cells - wide : 0;

                first.append(shape.gap, ' ');

                if (shape.right) {
                    first.append(padding, ' ');
                    first += text;
                } else {
                    first += text;
                    first.append(padding, ' ');
                }

                used += shape.gap + wide + padding;
            }

            // The last, wrapped in what is left, below the first line
            // indented as far as the others reach
            const SColumn& last = table.columns.back();
            const std::size_t indent = used + last.gap;
            const std::size_t room = width > indent ? width - indent : 1;
            const std::string_view text = table.columns.size() - 1 < row.size() ? std::string_view(row.back()) :
                                          std::string_view();
            std::vector<std::string> wrapped = text.empty() ? std::vector<std::string> {} : screen.WrapText(text, room);

            if (last.right && wrapped.size() == 1) {
                const std::size_t wide = screen.TextWidth(wrapped.front());
                wrapped.front().insert(0, std::string(last.cells > wide ? last.cells - wide : 0, ' '));
            }

            first.append(last.gap, ' ');
            lines.push_back(first + (wrapped.empty() ? std::string() : wrapped.front()));

            for (std::size_t index = 1; index < wrapped.size(); ++index) {
                lines.push_back(std::string(indent, ' ') + wrapped[index]);
            }
        }
    }

    return lines;
}

/// How many rows content takes in cells, `width` of them wide: what is
/// drawn in the room left below it, a list, a split or a part that
/// scrolls, as many as there are to show of it.
[[nodiscard]] std::size_t MeasureCells(const CScreen& screen, const SContent& content, std::size_t width)
{
    std::size_t rows = 0;

    for (const SBlock& block : content) {
        if (std::holds_alternative<SParagraph>(block) || std::holds_alternative<STable>(block)) {
            rows += LayOutCells(screen, {block}, width).size();
        } else if (const auto* flow = std::get_if<SFlow>(&block)) {
            rows += flow->words.empty() ? 0 : FlowRows(screen, flow->words, width).size();
        } else if (const auto* list = std::get_if<SList>(&block)) {
            rows += list->list != nullptr ? list->list->getItems().size() : 0;
        } else if (const auto* split = std::get_if<SSplit>(&block)) {
            std::size_t most = 0;

            for (const SPart& part : split->parts) {
                const std::size_t taken = MeasureCells(screen, part.content, width);
                most = split->across ? std::max(most, taken) : most + taken;
            }

            rows += most;
        } else if (const auto* scroll = std::get_if<SScroll>(&block)) {
            rows += MeasureCells(screen, scroll->content, width);
        } else if (std::holds_alternative<SPicture>(block)) {
            continue;
        } else {
            ++rows;
        }
    }

    return rows;
}

/// How many columns content takes in cells at most, where that is known:
/// rows, unwrapped paragraphs and lines to type in, as wide as their text;
/// the rest takes none of its own.
[[nodiscard]] std::size_t WidthCells(const CScreen& screen, const SContent& content)
{
    std::size_t widest = 0;

    for (const SBlock& block : content) {
        if (const auto* line = std::get_if<SRow>(&block)) {
            widest = std::max(widest, line->indent + screen.TextWidth(line->markup));
        } else if (const auto* paragraph = std::get_if<SParagraph>(&block)) {
            widest = std::max(widest, screen.TextWidth(paragraph->markup));
        } else if (const auto* input = std::get_if<SInput>(&block)) {
            widest = std::max(widest, screen.TextWidth(input->prompt) + input->text.size() + 1);
        }
    }

    return widest;
}

/// Draws content into a rectangle of the screen, in cells, as far as it
/// reaches: text from the top, a line to each row of it, cut off at the
/// edges; a list, a rule upright, a split, a part that scrolls or a
/// picture, left empty, in the room left below it. Where its links and anchors were drawn is added to
/// `hits`, if given.
void PaintCells(CScreen& screen, const SRect& area, const SContent& content, std::vector<SHit>* hits = nullptr)
{
    std::size_t y = 0;

    for (const SBlock& block : content) {
        if (y >= area.size.y || area.size.x == 0) {
            break;
        }

        const SRect rest{Position(area.corner.x, area.corner.y + y), Size(area.size.x, area.size.y - y)};

        if (const auto* list = std::get_if<SList>(&block)) {
            if (list->list != nullptr) {
                list->list->Draw(screen, rest);
            }

            y = area.size.y;
        } else if (const auto* rule = std::get_if<SRule>(&block)) {
            const std::uint32_t colour = rule->faint ? Dim(screen.getTextColour(), 50) : screen.getTextColour();

            if (rest.size.x == 1) {
                for (std::size_t row = 0; row < rest.size.y; ++row) {
                    screen.Put(rest.corner.x, rest.corner.y + row, U'│', colour);
                }

                y = area.size.y;
            } else {
                for (std::size_t column = 0; column < rest.size.x; ++column) {
                    screen.Put(rest.corner.x + column, rest.corner.y, U'─', colour);
                }

                ++y;
            }
        } else if (const auto* flow = std::get_if<SFlow>(&block)) {
            if (flow->words.empty()) {
                continue;
            }

            for (const std::vector<std::size_t>& row : FlowRows(screen, flow->words, area.size.x)) {
                if (y >= area.size.y) {
                    break;
                }

                std::size_t x = 0;

                for (std::size_t at = 0; at < row.size(); ++at) {
                    const SWord& word = flow->words[row[at]];
                    const std::size_t length = screen.TextWidth(word.markup);
                    const bool gap = at > 0 && !word.joined;
                    x += gap ? 1 : 0;

                    // The space between two words of one anchor shown
                    // inverse, inverse too
                    if (gap && word.inverse && word.anchor) {
                        const SWord& before = flow->words[row[at - 1]];

                        if (before.inverse && before.anchor == word.anchor) {
                            screen.Put(area.corner.x + x - 1, area.corner.y + y, U' ', screen.getTextColour(), false, true);
                        }
                    }

                    if (x < area.size.x) {
                        screen.Print(area.corner.x + x, area.corner.y + y, word.markup, 0, screen.getTextColour(), false, word.inverse,
                                     area.size.x - x);
                    }

                    if (hits != nullptr && (word.link || word.anchor)) {
                        hits->push_back({{Position(area.corner.x + x, area.corner.y + y), Size(length, 1)}, word.link, word.anchor, std::nullopt});
                    }

                    x += length;
                }

                ++y;
            }
        } else if (const auto* line = std::get_if<SRow>(&block)) {
            const std::size_t wide = std::min(screen.TextWidth(line->markup), area.size.x);
            const std::size_t x = line->right ? area.size.x - wide : std::min(line->indent, area.size.x);

            if (line->highlight) {
                for (std::size_t column = 0; column < area.size.x; ++column) {
                    screen.Put(area.corner.x + column, area.corner.y + y, U' ', screen.getTextColour(), false, true);
                }
            }

            screen.Print(area.corner.x + x, area.corner.y + y, line->markup, 0, screen.getTextColour(), false, line->highlight,
                         area.size.x - x);

            if (hits != nullptr && (line->link || line->anchor)) {
                hits->push_back({{Position(area.corner.x, area.corner.y + y), Size(area.size.x, 1)}, line->link, line->anchor, std::nullopt});
            }

            ++y;
        } else if (const auto* input = std::get_if<SInput>(&block)) {
            std::string shown = input->style;

            for (const char c : input->text) {
                shown += c == '<' ? std::string("<<") : std::string(1, c);
            }

            const std::size_t end = screen.Print(area.corner.x, area.corner.y + y, input->prompt, 0, screen.getTextColour(), false,
                                                 false, area.size.x);
            const std::size_t after = screen.Print(end, area.corner.y + y, shown, 0, screen.getTextColour(), false, false,
                                                   area.corner.x + area.size.x - std::min(end, area.corner.x + area.size.x));

            if (input->caret) {
                screen.Print(after, area.corner.y + y, *input->caret);
            } else {
                screen.Put(after, area.corner.y + y, U'_', screen.getTextColour(), true);
            }

            ++y;
        } else if (const auto* split = std::get_if<SSplit>(&block)) {
            // The parts of a given size first, then what is left shared
            // among the others, the last taking what does not divide
            const std::size_t total = split->across ? rest.size.x : rest.size.y;
            std::vector<std::size_t> sizes(split->parts.size(), 0);
            std::size_t given = 0;
            std::size_t sharing = 0;

            for (std::size_t index = 0; index < split->parts.size(); ++index) {
                const SPart& part = split->parts[index];

                if (part.cells == 0 && part.percent == 0 && !part.fit) {
                    ++sharing;
                    continue;
                }

                std::size_t size = part.percent > 0 ? total * part.percent / 100 : total;

                if (part.cells > 0) {
                    size = std::min(size, part.cells);
                }

                if (part.fit) {
                    size = std::min(size, split->across ? WidthCells(screen, part.content) : MeasureCells(screen, part.content, rest.size.x));
                }

                size = std::min(size, total - given);

                if (part.leaves > 0 && total - given - size < part.leaves) {
                    size = 0;
                }

                sizes[index] = size;
                given += size;
            }

            for (std::size_t index = 0, shared = 0; index < split->parts.size(); ++index) {
                const SPart& part = split->parts[index];

                if (part.cells == 0 && part.percent == 0 && !part.fit) {
                    ++shared;
                    const std::size_t left = total - given;
                    sizes[index] = shared == sharing ? left : left / (sharing - shared + 1);
                    given += sizes[index];
                }
            }

            std::size_t at = 0;

            for (std::size_t index = 0; index < split->parts.size(); ++index) {
                const SRect part = split->across ?
                                   SRect{Position(rest.corner.x + at, rest.corner.y), Size(sizes[index], rest.size.y)} :
                                   SRect{Position(rest.corner.x, rest.corner.y + at), Size(rest.size.x, sizes[index])};

                if (sizes[index] > 0) {
                    PaintCells(screen, part, split->parts[index].content, hits);
                }

                at += sizes[index];
            }

            y = area.size.y;
        } else if (const auto* scroll = std::get_if<SScroll>(&block)) {
            // All of it drawn apart, and the rows scrolled to copied in
            CScroll fixed;
            CScroll& state = scroll->state != nullptr ? *scroll->state : fixed;
            const std::size_t total = MeasureCells(screen, scroll->content, rest.size.x);
            state.Lay(total, rest.size.y);

            CScreen apart = screen;
            apart.resetClip();
            apart.Resize(Size(rest.size.x, total));
            apart.Clear();
            std::vector<SHit> all;
            PaintCells(apart, {Position(0, 0), apart.getSize()}, scroll->content, &all);

            // The anchor asked for brought into sight
            if (state.reveal) {
                const auto found = std::ranges::find(all, state.reveal, &SHit::anchor);

                if (found != all.end()) {
                    const std::size_t row = found->area.corner.y;
                    const std::size_t first = state.getFirst();
                    state.setFirst(row < first ? row : row >= first + rest.size.y ? row + 1 - std::max<std::size_t>(rest.size.y, 1) : first);
                }

                state.reveal.reset();
            }

            const std::size_t first = state.getFirst();

            for (std::size_t row = 0; row < rest.size.y && first + row < total; ++row) {
                for (std::size_t column = 0; column < rest.size.x; ++column) {
                    const SCell& cell = apart.At(column, first + row);
                    screen.Put(rest.corner.x + column, rest.corner.y + row, cell.glyph, cell.rgb, cell.bold, cell.inverse);
                }
            }

            if (hits != nullptr) {
                for (const SHit& hit : all) {
                    if (hit.area.corner.y >= first && hit.area.corner.y < first + rest.size.y) {
                        hits->push_back({{Position(rest.corner.x + hit.area.corner.x, rest.corner.y + hit.area.corner.y - first), hit.area.size},
                                         hit.link, hit.anchor, std::nullopt});
                    }
                }
            }

            y = area.size.y;
        } else if (std::holds_alternative<SPicture>(block)) {
            y = area.size.y;
        } else if (const auto* table = std::get_if<STable>(&block); table != nullptr && (!table->links.empty() || table->chosen)) {
            // A table whose rows are clicked, or one of them chosen, row by
            // row, to know where each was put: its columns are as wide
            // alone as with the others
            for (std::size_t index = 0; index < table->rows.size() && y < area.size.y; ++index) {
                const std::size_t top = y;
                const bool chosen = table->chosen == index;

                for (const std::string& line : LayOutCells(screen, {STable{table->columns, {table->rows[index]}, {}}}, area.size.x)) {
                    if (y >= area.size.y) {
                        break;
                    }

                    if (chosen) {
                        for (std::size_t column = 0; column < area.size.x; ++column) {
                            screen.Put(area.corner.x + column, area.corner.y + y, U' ', screen.getTextColour(), false, true);
                        }
                    }

                    screen.Print(area.corner.x, area.corner.y + y, line, 0, screen.getTextColour(), false, chosen, area.size.x);
                    ++y;
                }

                const std::optional<std::string> link = index < table->links.size() ? table->links[index] : std::nullopt;
                const std::optional<std::size_t> anchor = chosen ? table->anchor : std::nullopt;

                if (hits != nullptr && (link || anchor) && y > top) {
                    hits->push_back({{Position(area.corner.x, area.corner.y + top), Size(area.size.x, y - top)}, link, anchor, std::nullopt});
                }
            }
        } else {
            for (const std::string& line : LayOutCells(screen, {block}, area.size.x)) {
                if (y >= area.size.y) {
                    break;
                }

                screen.Print(area.corner.x, area.corner.y + y, line, 0, screen.getTextColour(), false, false, area.size.x);
                ++y;
            }
        }
    }
}

} // namespace RL
