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

    // Painted into a rectangle: a split across, its parts by per cent, by
    // cells and sharing the rest; a rule upright between them; a list, its
    // selection inverse; text cut off at the edge of its part
    {
        RL::CScreen painted(RL::Size(12, 3));
        RL::CList list({"ab", "cd"});
        list.Select(1);
        const RL::SContent content = {RL::SParagraph{"top line"}, RL::SSplit{.across = true, .parts = {
                {.cells = 0, .percent = 50, .content = {RL::SList{&list}}},
                {.cells = 1, .percent = 0, .content = {RL::SRule{}}},
                {.cells = 0, .percent = 0, .content = {RL::SParagraph{"rest"}}}
            }
        }};
        RL::PaintCells(painted, {RL::Position(0, 0), painted.getSize()}, content);
        Check(RL::tests::Row(painted, 0) == U"top line    " && RL::tests::Row(painted, 1) == U"ab    │rest " &&
              RL::tests::Row(painted, 2) == U"cd    │     ", "parts side by side, a rule between, text cut at its edge");
        Check(painted.At(0, 2).inverse && !painted.At(0, 1).inverse, "the list shows what is selected");

        RL::CScreen stacked(RL::Size(4, 3));
        RL::PaintCells(stacked, {RL::Position(0, 0), stacked.getSize()}, {RL::SSplit{.across = false, .parts = {
                {.cells = 1, .percent = 0, .content = {RL::SParagraph{"a"}}},
                {.cells = 1, .percent = 0, .content = {RL::SRule{}}},
                {.cells = 0, .percent = 0, .content = {RL::SParagraph{"b"}}}
            }
        }});
        Check(RL::tests::Row(stacked, 0) == U"a   " && RL::tests::Row(stacked, 1) == U"────" && RL::tests::Row(stacked, 2) == U"b   ",
              "parts one above another, a rule across");
    }

    // Nothing, and a table without columns, lay out to nothing
    Check(RL::LayOutCells(screen, {}, 10).empty() && RL::LayOutCells(screen, {RL::STable{}}, 10).empty(),
          "no content is no lines");
}
