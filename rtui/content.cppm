//////////////////////////////////////////////////////////////////////////
// Content
//
// What a window shows, described rather than drawn: paragraphs of text and
// tables, in the colour markup of rtui.screen; lists to choose from; rules
// between parts; and parts side by side or one above another. Whoever
// draws it lays it out in the room there is: in the cells of a terminal,
// which LayOutCells() and PaintCells() do, or in pixels in a font of any
// width, so that one description serves both. Nothing in it counts on a
// monospaced font: text is wrapped by whoever draws it, and columns are
// aligned by them, not by padding with spaces.
//////////////////////////////////////////////////////////////////////////

module;

export module rtui.content;

export import rtui.list;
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
/// line of it.
struct STable {
    std::vector<SColumn> columns;
    std::vector<std::vector<std::string>> rows;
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

struct SPart;

/// Parts side by side (`across`) or one above another, taking all the
/// room left below what comes before them.
struct SSplit {
    bool across = false;
    std::vector<SPart> parts;
};

using SBlock = std::variant<SParagraph, STable, SList, SRule, SSplit>;

/// What a window shows, one block below another.
using SContent = std::vector<SBlock>;

/// A part of a split, and how much of it: so many cells, where text is
/// drawn in cells; so many per cent of the split; the smaller of the two,
/// given both; or, given neither, a share of what the others leave.
struct SPart {
    std::size_t cells = 0;
    unsigned percent = 0;
    SContent content;
};

/// The content laid out in cells, `width` of them wide: a line of markup
/// for each row, as CScreen::Print() takes it.
[[nodiscard]] std::vector<std::string> LayOutCells(const CScreen& screen, const SContent& content, std::size_t width)
{
    std::vector<std::string> lines;

    for (const SBlock& block : content) {
        // Only text has lines: lists, rules and splits are drawn, by
        // PaintCells()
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

/// Draws content into a rectangle of the screen, in cells, as far as it
/// reaches: text from the top, a line to each row of it, cut off at the
/// edges; a list, a rule upright or a split in the room left below it.
/// Nothing scrolls but the lists.
void PaintCells(CScreen& screen, const SRect& area, const SContent& content)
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
        } else if (const auto* split = std::get_if<SSplit>(&block)) {
            // The parts of a given size first, then what is left shared
            // among the others, the last taking what does not divide
            const std::size_t total = split->across ? rest.size.x : rest.size.y;
            std::vector<std::size_t> sizes(split->parts.size(), 0);
            std::size_t given = 0;
            std::size_t sharing = 0;

            for (std::size_t index = 0; index < split->parts.size(); ++index) {
                const SPart& part = split->parts[index];

                if (part.cells == 0 && part.percent == 0) {
                    ++sharing;
                    continue;
                }

                std::size_t size = part.percent > 0 ? total * part.percent / 100 : total;

                if (part.cells > 0) {
                    size = std::min(size, part.cells);
                }

                sizes[index] = std::min(size, total - given);
                given += sizes[index];
            }

            for (std::size_t index = 0, shared = 0; index < split->parts.size(); ++index) {
                const SPart& part = split->parts[index];

                if (part.cells == 0 && part.percent == 0) {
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
                PaintCells(screen, part, split->parts[index].content);
                at += sizes[index];
            }

            y = area.size.y;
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
