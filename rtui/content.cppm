//////////////////////////////////////////////////////////////////////////
// Content
//
// What a window shows, described rather than drawn: paragraphs of text and
// tables, in the colour markup of rtui.screen. Whoever draws it lays it out
// in the room there is: in the cells of a terminal, which LayOutCells()
// does, or in pixels in a font of any width, so that one description
// serves both. Nothing in it counts on a monospaced font: text is wrapped
// by whoever draws it, and columns are aligned by them, not by padding
// with spaces.
//////////////////////////////////////////////////////////////////////////

module;

export module rtui.content;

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

using SBlock = std::variant<SParagraph, STable>;

/// What a window shows, one block below another.
using SContent = std::vector<SBlock>;

/// The content laid out in cells, `width` of them wide: a line of markup
/// for each row, as CScreen::Print() takes it.
[[nodiscard]] std::vector<std::string> LayOutCells(const CScreen& screen, const SContent& content, std::size_t width)
{
    std::vector<std::string> lines;

    for (const SBlock& block : content) {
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

} // namespace RL
