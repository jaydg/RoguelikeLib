// Tests for RTUI's rtui.content: what a window shows, described, and laid
// out in cells

import rtui.content;
import rltests.check;
import std;

using RL::tests::Check;

void TestContent()
{
    RL::CScreen screen;
    screen.RegisterTag("key", 0x00A6A6);

    // Paragraphs are wrapped to the width; an empty one is an empty line
    {
        const RL::SContent content = {RL::SParagraph{"one two three"}, RL::SParagraph{}, RL::SParagraph{"<key>four"}};
        Check(RL::LayOutCells(screen, content, 7) == std::vector<std::string> {"one two", "three", "", "<key>four"},
              "paragraphs are wrapped, an empty one an empty line");
    }

    // Columns are padded to their widths, the right-aligned on the left,
    // with their gaps before them; the last wraps under its first line
    {
        const RL::STable table{
            .columns = {{.cells = 1}, {.cells = 6, .gap = 1}, {.cells = 5, .right = true}},
            .rows = {{"<key>a", "axe", "1 kg"}, {"b", "longer name", "20 kg"}}
        };
        Check(RL::LayOutCells(screen, {table}, 20) == std::vector<std::string> {"<key>a axe   " " 1 kg", "b longer name20 kg"},
              "columns are padded, aligned and gapped; a wider one pushes the rest on");

        const RL::STable log{.columns = {{.cells = 3}, {}}, .rows = {{"1", "a message too long"}, {"2", ""}}};
        Check(RL::LayOutCells(screen, {log}, 12) == std::vector<std::string> {"1  a message", "   too long", "2  "},
              "the last column wraps, indented as far as the others reach");
    }

    // Nothing, and a table without columns, lay out to nothing
    Check(RL::LayOutCells(screen, {}, 10).empty() && RL::LayOutCells(screen, {RL::STable{}}, 10).empty(),
          "no content is no lines");
}
