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

    // A flow of words: wrapped between words, a joined word going to the
    // next row with the one before it, a separator left out at a break;
    // links and anchors where they were drawn; the space between two words
    // of one anchor shown inverse with them
    {
        RL::CScreen painted(RL::Size(10, 3));
        const RL::SFlow flow{.words = {
                {.markup = "ab"}, {.markup = "·", .separator = true}, {.markup = "cd", .link = "cd"},
                {.markup = "ef", .anchor = 0, .inverse = true}, {.markup = "gh", .anchor = 0, .inverse = true}, {.markup = ".", .joined = true}
            }
        };
        std::vector<RL::SHit> hits;
        RL::PaintCells(painted, {RL::Position(0, 0), painted.getSize()}, {flow}, &hits);
        Check(RL::tests::Row(painted, 0) == U"ab · cd ef" && RL::tests::Row(painted, 1) == U"gh.       ",
              "a flow wraps between words, a joined word with the one before it");
        Check(hits.size() == 3 && hits[0].link == "cd" && hits[0].area.corner == RL::Position(5, 0) &&
              hits[2].anchor == 0u && hits[2].area.corner == RL::Position(0, 1), "where links and anchors were drawn");
        Check(painted.At(8, 0).inverse && !painted.At(7, 0).inverse, "a word shown inverse");

        RL::CScreen broken(RL::Size(5, 2));
        RL::PaintCells(broken, {RL::Position(0, 0), broken.getSize()}, {RL::SFlow{.words = {{.markup = "abc"}, {.markup = "·", .separator = true}, {.markup = "de"}}}});
        Check(RL::tests::Row(broken, 0) == U"abc  " && RL::tests::Row(broken, 1) == U"de   ", "a separator is left out where the row breaks");
    }

    // Rows: set in, or to the right edge; one highlighted the whole width,
    // a link anywhere on it. A line to type in, with its caret.
    {
        RL::CScreen painted(RL::Size(8, 3));
        std::vector<RL::SHit> hits;
        RL::PaintCells(painted, {RL::Position(0, 0), painted.getSize()}, {
            RL::SRow{.markup = "ab", .indent = 1, .highlight = true, .link = "a"}, RL::SRow{.markup = "cd", .right = true},
            RL::SInput{.prompt = "N: ", .text = "x<"}
        }, &hits);
        Check(RL::tests::Row(painted, 0) == U" ab     " && painted.At(7, 0).inverse && RL::tests::Row(painted, 1) == U"      cd" &&
              RL::tests::Row(painted, 2) == U"N: x<_  " && painted.At(5, 2).bold, "rows set in or to the right, a line to type in");
        Check(hits.size() == 1 && hits[0].area.size == RL::Size(8, 1), "a highlighted row is a link the whole width");
    }

    // A table's rows as links, each where it was put, the lines its last
    // column wraps in included; drawn as the table is without them
    {
        RL::CScreen linked(RL::Size(8, 4));
        RL::CScreen plain(RL::Size(8, 4));
        const RL::STable table{.columns = {{.cells = 2}, {}}, .rows = {{"a", "bc"}, {"d", "ef gh"}, {"i", "j"}},
                               .links = {"one", std::nullopt, "three"}};
        std::vector<RL::SHit> hits;
        RL::PaintCells(linked, {RL::Position(0, 0), RL::Size(5, 4)}, {table}, &hits);
        RL::PaintCells(plain, {RL::Position(0, 0), RL::Size(5, 4)}, {RL::STable{.columns = table.columns, .rows = table.rows}});
        Check(RL::tests::Row(linked, 1) == U"d ef    " && RL::tests::Row(linked, 2) == U"  gh    " &&
              std::ranges::all_of(std::views::iota(std::size_t{0}, std::size_t{4}), [&](std::size_t row) {
                  return RL::tests::Row(linked, row) == RL::tests::Row(plain, row);
              }), "a table with links is drawn as one without");
        Check(hits.size() == 2 && hits[0].link == "one" && hits[0].area == RL::SRect{RL::Position(0, 0), RL::Size(5, 1)} &&
              hits[1].link == "three" && hits[1].area.corner == RL::Position(0, 3), "a table's rows are links where they were put");
    }

    // A table's row chosen: inverse the whole width, every line of it, and
    // found by its anchor; a row's anchor as well, without a link
    {
        RL::CScreen painted(RL::Size(6, 4));
        std::vector<RL::SHit> hits;
        RL::PaintCells(painted, {RL::Position(0, 0), painted.getSize()}, {
            RL::STable{.columns = {{.cells = 2}, {}}, .rows = {{"a", "b"}, {"c", "de fg"}}, .chosen = 1, .anchor = 4},
            RL::SRow{.markup = "h", .anchor = 5}
        }, &hits);
        Check(RL::tests::Row(painted, 1) == U"c de  " && RL::tests::Row(painted, 2) == U"  fg  " && painted.At(5, 1).inverse &&
              painted.At(0, 2).inverse && !painted.At(5, 0).inverse && !painted.At(5, 3).inverse, "a table's row chosen, inverse");
        Check(hits.size() == 2 && hits[0].anchor == 4 && hits[0].area == RL::SRect{RL::Position(0, 1), RL::Size(6, 2)} && !hits[0].link &&
              hits[1].anchor == 5 && hits[1].area.corner == RL::Position(0, 3), "found by their anchors");
    }

    // A part that scrolls: following its last row, back when scrolled, and
    // to an anchor asked for; its hits only where they show
    {
        RL::CScreen painted(RL::Size(4, 2));
        RL::CScroll state(true);
        const RL::SContent rows = {RL::SParagraph{"a"}, RL::SParagraph{"b"}, RL::SFlow{.words = {{.markup = "c", .anchor = 7}}}, RL::SParagraph{"d"}};
        std::vector<RL::SHit> hits;
        RL::PaintCells(painted, {RL::Position(0, 0), painted.getSize()}, {RL::SScroll{&state, rows}}, &hits);
        Check(RL::tests::Row(painted, 0) == U"c   " && RL::tests::Row(painted, 1) == U"d   " && state.getRows() == 4 &&
              state.getFirst() == 2 && hits.size() == 1 && hits[0].area.corner == RL::Position(0, 0), "a part that scrolls follows its last row");

        state.ScrollBy(-2);
        hits.clear();
        painted.Clear();
        RL::PaintCells(painted, {RL::Position(0, 0), painted.getSize()}, {RL::SScroll{&state, rows}}, &hits);
        Check(RL::tests::Row(painted, 0) == U"a   " && hits.empty(), "scrolled back, it stays there");

        state.reveal = 7;
        painted.Clear();
        RL::PaintCells(painted, {RL::Position(0, 0), painted.getSize()}, {RL::SScroll{&state, rows}});
        Check(state.getFirst() == 1 && RL::tests::Row(painted, 1) == U"c   " && !state.reveal, "an anchor asked for is brought into sight");
    }

    // A part as large as its content; one left out where it would leave too
    // little for the rest
    {
        RL::CScreen painted(RL::Size(10, 4));
        RL::PaintCells(painted, {RL::Position(0, 0), painted.getSize()}, {RL::SSplit{.across = false, .parts = {
                {.cells = 0, .percent = 0, .content = {RL::SParagraph{"top"}}},
                {.cells = 0, .percent = 0, .content = {RL::SParagraph{"one two three"}}, .fit = true}
            }
        }});
        Check(RL::tests::Row(painted, 2) == U"one two   " && RL::tests::Row(painted, 3) == U"three     ", "a part as large as its content");

        RL::CScreen narrow(RL::Size(10, 1));
        const auto hinted = [&](std::size_t leaves) {
            narrow.Clear();
            RL::PaintCells(narrow, {RL::Position(0, 0), narrow.getSize()}, {RL::SSplit{.across = true, .parts = {
                    {.cells = 0, .percent = 0, .content = {RL::SParagraph{"in"}}},
                    {.cells = 0, .percent = 0, .content = {RL::SRow{.markup = "hint", .right = true}}, .fit = true, .leaves = leaves}
                }
            }});
            return RL::tests::Row(narrow, 0);
        };
        Check(hinted(6) == U"in    hint" && hinted(7) == U"in        ", "a part is left out where it would leave too little");
    }

    // Nothing, and a table without columns, lay out to nothing
    Check(RL::LayOutCells(screen, {}, 10).empty() && RL::LayOutCells(screen, {RL::STable{}}, 10).empty(),
          "no content is no lines");
}

