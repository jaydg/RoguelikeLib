// Tests for RTUI's rtui.screen and rtui.map: text with markup, drawn and
// wrapped; what goes out to the terminal; and maps drawn through a camera

import rtui.map;
import rtui.screen;
import rtui.utf8;
import rltests.check;
import std;

using RL::tests::Check;
using RL::tests::Row;

void TestScreen()
{
    RL::CScreen screen(RL::Size(12, 3));

    // Without tags registered, only colours given outright are markup
    screen.Print(0, 0, "<key>a<#102030>b");
    Check(Row(screen, 0) == U"<key>ab     ", "an unregistered tag stays as written");
    Check(screen.At(0, 0).rgb == RL::default_text_colour, "text starts in the default colour");
    Check(screen.At(6, 0).rgb == 0x102030, "a colour can be given as #rrggbb");
    Check(screen.TextWidth("<key>a") == 6, "an unregistered tag takes room");

    screen.RegisterTag("key", 0x00A6A6);
    screen.RegisterTag("key", 0x123456);
    screen.setTextColour(0xABCDEF);
    screen.Clear();
    const std::size_t end = screen.Print(1, 0, "a<key>b<#102030>c<<d<x>e");
    Check(Row(screen, 0) == U" abc<d<x>e  ", "markup is drawn as text and colours");
    Check(end == 10, "Print returns the column after the text");
    Check(screen.At(1, 0).rgb == 0xABCDEF, "text starts in the text colour");
    Check(screen.At(2, 0).rgb == 0x123456, "a tag changes the colour, as registered last");
    Check(screen.At(3, 0).rgb == 0x102030, "a colour given outright");
    Check(screen.At(4, 0).glyph == U'<' && screen.At(4, 0).rgb == 0x102030, "<< is a literal <");
    Check(screen.At(6, 0).glyph == U'<', "an unknown tag stays as written");
    Check(screen.Print(0, 1, "<#zzzzzz>") == 9, "a malformed colour stays as written");
    Check(screen.TextWidth("<key>Seed <#102030>42") == 7, "markup takes no room");
    Check(screen.TextWidth("ä♣") == 2, "a character in UTF-8 takes one cell");

    // A tag in italics: runs split where it begins and ends, and a colour
    // given outright, or another tag, sets the text upright again
    screen.RegisterTag("foreign", 0x808080, true);
    std::vector<std::tuple<std::string, std::uint32_t, bool>> runs;
    screen.ForEachRun("a<foreign>bc<key>d<foreign>e<#102030>f", 0xABCDEF, [&](std::string_view text, std::uint32_t rgb, bool italic) {
        runs.emplace_back(std::string(text), rgb, italic);
    });
    Check(runs == std::vector<std::tuple<std::string, std::uint32_t, bool>> {{"a", 0xABCDEF, false}, {"bc", 0x808080, true}, {"d", 0x123456, false},
        {"e", 0x808080, true}, {"f", 0x102030, false}
    }, "a tag registered in italics sets its runs in italics, the others upright");
    std::size_t plain = 0;
    screen.ForEachRun("a<foreign>b", 0xABCDEF, [&](std::string_view, std::uint32_t) {
        ++plain;
    });
    Check(plain == 2, "and runs are split there for those who ask only their colour");
    screen.RegisterTag("foreign", 0x808080);
    runs.clear();
    screen.ForEachRun("<foreign>b", 0xABCDEF, [&](std::string_view text, std::uint32_t rgb, bool italic) {
        runs.emplace_back(std::string(text), rgb, italic);
    });
    Check(runs.size() == 1 && !std::get<2>(runs.front()), "registered again without, it is upright");
    screen.Clear();

    screen.Print(9, 1, "clipped");
    Check(Row(screen, 1) == U"         cli", "text is cut off at the edge");

    screen.Put(0, 2, U'\x1b', 0);
    Check(screen.At(0, 2).glyph == U' ', "control codes never reach the terminal");
    screen.Put(50, 50, U'x', 0);   // dropped, not a crash

    // Direct AppendUTF8 test for ASCII and multibyte codepoints
    std::string utf8_buf;
    RL::AppendUTF8(utf8_buf, U'A');
    RL::AppendUTF8(utf8_buf, U'ä');
    RL::AppendUTF8(utf8_buf, U'♣');
    RL::AppendUTF8(utf8_buf, U'😀');
    Check(utf8_buf == "Aä♣😀", "AppendUTF8 correctly encodes ASCII and multibyte codepoints");

    RL::CScreen small(RL::Size(3, 1));
    small.Put(0, 0, U'♣', 0x00FF00, true, false);
    const std::string frame = small.Compose(true);
    Check(frame.starts_with("\x1b[?2026h"), "frame starts with DEC 2026 synchronized output begin");
    Check(frame.ends_with("\x1b[0m\x1b[?2026l"), "frame ends with reset and DEC 2026 synchronized output end");
    Check(frame.find("\xE2\x99\xA3") != std::string::npos, "glyphs go out as UTF-8");
    Check(frame.find("\x1b[1;38;2;0;255;0m") != std::string::npos, "bold and 24-bit colour combined into one SGR sequence");
    Check(small.Compose(false).find("\x1b[1;38;5;") != std::string::npos, "256 colours");

    // Combined SGR and targeted attribute off-codes (22/27) preserve foreground colour
    RL::CScreen sgr_screen(RL::Size(5, 1));
    sgr_screen.Put(0, 0, U'A', 0x112233, false, false);
    sgr_screen.Put(1, 0, U'B', 0x112233, true, false);
    sgr_screen.Put(2, 0, U'C', 0x112233, false, false);
    const std::string bold_cycle = sgr_screen.Compose(true);
    Check(bold_cycle.find("\x1b[38;2;17;34;51mA\x1b[1mB\x1b[22mC") != std::string::npos,
          "bold on/off with same colour emits 1m/22m without resetting or re-emitting colour");

    RL::CScreen inv_screen(RL::Size(4, 1));
    inv_screen.Put(0, 0, U'A', 0x445566, false, true);
    inv_screen.Put(1, 0, U'B', 0x445566, false, false);
    const std::string inv_cycle = inv_screen.Compose(true);
    Check(inv_cycle.find("\x1b[7;38;2;68;85;102mA\x1b[27mB") != std::string::npos,
          "inverse off with same colour emits 27m without re-emitting colour");

    RL::CScreen both_screen(RL::Size(3, 1));
    both_screen.Put(0, 0, U'A', 0x778899, true, true);
    both_screen.Put(1, 0, U'B', 0x778899, false, false);
    const std::string both_cycle = both_screen.Compose(true);
    Check(both_cycle.find("\x1b[1;7;38;2;119;136;153mA\x1b[22;27mB") != std::string::npos,
          "bold+inverse off emits combined 22;27m without resetting colour");

    // Trailing blanks EL (\x1b[K) and cursor movement optimizations
    RL::CScreen wide_screen(RL::Size(20, 2));
    wide_screen.Put(0, 0, U'H', 0xABCDEF);
    wide_screen.Put(1, 0, U'i', 0xABCDEF);
    wide_screen.Put(0, 1, U'!', 0xABCDEF);
    const std::string wide_frame = wide_screen.Compose(true);
    Check(wide_frame.find("\x1b[H\x1b[38;2;171;205;239mHi\x1b[18X") != std::string::npos,
          "full redraw uses \\x1b[H for (0,0) and bounded erase for trailing blanks");
    Check(wide_frame.find("\x1b[2;H!\x1b[19X") != std::string::npos,
          "full redraw uses \\x1b[2;H for row 2 col 1 and bounded erase for trailing blanks");

    RL::CScreen inv_wide(RL::Size(20, 1));
    inv_wide.Put(0, 0, U'X', 0xFFFFFF, false, true);
    const std::string inv_wide_frame = inv_wide.Compose(true);
    Check(inv_wide_frame.find("X\x1b[27m\x1b[19X") != std::string::npos,
          "inverse cell before trailing blanks resets inverse with 27m before bounded erase");

    // Incremental short gap coalescing and CUF (\x1b[<dx>C)
    RL::CScreen gap_prev(RL::Size(12, 1));
    RL::CScreen gap_next(RL::Size(12, 1));

    for (std::size_t x = 0; x < 10; ++x) {
        const char32_t ch = static_cast<char32_t>(U'A' + x);
        gap_prev.Put(x, 0, ch, 0x112233);
        gap_next.Put(x, 0, ch, 0x112233);
    }

    gap_next.Put(0, 0, U'X', 0x112233);
    gap_next.Put(3, 0, U'Y', 0x112233); // gap of 2 ('B', 'C') -> coalesced
    gap_next.Put(9, 0, U'Z', 0x112233); // gap of 5 ('E'..'I') -> \x1b[5C
    const std::string gap_delta = gap_next.Compose(true, &gap_prev);
    Check(gap_delta.find("XBCY\x1b[5CZ") != std::string::npos,
          "incremental update coalesces short ASCII gaps and uses CUF for longer gaps");

    // Incremental update clearing trailing text emits \x1b[K
    RL::CScreen clear_prev(RL::Size(20, 1));
    clear_prev.Print(0, 0, "Hello world!");
    RL::CScreen clear_next(RL::Size(20, 1));
    clear_next.Print(0, 0, "Hi");
    const std::string clear_delta = clear_next.Compose(true, &clear_prev);
    Check(clear_delta.find("\x1b[18X") != std::string::npos && clear_delta.find("          ") == std::string::npos,
          "incremental clearing of trailing row cells uses bounded erase");

    // Incremental compose when unchanged returns empty string
    Check(small.Compose(true, &small).empty(), "identical previous screen emits empty compose string");

    // Direct integer formatting for 1-, 2-, 3-digit RGB channels, 256-color, and multi-digit cursor moves
    RL::CScreen prev_grid(RL::Size(12, 10));
    RL::CScreen next_grid(RL::Size(12, 10));
    next_grid.Put(11, 9, U'X', 0x0009FF);
    const std::string delta_grid = next_grid.Compose(true, &prev_grid);
    Check(delta_grid.find("\x1b[10;12H") != std::string::npos, "multi-digit cursor coordinates formatted accurately");
    Check(delta_grid.find("\x1b[38;2;0;9;255m") != std::string::npos, "1-, 2-, and 3-digit RGB channels formatted accurately");
    const std::string delta_grid_256 = next_grid.Compose(false, &prev_grid);
    Check(delta_grid_256.find("\x1b[10;12H") != std::string::npos &&
          delta_grid_256.find("\x1b[38;5;21m") != std::string::npos, "256-color sequence formatted accurately");

    // Buffer-reusing Compose overload
    std::string reuse_buf;
    small.Compose(reuse_buf, true);
    Check(reuse_buf == frame, "buffer-reusing Compose matches string-returning Compose");
    const std::size_t cap_after_first = reuse_buf.capacity();
    small.Compose(reuse_buf, true, &small);
    Check(reuse_buf.empty() && reuse_buf.capacity() >= cap_after_first && reuse_buf.capacity() > 0,
          "unchanged incremental Compose clears buffer while retaining capacity");
    next_grid.Compose(reuse_buf, true);
    Check(reuse_buf == next_grid.Compose(true), "reusing buffer across Compose calls overwrites previous content");

    // getClip and PutUnchecked tests
    Check(!small.getClip().has_value(), "getClip returns nullopt initially");
    small.setClip(RL::SRect{RL::Position(0, 0), RL::Size(2, 1)});
    Check(small.getClip().has_value() && small.getClip()->size == RL::Size(2, 1), "getClip returns set clip");
    small.resetClip();
    Check(!small.getClip().has_value(), "getClip returns nullopt after resetClip");
    small.PutUnchecked(1, 0, U'Z', 0x123456, true, true);
    Check(small.At(1, 0).glyph == U'Z' && small.At(1, 0).bold && small.At(1, 0).inverse, "PutUnchecked writes cell directly");
    small.PutUnchecked(std::size_t{2}, U'Q', 0x654321, false, true);
    Check(small.At(2, 0).glyph == U'Q' && small.getCells()[2].inverse, "flat PutUnchecked writes directly by index");
    Check(small.getCells().size() == 3, "getCells returns span of screen cells");

    // Packed SCell layout and equality
    static_assert(sizeof(RL::SCell) == 12);
    static_assert(std::is_trivially_copyable_v<RL::SCell>);
    const RL::SCell cell_two_arg{U'a', 0xABCDEF};
    const RL::SCell cell_four_arg{U'a', 0xABCDEF, false, false};
    const RL::SCell cell_bold{U'a', 0xABCDEF, true, false};
    const RL::SCell cell_inv{U'a', 0xABCDEF, false, true};
    const RL::SCell cell_max_rgb{U'a', 0xFFFFFF, true, true};
    Check(cell_two_arg == cell_four_arg, "2-arg and 4-arg SCell initialization match");
    Check(cell_two_arg != cell_bold && cell_two_arg != cell_inv && cell_bold != cell_inv,
          "SCell equality distinguishes bold and inverse flags");
    Check(cell_max_rgb.glyph == U'a' && cell_max_rgb.rgb == 0xFFFFFF && cell_max_rgb.bold && cell_max_rgb.inverse,
          "packed SCell preserves full 24-bit RGB and flags");
    Check(RL::SCell{U'b', 0x123456} != RL::SCell{U'a', 0x123456} &&
          RL::SCell{U'a', 0x123457} != RL::SCell{U'a', 0x123456},
          "SCell equality distinguishes glyph and 24-bit RGB");

    // The ground under cells: written in 24-bit colour, as long as it
    // lasts, and taken back for cells without one; left out in 256 colours
    {
        RL::SCell lit{U'.', 0x808080};
        lit.background = 0x301800;
        Check(lit != RL::SCell{U'.', 0x808080}, "SCell equality distinguishes the background");

        RL::CScreen ground(RL::Size(4, 1));
        ground.Put(0, 0, U'a', 0x808080);
        ground.Put(1, 0, U'b', 0x808080);
        ground.Put(2, 0, U'c', 0x808080);
        ground.setBackground(0, 0, 0x301800);
        ground.setBackground(1, 0, 0x301800);
        const std::string composed = ground.Compose(true);
        const std::size_t laid = composed.find("48;2;48;24;0m");
        Check(laid != std::string::npos && composed.find("48;2;48;24;0m", laid + 1) == std::string::npos,
              "a background is written once for the cells it lies under");
        Check(composed.find("\x1b[49mc") != std::string::npos, "and taken back where there is none");
        Check(ground.Compose(false).find("48;") == std::string::npos, "in 256 colours there is none");

        // A space with a ground at the end of a row is not trimmed away
        RL::CScreen edge(RL::Size(3, 1));
        edge.setBackground(2, 0, 0x102030);
        Check(edge.Compose(true).find("48;2;16;32;48m ") != std::string::npos, "an empty cell shows its ground");

        // An inverse cell keeps its colour as its background
        RL::CScreen inverse(RL::Size(2, 1));
        inverse.Put(0, 0, U'x', 0x808080, false, true);
        inverse.setBackground(0, 0, 0x301800);
        Check(inverse.Compose(true).find("48;2;") == std::string::npos, "an inverse cell has no other ground");

        // Put draws a cell anew, without the ground that was there
        ground.Put(0, 0, U'z', 0x808080);
        Check(ground.At(0, 0).background == 0 && ground.At(1, 0).background == 0x301800, "a cell drawn over loses its ground");

        // Only what changed is written again
        RL::CScreen before = ground;
        ground.setBackground(3, 0, 0x000040);
        const std::string changed = ground.Compose(true, &before);
        Check(changed.find("48;2;0;0;64m") != std::string::npos && changed.find("48;2;48;24;0m") == std::string::npos,
              "a ground laid since is written, the rest kept");
    }

    // Analytical 256-color mapping across cube primaries, dark cutoff, grayscale ramp, and white
    const auto check_256 = [](std::uint32_t rgb, std::string_view expected_seq, std::string_view desc) {
        RL::CScreen s(RL::Size(2, 1));
        s.Put(0, 0, U'X', rgb);
        Check(s.Compose(false).find(expected_seq) != std::string::npos, desc);
    };
    check_256(0xFF0000, "\x1b[38;5;196m", "256-color maps red to 196");
    check_256(0x00FF00, "\x1b[38;5;46m", "256-color maps green to 46");
    check_256(0x0000FF, "\x1b[38;5;21m", "256-color maps blue to 21");
    check_256(0x0A0A0A, "\x1b[38;5;16m", "256-color dark cutoff maps to 16");
    check_256(0x808080, "\x1b[38;5;244m", "256-color mid-grey maps to ramp entry 244");
    check_256(0x3B6327, "\x1b[38;5;238m", "256-color redmean chooses nearest gray");
    check_256(0xFFFFFF, "\x1b[38;5;231m", "256-color white maps to cube entry 231");

    // 256-color mode deduplicates adjacent RGBs that map to the same palette code
    RL::CScreen dedup_screen(RL::Size(4, 1));
    dedup_screen.Put(0, 0, U'A', 0x0000FE);
    dedup_screen.Put(1, 0, U'B', 0x0000FF);
    const std::string dedup_256 = dedup_screen.Compose(false);
    const std::size_t first_21 = dedup_256.find("\x1b[38;5;21m");
    Check(first_21 != std::string::npos && dedup_256.find("\x1b[38;5;21m", first_21 + 1) == std::string::npos,
          "256-color mode emits palette code 21 only once for adjacent 0x0000FE and 0x0000FF");
    const std::string dedup_tc = dedup_screen.Compose(true);
    Check(dedup_tc.find("\x1b[38;2;0;0;254m") != std::string::npos &&
          dedup_tc.find("\x1b[38;2;0;0;255m") != std::string::npos,
          "true-color mode still emits distinct 24-bit colours for 0x0000FE and 0x0000FF");

    screen.Put(1, 0, U'a', 0);
    screen.Resize(RL::Size(12, 3));
    Check(screen.At(1, 0).glyph == U'a', "resizing to the same size keeps the content");
    screen.Resize(RL::Size(4, 2));
    Check(screen.getSize() == RL::Size(4, 2) && screen.At(0, 0).glyph == U' ', "resizing clears");

    // Dim and Blend tests (constexpr, noexcept, and runtime clamping)
    static_assert(noexcept(RL::Dim(0x8040FF, 50)));
    static_assert(noexcept(RL::Blend(0x000000, 0xFFFFFF, 50)));
    static_assert(RL::Dim(0x8040FF, 50) == 0x40207F);
    static_assert(RL::Dim(0xFFFFFF, 0) == 0x000000);
    static_assert(RL::Dim(0xFFFFFF, 100) == 0xFFFFFF);
    static_assert(RL::Blend(0x000000, 0x646464, 50) == 0x323232);
    static_assert(RL::Blend(0x102030, 0x506070, 0) == 0x102030);
    static_assert(RL::Blend(0x102030, 0x506070, 100) == 0x506070);

    Check(RL::Dim(0x8040FF, 50) == 0x40207F, "dimming scales every channel");
    Check(RL::Dim(0x8040FF, -20) == 0x000000, "dimming clamps negative percent to 0");
    Check(RL::Dim(0x8040FF, 150) == 0x8040FF, "dimming clamps percent > 100 to 100");
    Check(RL::Blend(0x000000, 0x646464, 50) == 0x323232, "blend mixes towards target colour");
    Check(RL::Blend(0x112233, 0x445566, -10) == 0x112233, "blend clamps negative percentage");
    Check(RL::Blend(0x112233, 0x445566, 150) == 0x445566, "blend clamps percentage above 100");

    // Text wraps between words, and its colour carries on across the break
    const auto lines = screen.WrapText("aaa bbb <key>ccc ddd", 7);
    Check(lines == std::vector<std::string> {"aaa bbb", "<key>ccc ddd"}, "words wrap at the width");
    Check(screen.WrapText("<key>aaa bbb ccc", 7) == std::vector<std::string> {"<key>aaa bbb", "<key>ccc"},
          "a colour carries on into the next line");
    Check(screen.WrapText("<x>aaa bbb ccc", 7) == std::vector<std::string> {"<x>aaa", "bbb ccc"},
          "what is no tag is text, and carries nothing on");
    Check(screen.WrapText("abcdefghij", 4) == std::vector<std::string> {"abcdefghij"}, "a word too long stays whole");
    Check(screen.WrapText("", 10).empty(), "nothing to wrap");
    Check(screen.WrapText("one   two three", 7) == std::vector<std::string> {"one two", "three"},
          "multiple spaces between words are handled correctly");
    Check(screen.WrapText("1 2 3 4 5 6", 3) == std::vector<std::string> {"1 2", "3 4", "5 6"},
          "tight budget wraps every two single-character words");
}