void TestHitPixels()
{
    // Two words drawn in pixels side by side, in cells 10 wide and 20 high:
    // their cells overlap in the one where the first ends
    const RL::SHit first{{RL::Position(0, 0), RL::Size(3, 1)}, "first", std::nullopt, RL::SHit::SPixels{0, 0, 25, 20}};
    const RL::SHit second{{RL::Position(2, 0), RL::Size(3, 1)}, "second", std::nullopt, RL::SHit::SPixels{25, 0, 25, 20}};
    const RL::Position shared(2, 0);

    Check(first.IsAt(shared, std::nullopt) && second.IsAt(shared, std::nullopt),
          "without the point, both words are in the cell they share");
    Check(first.IsAt(shared, RL::SPoint{22, 5}) && !second.IsAt(shared, RL::SPoint{22, 5}),
          "at a point, only the word drawn there is");
    Check(second.IsAt(shared, RL::SPoint{27, 5}) && !first.IsAt(shared, RL::SPoint{27, 5}),
          "and past its end, the next");

    const RL::SHit cells{{RL::Position(4, 1), RL::Size(2, 1)}, "cells", std::nullopt, std::nullopt};
    Check(cells.IsAt(RL::Position(5, 1), RL::SPoint{0, 0}) && !cells.IsAt(RL::Position(6, 1), RL::SPoint{55, 25}),
          "drawn in cells, a hit is found by its cells");
}