void TestCamera()
{
    using RL::CameraOrigin;
    const RL::Size map(100, 50);
    const RL::Size view(20, 10);

    Check(CameraOrigin(map, view, RL::Position(50, 25)) == RL::Position(40, 20), "the focus is in the middle");
    Check(CameraOrigin(map, view, RL::Position(3, 2)) == RL::Position(0, 0), "the top left corner stays put");
    Check(CameraOrigin(map, view, RL::Position(99, 49)) == RL::Position(80, 40), "the bottom right corner stays put");
    Check(CameraOrigin(RL::Size(10, 5), view, RL::Position(9, 4)) == RL::Position(0, 0),
          "a small map starts in the corner");
    Check(CameraOrigin(RL::Size(20, 10), view, RL::Position(15, 8)) == RL::Position(0, 0),
          "a map just as big as the view does not move");

    // Constexpr and noexcept verification
    static_assert(noexcept(CameraOrigin(map, view, RL::Position(50, 25))));
    static_assert(CameraOrigin(RL::Size(100, 50), RL::Size(20, 10), RL::Position(50, 25)) == RL::Position(40, 20));
    static_assert(CameraOrigin(RL::Size(10, 5), RL::Size(20, 10), RL::Position(9, 4)) == RL::Position(0, 0));

    // A view kept where it was while the focus stays three cells inside it
    const RL::Position kept(40, 20);
    Check(CameraOrigin(map, view, RL::Position(50, 25), kept, 3) == kept, "a focus well inside keeps the view");
    Check(CameraOrigin(map, view, RL::Position(43, 23), kept, 3) == kept &&
          CameraOrigin(map, view, RL::Position(56, 26), kept, 3) == kept, "and so does one just the margin inside");
    Check(CameraOrigin(map, view, RL::Position(42, 25), kept, 3) == RL::Position(32, 20),
          "nearer the left edge, the view is centred across, but kept up and down");
    Check(CameraOrigin(map, view, RL::Position(57, 25), kept, 3) == RL::Position(47, 20),
          "and nearer the right edge as well");
    Check(CameraOrigin(map, view, RL::Position(50, 22), kept, 3) == RL::Position(40, 17) &&
          CameraOrigin(map, view, RL::Position(50, 27), kept, 3) == RL::Position(40, 22),
          "nearer the top or the bottom, it is centred up and down");
    Check(CameraOrigin(map, view, RL::Position(90, 45), kept, 3) == RL::Position(80, 40),
          "a focus gone out of the view brings it after, clamped to the map");
    Check(CameraOrigin(map, view, RL::Position(1, 1), RL::Position(0, 0), 3) == RL::Position(0, 0) &&
          CameraOrigin(map, view, RL::Position(99, 49), RL::Position(80, 40), 3) == RL::Position(80, 40),
          "at the map's edge no margin is needed");
    Check(CameraOrigin(map, view, RL::Position(90, 45), RL::Position(95, 45), 3) == RL::Position(80, 40),
          "a view kept past the map's end, as after a resize, comes back onto it");
    Check(CameraOrigin(map, view, RL::Position(50, 26), kept, 5) == RL::Position(40, 21),
          "an axis too short for the margin on both sides is centred with every move");
    Check(CameraOrigin(RL::Size(10, 5), view, RL::Position(9, 4), RL::Position(3, 3), 3) == RL::Position(0, 0),
          "a map smaller than the view stays in the corner");

    // Walking on, the view moves once in so many steps rather than with
    // every one: here once in seven, as wide as the view less the margins
    {
        RL::Position origin = kept;
        int moves = 0;

        for (std::size_t x = 50; x <= 70; ++x) {
            const RL::Position next = CameraOrigin(map, view, RL::Position(x, 25), origin, 3);
            moves += next != origin;
            origin = next;
        }

        Check(moves == 2 && origin == RL::Position(54, 20), "a walk of twenty steps moves the view twice");
    }

    static_assert(noexcept(CameraOrigin(map, view, RL::Position(50, 25), kept, 3)));
    static_assert(CameraOrigin(RL::Size(100, 50), RL::Size(20, 10), RL::Position(50, 25), RL::Position(40, 20), 3) ==
                  RL::Position(40, 20));

    const RL::SRect area{RL::Position(2, 1), RL::Size(5, 3)};
    static_assert(noexcept(RL::OnScreen(area, RL::Position(10, 10), RL::Position(12, 11))));
    static_assert(RL::OnScreen(RL::SRect{RL::Position(2, 1), RL::Size(5, 3)},
                               RL::Position(10, 10), RL::Position(12, 11)) == RL::Position(4, 2));
    static_assert(!RL::OnScreen(RL::SRect{RL::Position(2, 1), RL::Size(5, 3)},
                                RL::Position(10, 10), RL::Position(15, 11)).has_value());

    Check(RL::OnScreen(area, RL::Position(10, 10), RL::Position(12, 11)) == RL::Position(4, 2) &&
          !RL::OnScreen(area, RL::Position(10, 10), RL::Position(15, 11)), "a map position is on screen where the view shows it");

    // Scalar OnScreen tests
    static_assert(noexcept(RL::OnScreen(area, RL::Position(10, 10), 12, 11)));
    static_assert(RL::OnScreen(RL::SRect{RL::Position(2, 1), RL::Size(5, 3)},
                               RL::Position(10, 10), 12, 11) == RL::Position(4, 2));

    // ToMap tests (constexpr and runtime inverse mapping)
    static_assert(noexcept(RL::ToMap(area, RL::Position(10, 10), RL::Position(4, 2))));
    static_assert(noexcept(RL::ToMap(area, RL::Position(10, 10), 4, 2)));
    static_assert(RL::ToMap(RL::SRect{RL::Position(2, 1), RL::Size(5, 3)},
                            RL::Position(10, 10), RL::Position(4, 2)) == RL::Position(12, 11));
    static_assert(RL::ToMap(RL::SRect{RL::Position(2, 1), RL::Size(5, 3)},
                            RL::Position(10, 10), 4, 2) == RL::Position(12, 11));
    static_assert(!RL::ToMap(RL::SRect{RL::Position(2, 1), RL::Size(5, 3)},
                             RL::Position(10, 10), 1, 1).has_value());
    static_assert(!RL::ToMap(RL::SRect{RL::Position(2, 1), RL::Size(5, 3)},
                             RL::Position(10, 10), 7, 1).has_value());

    Check(RL::OnScreen(area, RL::Position(10, 10), 12, 11) == RL::Position(4, 2),
          "scalar OnScreen matches Position overload");
    Check(RL::ToMap(area, RL::Position(10, 10), RL::Position(4, 2)) == RL::Position(12, 11) &&
          RL::ToMap(area, RL::Position(10, 10), 4, 2) == RL::Position(12, 11) &&
          !RL::ToMap(area, RL::Position(10, 10), 0, 0),
          "ToMap translates screen position back to map position within area");

    // Drawn cell by cell as the caller says, the camera and the edges kept
    // by the library: only what is on the map, in the area and on the
    // screen is asked about, and nothing leaves the screen as it is
    RL::CScreen screen(RL::Size(8, 5));
    screen.Put(3, 2, U'x', 0);
    std::size_t asked = 0;
    RL::DrawMap(screen, RL::Size(4, 10), area, RL::Position(1, 1), [&](RL::Position pos) -> std::optional<RL::SCell> {
        ++asked;

        if (pos == RL::Position(2, 2))
        {
            return std::nullopt;
        }

        return RL::SCell{pos.x == 1 ? U'a' : U'b', 0x102030};
    });
    Check(asked == 9, "only positions on the map and in the area are asked about");
    Check(Row(screen, 1) == U"  abb   " && Row(screen, 2) == U"  axb   " && screen.At(2, 1).rgb == 0x102030,
          "each is drawn as the caller says, or left as it was");

    const RL::CMap tiles = RL::tests::MakeMap({"T.", "~^"});
    RL::CScreen whole(RL::Size(3, 3));
    RL::DrawMap(whole, tiles, RL::SRect{RL::Position(1, 1), RL::Size(2, 2)});
    Check(whole.At(1, 1).glyph == U'T' && whole.At(2, 2).glyph == U'^', "a map's own tiles are drawn as they look");

    // DrawMap with direct SCell return (without std::optional wrapping)
    RL::CScreen direct_screen(RL::Size(4, 4));
    RL::DrawMap(direct_screen, RL::Size(2, 2), RL::SRect{RL::Position(1, 1), RL::Size(2, 2)}, RL::Position(0, 0),
    [](RL::Position p) -> RL::SCell {
        return RL::SCell{p.x == 0 ? U'#' : U'.', 0xFFFFFF};
    });
    Check(direct_screen.At(1, 1).glyph == U'#' && direct_screen.At(2, 1).glyph == U'.', "DrawMap works with direct SCell return type");

    // DrawMap respecting active screen clipping
    RL::CScreen clipped_screen(RL::Size(5, 5));
    clipped_screen.setClip(RL::SRect{RL::Position(1, 1), RL::Size(2, 2)});
    RL::DrawMap(clipped_screen, tiles, RL::SRect{RL::Position(0, 0), RL::Size(4, 4)});
    Check(clipped_screen.At(0, 0).glyph == U' ' && clipped_screen.At(1, 1).glyph == U'^', "DrawMap respects active screen clip");

    // PrintMap with ostream buffer test
    std::ostringstream printed;
    RL::PrintMap(tiles, printed);
    const std::string printed_str = printed.str();
    Check(!printed_str.empty(), "PrintMap produces output to ostream");
    Check(printed_str.find("T") != std::string::npos && printed_str.find("^") != std::string::npos,
          "PrintMap emits correct tile glyphs");
    Check(printed_str.find("\x1b[0m\n") != std::string::npos,
          "PrintMap resets colors at end of line");

    // Geometric viewport pre-clipping tests
    RL::CScreen no_overlap_screen(RL::Size(10, 10));
    no_overlap_screen.setClip(RL::SRect{RL::Position(0, 0), RL::Size(2, 2)});
    std::size_t asked_clipped = 0;
    RL::DrawMap(no_overlap_screen, RL::Size(10, 10), RL::SRect{RL::Position(5, 5), RL::Size(3, 3)}, RL::Position(0, 0),
    [&](RL::Position) -> RL::SCell {
        ++asked_clipped;
        return RL::SCell{U'X', 0xFFFFFF};
    });
    Check(asked_clipped == 0, "DrawMap exits immediately when clip does not intersect area");

    RL::CScreen partial_clip_screen(RL::Size(10, 10));
    partial_clip_screen.setClip(RL::SRect{RL::Position(2, 2), RL::Size(2, 2)});
    std::size_t asked_partial = 0;
    RL::DrawMap(partial_clip_screen, RL::Size(10, 10), RL::SRect{RL::Position(1, 1), RL::Size(3, 3)}, RL::Position(0, 0),
    [&](RL::Position) -> RL::SCell {
        ++asked_partial;
        return RL::SCell{U'P', 0xFFFFFF};
    });
    Check(asked_partial == 4, "DrawMap only queries visible cells in clip intersection");
    Check(partial_clip_screen.At(2, 2).glyph == U'P' && partial_clip_screen.At(3, 3).glyph == U'P' &&
          partial_clip_screen.At(1, 1).glyph == U' ', "partial clip draws exactly in intersection");

    // Tile map drawing with origin offset and linear stride
    const RL::CMap map4x4 = RL::tests::MakeMap({".:T^", "&~:T", "^.:~", "~^&."});
    RL::CScreen stride_screen(RL::Size(6, 6));
    RL::DrawMap(stride_screen, map4x4, RL::SRect{RL::Position(1, 1), RL::Size(3, 3)}, RL::Position(1, 1));
    Check(stride_screen.At(1, 1).glyph == U'~' && stride_screen.At(2, 1).glyph == U'.' && stride_screen.At(3, 1).glyph == U'T',
          "stride DrawMap correctly blits first row with origin offset");
    Check(stride_screen.At(1, 2).glyph == U'"' && stride_screen.At(2, 2).glyph == U'.' && stride_screen.At(3, 2).glyph == U'~',
          "stride DrawMap correctly blits second row with origin offset");
    Check(stride_screen.At(1, 3).glyph == U'^' && stride_screen.At(2, 3).glyph == U'&' && stride_screen.At(3, 3).glyph == U'"',
          "stride DrawMap correctly blits third row with origin offset");
    Check(stride_screen.At(0, 0).glyph == U' ' && stride_screen.At(4, 4).glyph == U' ',
          "unpainted cells outside viewport remain untouched");
}
