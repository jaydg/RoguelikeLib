//////////////////////////////////////////////////////////////////////////
// Windows
//
// Windows drawn over a screen: framed, with a title, moved and resized
// with the mouse, and closed with the × in the top right corner. A window
// floats over everything else, or is docked to an edge, where it takes the
// room it needs from what is left for the rest - a log along the bottom of
// the screen, for instance, with the map above it.
//
// Windows docked to the same edge that are put in one tab group share the
// room they take: one frame, with the tabs of the group under its title,
// of which one window shows at a time.
//
// What a window shows is its own business: a window is a class derived
// from CWindow, which describes its content (see rtui.content), or draws it
// into the rectangle inside its frame itself. CWindowManager knows which
// windows are open, lays them out, has their frames drawn and handles the
// mouse:
//
// dragging the title bar          moves a floating window
// dragging the right or bottom
// edge, or the corner ◢           resizes it
// dragging it to an edge          docks it there
// dragging a docked window's
// inner edge                      resizes it
// dragging its title              floats it again
// double-clicking the title       makes it large, or small again
// clicking ×                      closes it - or all of its tab
// group, as the window's options say
// clicking a tab                  shows its window, in place of the
// others of its tab group
// the wheel                       scrolls it, if it scrolls
//
// The windows belong to the caller; the manager only refers to them, and
// a window has to be closed before it goes away.
//
// The manager lays out and handles the mouse in cells; what it draws, it
// has a painter draw (CPainter): the frames, the tabs, the scroll bars and
// what is inside them. CCellPainter draws them in the cells of a screen,
// with lines; another painter may draw them otherwise, in pixels, say.
//////////////////////////////////////////////////////////////////////////

module;

export module rtui.windows;

export import rtui.content;
export import rtui.mouse;
export import rl.position;
export import rtui.screen;
export import rtui.terminal;
import std;

export namespace RL
{

enum class EDock {
    None,
    Top,
    Bottom,
    Left,
    Right
};

// Restrictions can be combined with bitwise OR. None keeps the default
// movable, resizable and closable behavior. CloseTabGroup has the close
// button of a window in a tab group close all of the group, as one window
// of several tabs.
enum class EWindowOptions : unsigned {
    None = 0,
    NoResize = 1 << 0,
    NoMove = 1 << 1,
    NoClose = 1 << 2,
    NoUndock = 1 << 3,
    CloseTabGroup = 1 << 4
};

constexpr EWindowOptions operator|(EWindowOptions a, EWindowOptions b)
{
    return static_cast<EWindowOptions>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

constexpr EWindowOptions operator&(EWindowOptions a, EWindowOptions b)
{
    return static_cast<EWindowOptions>(static_cast<unsigned>(a) & static_cast<unsigned>(b));
}

constexpr EWindowOptions& operator|=(EWindowOptions& a, EWindowOptions b)
{
    a = a | b;
    return a;
}

struct SWindowStyle {
    std::uint32_t frame = 0x707070;
    std::uint32_t title = 0xA0A0A0;

    // The window on top, which the last click went to
    std::uint32_t focused_frame = 0xC0C0C0;
    std::uint32_t focused_title = 0xFFFFFF;

    // The frame of what pops up over the rest, such as a tooltip
    std::uint32_t popup_frame = 0x707070;

    // How bright what is under a window shows through where it has
    // nothing to show itself, per cent: none by default, a sixth (16) to
    // see the map behind it faintly
    int faint = 0;
};

// Where a window is, and how it is shown, e.g. to keep it for next time
struct SWindowLayout {
    bool open = false;
    EDock dock = EDock::None;

    // Rows of a window docked to the top or bottom, columns of one docked
    // to the left or right, its frame included
    std::size_t dock_size = 0;

    // Of windows docked to the same edge, the one docked first is laid out
    // nearest to it
    std::uint64_t docked_at = 0;

    // Where it floats when it is not docked
    SRect floating;

    // The tab group it is in: docked to the same edge, windows of one
    // group share a frame and show as tabs of it, 0 for none
    std::uint64_t tab_group = 0;

    // Zero spans the available width (top/bottom) or height (left/right).
    std::size_t dock_cross_size = 0;

    bool operator==(const SWindowLayout&) const = default;
};

// How many lines a turn of the wheel scrolls
constexpr int scroll_lines = 3;

class CWindow
{
private:
    friend class CWindowManager;

    std::string title;
    std::optional<std::string> frame_title;

    // The look of its frame, for a painter that draws frames of more than
    // one look: a name it knows, empty for its first
    std::string style;
    SRect floating;
    Size min_size;
    EWindowOptions options;
    EDock dock = EDock::None;
    std::size_t dock_size = 0;
    std::size_t dock_cross_size = 0;

    // When it was docked: windows docked first are laid out nearest to
    // the edge
    std::uint64_t docked_at = 0;

    // The tab group it is in, 0 for none: docked to the same edge,
    // windows of one group share a frame, one at a time behind tabs
    std::uint64_t tab_group = 0;

    // Where it was laid out last; empty when there was no room for it
    SRect frame;

    // The window it is attached to, if any: laid out beside it, on the
    // side given, so large, as long as both are open; it follows the other
    // as that moves, and a press on it raises the other
    CWindow* host = nullptr;
    EDock host_side = EDock::Left;
    Size host_size;

    // How large it was before a double-click on its title made it larger
    // or smaller, to go back to with the next: floating, or docked
    std::optional<SRect> restore_floating;
    std::optional<std::size_t> restore_dock_size;

public:
    // A window that floats at first where it is given, and is never made
    // smaller than its minimum size, frame included
    CWindow(std::string a_title, const SRect& a_floating, Size a_min_size = Size(12, 3),
            EWindowOptions a_options = EWindowOptions::None)
        : title(std::move(a_title)), floating(a_floating),
          min_size(std::max<std::size_t>(a_min_size.x, 5), std::max<std::size_t>(a_min_size.y, 3)), options(a_options)
    {
    }

    CWindow(std::string title, const SRect& floating, EWindowOptions options, Size min_size = Size(12, 3))
        : CWindow(std::move(title), floating, min_size, options)
    {
    }

    [[nodiscard]] bool hasOption(EWindowOptions option) const
    {
        return (options & option) != EWindowOptions::None;
    }

    [[nodiscard]] EWindowOptions getOptions() const
    {
        return options;
    }

    CWindow(const CWindow&) = delete;
    CWindow& operator=(const CWindow&) = delete;
    virtual ~CWindow() = default;

    // What the window shows, described, for a painter to draw; and where
    // its links were drawn last, for the window to find them
    [[nodiscard]] virtual SContent Content()
    {
        return {};
    }

    std::vector<SHit> hits;

    // Where the mouse was when it last pressed on the window, in pixels,
    // where the console knows (see SHit::IsAt())
    std::optional<SPoint> pointer;

    // What a painter that does not draw in cells draws inside the window:
    // its content, by default; a window that scrolls it, the content in a
    // part that scrolls
    [[nodiscard]] virtual SContent Shown()
    {
        return Content();
    }

    // Told the room inside its frame, before such a painter draws it, as
    // Draw() is told it in cells
    virtual void Prepare(const SRect& inside)
    {
        static_cast<void>(inside);
    }

    // Draws what the window shows into `inside`, the window within its
    // frame, which has been cleared, in cells: by default its content.
    // Drawing is clipped to it.
    virtual void Draw(CScreen& screen, const SRect& inside)
    {
        hits.clear();
        PaintCells(screen, inside, Content(), &hits);
    }

    // The wheel was turned over the window: up, with lines below zero, or
    // down
    virtual void Scroll(int lines)
    {
        static_cast<void>(lines);
    }

    // A button was pressed inside, at a position from the corner of the
    // inside
    virtual void Click(Position at, EMouseButton button)
    {
        static_cast<void>(at);
        static_cast<void>(button);
    }

    // Keyboard input for the focused window. Return true when consumed;
    // false lets the application handle shortcuts or other unhandled keys.
    virtual bool HandleKey(const SKey& key)
    {
        static_cast<void>(key);
        return false;
    }

    // Called after Draw() has laid out the content. No value means no
    // indicators. Indicators show position; input stays with the window.
    [[nodiscard]] virtual std::optional<SScrollInfo> getScrollInfo() const
    {
        return std::nullopt;
    }

    [[nodiscard]] virtual bool supportsScrollDragging() const
    {
        return false;
    }

    // Called for thumb dragging and page clicks. The manager clamps the
    // requested offset to the reported content and viewport dimensions.
    virtual void setScrollOffset(Position offset)
    {
        static_cast<void>(offset);
    }

    [[nodiscard]] const std::string& getTitle() const
    {
        return title;
    }

    void setTitle(std::string a_title)
    {
        title = std::move(a_title);
    }

    void setStyle(std::string a_style)
    {
        style = std::move(a_style);
    }

    [[nodiscard]] const std::string& getStyle() const
    {
        return style;
    }

    // An optional frame heading independent of the window's tab label.
    void setFrameTitle(std::string heading)
    {
        frame_title = std::move(heading);
    }

    [[nodiscard]] const std::string& getFrameTitle() const
    {
        return frame_title ? *frame_title : title;
    }

    // Where the window was laid out last, frame included
    [[nodiscard]] const SRect& getFrame() const
    {
        return frame;
    }

    [[nodiscard]] EDock getDock() const
    {
        return dock;
    }

    [[nodiscard]] std::size_t getDockSize() const
    {
        return dock_size;
    }

    // The tab group the window shares a frame with when docked to the
    // same edge as the others of it, 0 for none
    [[nodiscard]] std::uint64_t getTabGroup() const
    {
        return tab_group;
    }

    [[nodiscard]] const SRect& getFloating() const
    {
        return floating;
    }

    [[nodiscard]] Size getMinSize() const
    {
        return min_size;
    }
};

// A tab of a group, as it is drawn: its window's title, the box it is
// drawn in, and whether it is the one that shows
struct STabLook {
    std::string title;
    SRect box;
    bool active = false;
};

// A window's frame, as it is drawn: where, its title, whether it is the
// window on top, whether it has a close button and a corner to resize it
// by; the tabs of its group under the title, if it has room for them, the
// strip they are in its second row; whether it is docked; and its look,
// as its window names it
struct SFrameLook {
    SRect frame;
    std::string title;
    bool focused = false;
    bool closable = false;
    bool grip = false;
    std::optional<std::vector<STabLook>> tabs = std::nullopt;
    EDock dock = EDock::None;
    std::string style = {};
};

// A scroll bar on a frame's edge: upright or across, the track it runs
// along, where its thumb starts on it and how long it is
struct SScrollLook {
    bool vertical = true;
    SRect track;
    std::size_t start = 0;
    std::size_t thumb = 0;
    bool focused = false;
    bool buttons = false;
    bool can_back = false;
    bool can_forward = false;
};

// Something shown over the rest a while, such as what is known of
// whatever the mouse rests on: where, its title as markup, and its content
struct SPopupLook {
    SRect box;
    std::string title;
};

// What draws the windows, as the manager lays them out: in the cells of a
// screen, or in pixels with frames of its own
class CPainter
{
public:
    virtual ~CPainter() = default;

    // The room inside a frame cleared, before anything is drawn in it
    virtual void Clear(const SRect& interior) = 0;

    virtual void Frame(const SFrameLook& frame) = 0;

    // What a window shows, inside its frame
    virtual void Inside(CWindow& window, const SRect& inside) = 0;

    virtual void ScrollBar(const SScrollLook& bar) = 0;

    virtual void Popup(const SPopupLook& popup, const SContent& content) = 0;

    /// Text laid over what is drawn, in a box, without a frame or a ground
    /// of its own: kept readable by what the painter puts about its letters,
    /// such as a message over a map
    virtual void Caption(const SRect& box, const SContent& content) = 0;
};

// The painter of a screen of cells: frames of lines, in the colours of a
// style; a window's inside drawn by the window, clipped to it
class CCellPainter final : public CPainter
{
private:
    CScreen& screen;
    SWindowStyle style;

    // How many columns text takes: its characters, which UTF-8 makes of
    // one byte or several
    [[nodiscard]] static std::size_t Columns(std::string_view text)
    {
        return static_cast<std::size_t>(std::ranges::count_if(text, [](char c) {
            return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
        }));
    }

    // The tabs in the strip under the title, and the rule under them that
    // the frame's sides turn into
    void Tabs(const SFrameLook& look, const std::vector<STabLook>& tabs)
    {
        const SRect& frame = look.frame;
        const std::size_t strip = frame.corner.y + 1;
        const std::size_t rule = strip + 1;
        const std::size_t right = frame.Right() - 1;
        const std::uint32_t colour = look.focused ? style.focused_frame : style.frame;

        screen.Put(frame.corner.x, rule, U'├', colour);
        screen.Put(right, rule, U'┤', colour);

        for (std::size_t x = frame.corner.x + 1; x < right; ++x) {
            screen.Put(x, rule, U'─', colour);
        }

        for (const STabLook& tab : tabs) {
            const std::size_t x0 = tab.box.corner.x;
            const std::size_t size = tab.box.size.x;

            // The top of the box the tab is in; its sides come down to
            // the rule, which closes it there
            screen.Put(x0, strip, U'┌', colour);
            screen.Put(x0 + size - 1, strip, U'┐', colour);

            for (std::size_t x = x0 + 1; x + 1 < x0 + size; ++x) {
                screen.Put(x, strip, U'─', colour);
            }

            // The tab that shows takes its title bold and inverse, so
            // that it stands out from the others of the strip. A tab
            // shortened shows as much of its title as fits, without the
            // spaces around it, or with the one before it while there is
            // room for that
            const std::size_t title = Columns(tab.title);
            const std::string text = size >= title + 4 ? " " + tab.title + " " : size == title + 3 ? " " + tab.title : tab.title;
            screen.setClip({Position(x0 + 1, strip), Size(size - 2, 1)});
            screen.Print(x0 + 1, strip, text, tab.active && look.focused ? style.focused_title : style.title, tab.active, tab.active);
            screen.resetClip();

            // The rule meets the sides of the box coming down to it
            screen.Put(x0, rule, U'┴', colour);
            screen.Put(x0 + size - 1, rule, U'┴', colour);
        }
    }

public:
    CCellPainter(CScreen& a_screen, const SWindowStyle& a_style) : screen(a_screen), style(a_style) {}

    void Clear(const SRect& interior) override
    {
        for (std::size_t y = interior.corner.y; y < interior.Bottom(); ++y) {
            for (std::size_t x = interior.corner.x; x < interior.Right(); ++x) {
                const bool on = x < screen.getSize().x && y < screen.getSize().y;
                const SCell under = on ? screen.At(x, y) : SCell{};

                if (style.faint > 0 && on && !under.inverse && under.glyph != U' ') {
                    screen.Put(x, y, under.glyph, Dim(under.rgb, style.faint));
                } else {
                    screen.Put(x, y, U' ', default_text_colour);
                }

                // (and the ground under it, as dim)
                if (style.faint > 0 && on && !under.inverse && under.background != 0) {
                    screen.setBackground(x, y, Dim(under.background, style.faint));
                }
            }
        }
    }

    void Frame(const SFrameLook& look) override
    {
        const SRect& frame = look.frame;
        const std::uint32_t colour = look.focused ? style.focused_frame : style.frame;
        const std::size_t right = frame.Right() - 1;
        const std::size_t bottom = frame.Bottom() - 1;

        for (std::size_t x = frame.corner.x + 1; x < right; ++x) {
            screen.Put(x, frame.corner.y, U'─', colour);
            screen.Put(x, bottom, U'─', colour);
        }

        for (std::size_t y = frame.corner.y + 1; y < bottom; ++y) {
            screen.Put(frame.corner.x, y, U'│', colour);
            screen.Put(right, y, U'│', colour);
        }

        screen.Put(frame.corner.x, frame.corner.y, U'┌', colour);
        screen.Put(right, frame.corner.y, U'┐', colour);
        screen.Put(frame.corner.x, bottom, U'└', colour);
        screen.Put(right, bottom, look.grip ? U'◢' : U'┘', colour);

        if (look.closable) {
            screen.Put(right - 1, frame.corner.y, U'×', colour);
        }

        screen.setClip({Position(frame.corner.x + 1, frame.corner.y), Size(frame.size.x - (look.closable ? 3 : 2), 1)});
        screen.Print(frame.corner.x + 1, frame.corner.y, " " + look.title + " ", look.focused ? style.focused_title : style.title);
        screen.resetClip();

        if (look.tabs) {
            Tabs(look, *look.tabs);
        }
    }

    void Inside(CWindow& window, const SRect& inside) override
    {
        screen.setClip(inside);
        window.Draw(screen, inside);
        screen.resetClip();
    }

    // The track runs along the frame's edge, the thumb a filled stretch of it
    void ScrollBar(const SScrollLook& bar) override
    {
        const std::uint32_t colour = bar.focused ? style.focused_frame : style.frame;
        const std::size_t length = bar.vertical ? bar.track.size.y : bar.track.size.x;

        for (std::size_t index = 0; index < length; ++index) {
            const bool selected = index >= bar.start && index - bar.start < bar.thumb;
            const char32_t glyph = bar.buttons && index == 0 ? (bar.vertical ? U'▲' : U'◄') :
                                   bar.buttons && index == length - 1 ? (bar.vertical ? U'▼' : U'►') :
                                   selected ? U' ' : bar.vertical ? U'│' : U'─';
            screen.Put(bar.vertical ? bar.track.corner.x : bar.track.corner.x + index,
                       bar.vertical ? bar.track.corner.y + index : bar.track.corner.y,
                       glyph, colour, false, selected);
        }
    }

    // A box of lines, its title in its top, its content inside
    void Popup(const SPopupLook& popup, const SContent& content) override
    {
        const SRect& box = popup.box;

        if (box.size.x < 2 || box.size.y < 2) {
            return;
        }

        const std::size_t right = box.Right() - 1;
        const std::size_t bottom = box.Bottom() - 1;
        Clear(box);

        for (std::size_t x = box.corner.x + 1; x < right; ++x) {
            screen.Put(x, box.corner.y, U'─', style.popup_frame);
            screen.Put(x, bottom, U'─', style.popup_frame);
        }

        for (std::size_t y = box.corner.y + 1; y < bottom; ++y) {
            screen.Put(box.corner.x, y, U'│', style.popup_frame);
            screen.Put(right, y, U'│', style.popup_frame);
        }

        screen.Put(box.corner.x, box.corner.y, U'┌', style.popup_frame);
        screen.Put(right, box.corner.y, U'┐', style.popup_frame);
        screen.Put(box.corner.x, bottom, U'└', style.popup_frame);
        screen.Put(right, bottom, U'┘', style.popup_frame);

        const SRect inner = box.Inset(1);

        if (!popup.title.empty() && box.size.x > 4) {
            screen.setClip({Position(inner.corner.x, box.corner.y), Size(inner.size.x, 1)});
            screen.Print(inner.corner.x, box.corner.y, " " + popup.title + " ");
            screen.resetClip();
        }

        screen.setClip(inner);
        PaintCells(screen, inner, content);
        screen.resetClip();
    }

    // The rows the text takes cleared, then the text in them
    void Caption(const SRect& box, const SContent& content) override
    {
        Clear(box);
        screen.setClip(box);
        PaintCells(screen, box, content);
        screen.resetClip();
    }
};

class CWindowManager
{
private:
    // The open windows, the one on top last
    std::vector<CWindow*> windows;

    // Where windows go, as laid out last
    SRect area;

    SWindowStyle style;
    bool allow_tab_undocking = true;
    bool allow_tab_closing = true;
    std::uint64_t next_docked_at = 1;
    std::uint64_t next_tab_group = 1;

    enum class EGrab {
        Move,
        Undock,
        ResizeRight,
        ResizeBottom,
        ResizeCorner,
        ResizeDock,
        ResizeDockCross
    };

    // A window being dragged, and where it was taken hold of, from the
    // corner of its frame
    struct SDrag {
        CWindow* window = nullptr;
        EGrab grab = EGrab::Move;
        Position offset{0, 0};

        // Where the button was pressed, and whether the mouse has left
        // that cell since: a window only clicked is not moved
        Position from{0, 0};
        bool moved = false;
    };

    std::optional<SDrag> drag;

    struct SScrollDrag {
        CWindow* window;
        bool vertical;
        std::size_t grab;
    };

    std::optional<SScrollDrag> scroll_drag;

    struct SScrollAxis {
        std::size_t length;
        std::size_t thumb;
        std::size_t start;
        std::size_t maximum;
    };

    static SScrollAxis ScrollAxis(std::size_t length, std::size_t content, std::size_t viewport, std::size_t offset)
    {
        if (length == 0 || viewport == 0 || content <= viewport) {
            return {length, 0, 0, 0};
        }

        const std::size_t thumb = std::clamp(static_cast<std::size_t>(
                                                 static_cast<long double>(viewport) / content * length), std::size_t{1}, length);
        const std::size_t maximum = content - viewport;
        const std::size_t start = static_cast<std::size_t>(
                                      static_cast<long double>(std::min(offset, maximum)) / maximum * (length - thumb));
        return {length, thumb, start, maximum};
    }

    bool PressScroll(CWindow& window, const SMouse& mouse)
    {
        const auto info = window.getScrollInfo();
        const SRect inside = ContentRect(window);

        if (mouse.button != EMouseButton::Left || !window.supportsScrollDragging() || !info || inside.Empty()) {
            return false;
        }

        const bool vertical = mouse.position.x == window.frame.Right() - 1 &&
                              mouse.position.y >= inside.corner.y && mouse.position.y < inside.Bottom();
        const bool horizontal = mouse.position.y == window.frame.Bottom() - 1 &&
                                mouse.position.x >= inside.corner.x && mouse.position.x < inside.Right();

        if (!vertical && !horizontal) {
            return false;
        }

        const std::size_t length = vertical ? inside.size.y : inside.size.x;
        const bool buttons = length >= 3;
        const auto axis = ScrollAxis(length - (buttons ? 2 : 0),
                                     vertical ? info->content.y : info->content.x,
                                     vertical ? info->viewport.y : info->viewport.x,
                                     vertical ? info->offset.y : info->offset.x);

        if (axis.thumb == 0) {
            return false;
        }

        Raise(window);
        title_click.reset();
        const std::size_t position = vertical ? mouse.position.y - inside.corner.y : mouse.position.x - inside.corner.x;

        if (buttons && (position == 0 || position == length - 1)) {
            Position offset = info->offset;
            std::size_t& value = vertical ? offset.y : offset.x;
            value = std::min(value, axis.maximum);
            if (position == 0) {
                value -= std::min(value, std::size_t{1});
            } else {
                value += std::min(axis.maximum - value, std::size_t{1});
            }
            window.setScrollOffset(offset);
            return true;
        }
        const std::size_t at = position - (buttons ? 1 : 0);

        if (at >= axis.start && at - axis.start < axis.thumb) {
            scroll_drag = SScrollDrag{&window, vertical, at - axis.start};
        } else {
            Position offset = info->offset;
            std::size_t& value = vertical ? offset.y : offset.x;
            value = std::min(value, axis.maximum);
            const std::size_t page = vertical ? info->viewport.y : info->viewport.x;
            value = at < axis.start ? value - std::min(page, value) : value + std::min(page, axis.maximum - value);
            window.setScrollOffset(offset);
        }

        return true;
    }

    void DragScroll(Position pos)
    {
        CWindow& window = *scroll_drag->window;
        const auto info = window.getScrollInfo();
        const SRect inside = ContentRect(window);
        const bool vertical = scroll_drag->vertical;

        if (!info || inside.Empty() || !window.supportsScrollDragging()) {
            scroll_drag.reset();
            return;
        }

        const std::size_t length = vertical ? inside.size.y : inside.size.x;
        const bool buttons = length >= 3;
        const auto axis = ScrollAxis(length - (buttons ? 2 : 0),
                                     vertical ? info->content.y : info->content.x,
                                     vertical ? info->viewport.y : info->viewport.x,
                                     vertical ? info->offset.y : info->offset.x);

        if (axis.thumb == 0 || axis.length == axis.thumb) {
            return;
        }

        const std::size_t coordinate = vertical ? pos.y : pos.x;
        const std::size_t corner = (vertical ? inside.corner.y : inside.corner.x) + (buttons ? 1 : 0);
        const std::size_t relative = coordinate > corner ? coordinate - corner : 0;
        const std::size_t start = std::min(relative - std::min(relative, scroll_drag->grab), axis.length - axis.thumb);
        Position offset = info->offset;
        (vertical ? offset.y : offset.x) = static_cast<std::size_t>(std::round(
                                                                        static_cast<long double>(start) / (axis.length - axis.thumb) * axis.maximum));
        window.setScrollOffset(offset);
    }


    // Two clicks on a window's title within this time are a double-click
    static constexpr std::chrono::milliseconds double_click_time{400};

    // The last click on a window's title, to tell a double-click by
    struct STitleClick {
        CWindow* window = nullptr;
        Position at{0, 0};
        std::chrono::steady_clock::time_point time;
    };

    std::optional<STitleClick> title_click;

    static bool Vertical(EDock dock)
    {
        return dock == EDock::Top || dock == EDock::Bottom;
    }

    // Docked windows first, those docked first at the bottom; then the
    // floating ones, the one on top last
    [[nodiscard]] std::vector<CWindow*> InDrawingOrder() const
    {
        std::vector<CWindow*> order;

        for (CWindow* window : windows) {
            if (window->dock != EDock::None) {
                order.push_back(window);
            }
        }

        std::ranges::sort(order, {}, &CWindow::docked_at);

        for (CWindow* window : windows) {
            if (window->dock == EDock::None) {
                order.push_back(window);
            }
        }

        return order;
    }

    // The open windows in the tab group of `window`, docked to its edge
    // and ordered as they were docked. Fewer than two of them, and it
    // shares its frame with nobody - not even with those of its group
    // docked to another edge
    [[nodiscard]] std::vector<CWindow*> TabGroup(const CWindow& window) const
    {
        if (window.tab_group == 0 || window.dock == EDock::None) {
            return {};
        }

        std::vector<CWindow*> group;

        for (CWindow* candidate : windows) {
            if (candidate->tab_group == window.tab_group && candidate->dock == window.dock) {
                group.push_back(candidate);
            }
        }

        if (group.size() < 2) {
            return {};
        }

        std::ranges::stable_sort(group, {}, &CWindow::docked_at);
        return group;
    }

    // The tab of a group that shows: the one of them raised last. All of
    // a group is open, so one of them always is
    [[nodiscard]] CWindow* Active(const std::vector<CWindow*>& group) const
    {
        CWindow* active = nullptr;

        for (CWindow* window : windows) {
            if (std::ranges::find(group, window) != group.end()) {
                active = window;
            }
        }

        return active;
    }

    // Where the tabs of a group are drawn, in the strip under the title
    struct STab {
        CWindow* window = nullptr;
        std::size_t x = 0;     // column the box starts at
        std::size_t size = 0;  // cells the box takes, the ┌┐ included
    };

    // How many columns text takes: its characters, which UTF-8 makes of
    // one byte or several
    [[nodiscard]] static std::size_t Columns(std::string_view text)
    {
        return static_cast<std::size_t>(std::ranges::count_if(text, [](char c) {
            return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
        }));
    }

    // Where each tab of a group is drawn. A tab is its window's title in
    // a box, a space either side of it, with a space after the frame before
    // the first tab and one between tabs. When they do not all fit so, the
    // strip is shared evenly: a tab shorter than its share keeps its size,
    // and leaves the rest to the others, which are shortened alike. When
    // even three columns a tab - a letter in its box - do not fit with the
    // spaces, the spaces go; only then are the last left out.
    [[nodiscard]] std::vector<STab> TabsIn(const std::vector<CWindow*>& group, const SRect& frame) const
    {
        const std::size_t first = frame.corner.x + 1;  // the first column inside the frame
        const std::size_t last = frame.Right() - 2;    // the last column the strip has
        const std::size_t strip = last >= first ? last - first + 1 : 0;
        const std::size_t count = group.size();
        std::vector<std::size_t> sizes;

        for (const CWindow* window : group) {
            sizes.push_back(Columns(window->title) + 4);
        }

        // The spaces before and between the tabs, while there is room
        // for them
        const std::size_t spaced = count;
        const bool spaces = strip >= spaced + 3 * count;
        const std::size_t gaps = spaces ? spaced : 0;
        const std::size_t room = strip > gaps ? strip - gaps : 0;
        const std::size_t shown = std::min(count, room / 3);
        std::size_t wanted = 0;

        for (std::size_t index = 0; index < shown; ++index) {
            wanted += sizes[index];
        }

        if (wanted > room) {
            // Shared evenly, the shortest first, each keeping what it
            // needs of its share
            std::vector<std::size_t> order(shown);
            std::iota(order.begin(), order.end(), std::size_t{0});
            std::ranges::stable_sort(order, {}, [&sizes](std::size_t index) {
                return sizes[index];
            });
            std::size_t left = room;

            for (std::size_t taken = 0; taken < shown; ++taken) {
                const std::size_t index = order[taken];
                sizes[index] = std::min(sizes[index], left / (shown - taken));
                left -= sizes[index];
            }

            // What the shares leave over, a column each to those shortened
            for (std::size_t taken = shown; taken > 0 && left > 0; --taken) {
                const std::size_t index = order[taken - 1];

                if (sizes[index] < Columns(group[index]->title) + 4) {
                    ++sizes[index];
                    --left;
                }
            }
        }

        std::vector<STab> tabs;
        std::size_t x = first + (spaces ? 1 : 0);

        for (std::size_t index = 0; index < shown; ++index) {
            tabs.push_back({group[index], x, sizes[index]});
            x += sizes[index] + (spaces ? 1 : 0);
        }

        return tabs;
    }

    // Whether a frame has room for the tabs of its group under its title:
    // the strip, the rule under it and a line of content below. Too short
    // or too narrow, the window shows without them
    [[nodiscard]] bool HasTabs(const CWindow& window) const
    {
        return !TabGroup(window).empty() && window.frame.size.y >= 5 && window.frame.size.x >= 6;
    }

    // What is inside a window's frame for its content: below the title,
    // and below the tabs of a group when it shows them. Drawing into it
    // and clicks on it go to the window that shows
    [[nodiscard]] SRect ContentRect(const CWindow& window) const
    {
        const SRect& frame = window.frame;

        if (!HasTabs(window)) {
            return frame.Inset(1);
        }

        return {Position(frame.corner.x + 1, frame.corner.y + 3), Size(frame.size.x - 2, frame.size.y - 4)};
    }

    // The window on top at a position, if any
    [[nodiscard]] CWindow* At(Position pos) const
    {
        const std::vector<CWindow*> order = InDrawingOrder();

        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            if ((*it)->frame.Contains(pos)) {
                // A frame with tabs holds all of its group; anything on
                // it goes to the one of them that shows
                const auto group = TabGroup(**it);
                return group.empty() ? *it : Active(group);
            }
        }

        return nullptr;
    }

    // A floating window's rectangle moved and shrunk into the area as far
    // as it has to be
    [[nodiscard]] SRect Clamp(const SRect& rect, Size min_size) const
    {
        const auto axis = [](std::size_t at, std::size_t length, std::size_t least, std::size_t start, std::size_t room) {
            length = std::min(std::max(length, least), room);
            at = std::clamp(at, start, start + room - length);
            return std::pair(at, length);
        };

        if (area.Empty()) {
            return {area.corner, Size(0, 0)};
        }

        const auto[x, width] = axis(rect.corner.x, rect.size.x, min_size.x, area.corner.x, area.size.x);
        const auto[y, height] = axis(rect.corner.y, rect.size.y, min_size.y, area.corner.y, area.size.y);

        return {Position(x, y), Size(width, height)};
    }

    // What dragging from a position on a window's frame does, if anything
    [[nodiscard]] std::optional<EGrab> GrabAt(const CWindow& window, Position pos) const
    {
        const SRect& frame = window.frame;
        const bool top = pos.y == frame.corner.y;
        const bool bottom = pos.y + 1 == frame.Bottom();
        const bool left = pos.x == frame.corner.x;
        const bool right = pos.x + 1 == frame.Right();

        const bool resizable = !window.hasOption(EWindowOptions::NoResize);

        if (window.dock == EDock::None) {
            // Keep a resize target at the top-right corner too: the side
            // border may contain an interactive scrollbar.
            if (resizable && top && right) {
                return EGrab::ResizeRight;
            }

            if (top) {
                return window.hasOption(EWindowOptions::NoMove) ? std::nullopt : std::optional(EGrab::Move);
            }

            if (resizable && bottom && right) {
                return EGrab::ResizeCorner;
            }

            if (resizable && right) {
                return EGrab::ResizeRight;
            }

            if (resizable && bottom) {
                return EGrab::ResizeBottom;
            }

            return std::nullopt;
        }

        // A docked window may shrink across its edge without becoming
        // floating. Corners remain available when scrollbars occupy sides.
        if (resizable && ((Vertical(window.dock) && right) || (!Vertical(window.dock) && bottom))) {
            return EGrab::ResizeDockCross;
        }

        // A docked window is taken by its title to float it again, and by
        // its inner edge to resize it
        if (top && pos.x > frame.corner.x && pos.x < frame.corner.x + 3 + window.getFrameTitle().size()) {
            if (window.hasOption(EWindowOptions::NoUndock) || window.hasOption(EWindowOptions::NoMove) ||
                    (!allow_tab_undocking && window.tab_group != 0)) {
                return std::nullopt;
            }

            return EGrab::Undock;
        }

        const bool inner = (window.dock == EDock::Bottom && top) || (window.dock == EDock::Top && bottom) ||
                           (window.dock == EDock::Left && right) || (window.dock == EDock::Right && left);

        return inner && resizable ? std::optional(EGrab::ResizeDock) : std::nullopt;
    }

    // Off the area, the mouse is taken to be at its edge
    [[nodiscard]] Position IntoArea(Position pos) const
    {
        return Position(std::clamp(pos.x, area.corner.x, area.Right() - 1), std::clamp(pos.y, area.corner.y, area.Bottom() - 1));
    }

    // The edge of the area a position is on, if any
    [[nodiscard]] EDock EdgeAt(Position pos) const
    {
        if (pos.y == area.corner.y) {
            return EDock::Top;
        }

        if (pos.y + 1 == area.Bottom()) {
            return EDock::Bottom;
        }

        if (pos.x == area.corner.x) {
            return EDock::Left;
        }

        if (pos.x + 1 == area.Right()) {
            return EDock::Right;
        }

        return EDock::None;
    }

    // How many rows or columns a docked window takes along its edge. The
    // others of its tab group take as many, as they share the slot with
    // it and switching tabs must not move the frame
    void SetDockSize(CWindow& window, std::size_t size)
    {
        window.dock_size = size;

        for (CWindow* member : TabGroup(window)) {
            member->dock_size = size;
        }
    }

    // A window is large when it fills the area across or down, floating;
    // docked, when it takes more than half of it. A double-click on its
    // title makes a large window small - as it was before, or half the area
    // - and a small one large, filling the area.
    void ToggleSize(CWindow& window)
    {
        if (window.hasOption(EWindowOptions::NoResize)) {
            return;
        }

        if (window.dock == EDock::None) {
            const SRect& frame = window.frame;
            const bool wide = frame.size.x >= area.size.x;
            const bool tall = frame.size.y >= area.size.y;

            if (!wide && !tall) {
                window.restore_floating = window.floating;
                window.floating = area;
            } else if (window.restore_floating && window.restore_floating->size.x < area.size.x &&
                       window.restore_floating->size.y < area.size.y) {
                window.floating = *window.restore_floating;
                window.restore_floating.reset();
            } else {
                // What fills the area is halved, in the middle of it
                SRect smaller = frame;

                if (wide) {
                    smaller.size.x = area.size.x / 2;
                    smaller.corner.x = area.corner.x + (area.size.x - smaller.size.x) / 2;
                }

                if (tall) {
                    smaller.size.y = area.size.y / 2;
                    smaller.corner.y = area.corner.y + (area.size.y - smaller.size.y) / 2;
                }

                window.floating = smaller;
                window.restore_floating.reset();
            }

            window.floating = Clamp(window.floating, window.min_size);
            return;
        }

        const bool vertical = Vertical(window.dock);
        const std::size_t room = vertical ? area.size.y : area.size.x;
        const std::size_t least = vertical ? window.min_size.y : window.min_size.x;
        const std::size_t half = std::max(room / 2, least);
        const std::size_t size = std::min(window.dock_size, room);

        if (size > half) {
            const bool back = window.restore_dock_size && *window.restore_dock_size <= half;
            SetDockSize(window, back ? std::max(*window.restore_dock_size, least) : half);
            window.restore_dock_size = back ? std::nullopt : std::optional(size);
        } else {
            window.restore_dock_size = size;
            SetDockSize(window, room);
        }
    }

    // Whether a press on a window's title at a moment makes a double-click
    // with the one before it; it is remembered for the next if not
    bool DoubleClicked(CWindow& window, Position pos, std::optional<std::chrono::steady_clock::time_point> now)
    {
        if (!now) {
            return false;
        }

        const bool twice = title_click && title_click->window == &window && title_click->at == pos &&
                           *now - title_click->time <= double_click_time;

        if (twice) {
            title_click.reset();
        } else {
            title_click = STitleClick{&window, pos, * now};
        }

        return twice;
    }

    // Where a window attached to another is laid out: beside it, on its
    // side if there is room, else on the other, at its top or left edge, as
    // large as asked - larger than the other, if it is - kept within the
    // screen; nowhere if the other is not open or not shown
    [[nodiscard]] SRect Beside(const CWindow& window) const
    {
        const CWindow& to = *window.host;
        const SRect& at = to.frame;

        if (!IsOpen(to) || at.size.x == 0 || at.size.y == 0) {
            return {at.corner, Size(0, 0)};
        }

        const bool across = window.host_side == EDock::Left || window.host_side == EDock::Right;
        const std::size_t wide = across ? window.host_size.x : std::min(window.host_size.x, area.size.x);
        const std::size_t high = across ? std::min(window.host_size.y, area.size.y) : window.host_size.y;
        const bool before_fits = across ? at.corner.x >= area.corner.x + wide : at.corner.y >= area.corner.y + high;
        const bool after_fits = across ? at.Right() + wide <= area.Right() : at.Bottom() + high <= area.Bottom();
        const bool before = window.host_side == EDock::Left || window.host_side == EDock::Top ? before_fits || !after_fits : !after_fits && before_fits;

        // along the other's edge from its top or left, back within the
        // screen where it would run off it
        const auto along = [](std::size_t from, std::size_t length, std::size_t first, std::size_t end) {
            return from + length > end ? std::max(first, end > length ? end - length : 0) : from;
        };

        if (across) {
            return {Position(before ? at.corner.x - std::min(wide, at.corner.x) : at.Right(), along(at.corner.y, high, area.corner.y, area.Bottom())),
                    Size(wide, high)};
        }

        return {Position(along(at.corner.x, wide, area.corner.x, area.Right()), before ? at.corner.y - std::min(high, at.corner.y) : at.Bottom()),
                Size(wide, high)};
    }

    void Press(CWindow& window, const SMouse& mouse, std::optional<std::chrono::steady_clock::time_point> now)
    {
        Raise(window);

        // An attached window is moved and sized with the one it is attached to
        if (window.host != nullptr) {
            return;
        }

        const SRect& frame = window.frame;
        const Position pos = mouse.position;

        if (mouse.button != EMouseButton::Left) {
            if (const SRect inside = ContentRect(window); inside.Contains(pos)) {
                window.pointer = mouse.pixel;
            window.Click(Position(pos.x - inside.corner.x, pos.y - inside.corner.y), mouse.button);
            }

            return;
        }

        if (pos.y == frame.corner.y && pos.x + 2 == frame.Right()) {
            if (!window.hasOption(EWindowOptions::NoClose) && (allow_tab_closing || window.tab_group == 0)) {
                if (window.hasOption(EWindowOptions::CloseTabGroup)) {
                    CloseTabGroup(window);
                } else {
                    Close(window);
                }
            }

            return;
        }

        if (const auto grab = GrabAt(window, pos)) {
            if ((grab == EGrab::Move || grab == EGrab::Undock) && DoubleClicked(window, pos, now)) {
                ToggleSize(window);
                return;
            }

            drag = SDrag{&window, * grab, Position(pos.x - frame.corner.x, pos.y - frame.corner.y), pos};
            return;
        }

        // The tabs of a group show in the two rows under the title: a
        // press on one of them shows that window, the rule under them is
        // nobody's content
        if (HasTabs(window)) {
            const std::size_t strip = frame.corner.y + 1;

            if (pos.y == strip) {
                const std::vector<STab> tabs = TabsIn(TabGroup(window), frame);

                for (const STab& tab : tabs) {
                    if (pos.x >= tab.x && pos.x < tab.x + tab.size) {
                        Raise(*tab.window);
                        break;
                    }
                }

                return;
            }

            if (pos.y == strip + 1) {
                return;
            }
        }

        if (const SRect inside = ContentRect(window); inside.Contains(pos)) {
            window.pointer = mouse.pixel;
            window.Click(Position(pos.x - inside.corner.x, pos.y - inside.corner.y), mouse.button);
        }
    }

    void Drag(Position pos)
    {
        CWindow& window = *drag->window;
        SRect& floating = window.floating;

        drag->moved = drag->moved || pos != drag->from;

        if (!drag->moved) {
            return;
        }

        // A window dragged was not clicked
        title_click.reset();


        switch (drag->grab) {
        case EGrab::Undock:
            // It floats as large as it was the last time it did, with the
            // title still under the mouse
            window.dock = EDock::None;

            if (floating.Empty()) {
                floating.size = Size(std::max<std::size_t>(window.min_size.x, 30), std::max<std::size_t>(window.min_size.y, 8));
            }

            drag->offset = Position(std::min(drag->offset.x, floating.size.x - 1), 0);
            drag->grab = EGrab::Move;
            [[fallthrough]];

        case EGrab::Move:
            floating.corner = Position(pos.x - std::min(drag->offset.x, pos.x), pos.y - std::min(drag->offset.y, pos.y));
            floating = Clamp(floating, window.min_size);
            break;

        case EGrab::ResizeRight:
        case EGrab::ResizeBottom:
        case EGrab::ResizeCorner:
            floating = window.frame;

            if (drag->grab != EGrab::ResizeBottom) {
                floating.size.x = std::max(pos.x + 1, floating.corner.x + window.min_size.x) - floating.corner.x;
            }

            if (drag->grab != EGrab::ResizeRight) {
                floating.size.y = std::max(pos.y + 1, floating.corner.y + window.min_size.y) - floating.corner.y;
            }

            floating = Clamp(floating, window.min_size);
            break;

        case EGrab::ResizeDockCross: {
            const bool vertical = Vertical(window.dock);
            const std::size_t at = vertical ? pos.x : pos.y;
            const std::size_t corner = vertical ? window.frame.corner.x : window.frame.corner.y;
            const std::size_t least = vertical ? window.min_size.x : window.min_size.y;
            const std::size_t size = std::max(at + 1, corner + least) - corner;
            window.dock_cross_size = size;

            for (CWindow* member : TabGroup(window)) {
                member->dock_cross_size = size;
            }

            break;
        }

        case EGrab::ResizeDock: {
            const SRect& frame = window.frame;
            std::size_t size = 0;

            switch (window.dock) {
            case EDock::Bottom:
                size = frame.Bottom() - std::min(pos.y, frame.Bottom() - 1);
                break;

            case EDock::Top:
                size = std::max(pos.y, frame.corner.y) - frame.corner.y + 1;
                break;

            case EDock::Right:
                size = frame.Right() - std::min(pos.x, frame.Right() - 1);
                break;

            case EDock::Left:
                size = std::max(pos.x, frame.corner.x) - frame.corner.x + 1;
                break;

            case EDock::None:
                break;
            }

            SetDockSize(window, std::max(size, Vertical(window.dock) ? window.min_size.y : window.min_size.x));
            break;
        }
        }
    }

    // A window dragged by its title to an edge of the area docks there
    void Release(Position pos)
    {
        CWindow& window = *drag->window;
        const EDock edge = EdgeAt(pos);

        if (drag->grab == EGrab::Move && drag->moved && edge != EDock::None) {
            Dock(window, edge, Vertical(edge) ? window.floating.size.y : window.floating.size.x);
        }

        drag.reset();
    }

    // How a window's frame is drawn, the tabs of its group under its title
    // where there is room for them
    [[nodiscard]] SFrameLook FrameOf(const CWindow& window, const std::vector<CWindow*>& group) const
    {
        SFrameLook look{
            .frame = window.frame,
            .title = window.getFrameTitle(),
            .focused = &window == Top(),
            .closable = !window.hasOption(EWindowOptions::NoClose) && (allow_tab_closing || window.tab_group == 0),
            .grip = window.dock == EDock::None && !window.hasOption(EWindowOptions::NoResize),
            .tabs = std::nullopt,
            .dock = window.dock,
            .style = window.style
        };

        if (HasTabs(window)) {
            std::vector<STabLook> tabs;

            for (const STab& tab : TabsIn(group, window.frame)) {
                tabs.push_back({tab.window->title, {Position(tab.x, window.frame.corner.y + 1), Size(tab.size, 1)}, tab.window == &window});
            }

            look.tabs = std::move(tabs);
        }

        return look;
    }

    // The scroll bars on the right and bottom edges of a frame, where what
    // it shows scrolls that way; content and corners stay as they are
    [[nodiscard]] std::vector<SScrollLook> ScrollBarsOf(const CWindow& window, const SRect& inside) const
    {
        std::vector<SScrollLook> bars;
        const auto info = window.getScrollInfo();

        if (!info || inside.Empty()) {
            return bars;
        }

        const auto axis = [&](bool vertical, std::size_t content, std::size_t viewport, std::size_t offset) {
            const std::size_t length = vertical ? inside.size.y : inside.size.x;

            if (viewport == 0 || content <= viewport || length == 0) {
                return;
            }

            const bool buttons = length >= 3;
            const auto geometry = ScrollAxis(length - (buttons ? 2 : 0), content, viewport, offset);
            bars.push_back({
                .vertical = vertical,
                .track = vertical ? SRect{Position(window.frame.Right() - 1, inside.corner.y), Size(1, length)} :
                SRect{Position(inside.corner.x, window.frame.Bottom() - 1), Size(length, 1)},
                .start = geometry.start + (buttons ? 1 : 0), .thumb = geometry.thumb, .focused = &window == Top(),
                .buttons = buttons, .can_back = offset > 0, .can_forward = offset < geometry.maximum
            });
        };

        axis(true, info->content.y, info->viewport.y, info->offset.y);
        axis(false, info->content.x, info->viewport.x, info->offset.x);
        return bars;
    }

public:
    // Whether tab-group windows show and respond to a close button.
    // Enabled by default. Explicit Close/Toggle calls remain available.
    void setAllowTabClosing(bool allow)
    {
        allow_tab_closing = allow;
    }

    [[nodiscard]] bool getAllowTabClosing() const
    {
        return allow_tab_closing;
    }

    // Whether dragging a docked tab's title can tear it out of its group.
    // Enabled by default. Explicit Dock/Untab calls remain available.
    void setAllowTabUndocking(bool allow)
    {
        allow_tab_undocking = allow;

        if (!allow && drag && drag->grab == EGrab::Undock && drag->window->tab_group != 0) {
            drag.reset();
        }
    }

    [[nodiscard]] bool getAllowTabUndocking() const
    {
        return allow_tab_undocking;
    }

    void setStyle(const SWindowStyle& a_style)
    {
        style = a_style;
    }

    // Opens a window on top of the others, or brings it to the top if it
    // is open already
    void Open(CWindow& window)
    {
        Raise(window);
    }

    void Close(CWindow& window)
    {
        std::erase(windows, &window);

        if (scroll_drag && scroll_drag->window == &window) {
            scroll_drag.reset();
        }

        if (drag && drag->window == &window) {
            drag.reset();
        }

        if (title_click && title_click->window == &window) {
            title_click.reset();
        }
    }

    // Which window of the tab group a window is in shows: the one of them
    // raised last, as its tab says. A window in no tab group shows itself.
    // Nothing when it is not open.
    [[nodiscard]] CWindow* getShownTab(const CWindow& window) const
    {
        const auto open = std::ranges::find(windows, &window);

        if (open == windows.end()) {
            return nullptr;
        }

        const std::vector<CWindow*> group = TabGroup(window);
        return group.empty() ? *open : Active(group);
    }

    // Closes a window, and all of the tab group it is in, if it is in one
    void CloseTabGroup(CWindow& window)
    {
        for (CWindow* tab : TabGroup(window)) {
            Close(*tab);
        }

        Close(window);
    }

    void Toggle(CWindow& window)
    {
        if (IsOpen(window)) {
            Close(window);
        } else {
            Open(window);
        }
    }

    [[nodiscard]] bool IsOpen(const CWindow& window) const
    {
        return std::ranges::find(windows, &window) != windows.end();
    }

    // Brings a window to the top, opening it if it is closed; with it the
    // windows attached to it, just under it. A window attached to another
    // raises that one, if it is open, so that the other keeps the keys.
    void Raise(CWindow& window)
    {
        if (window.host != nullptr && IsOpen(*window.host)) {
            if (!IsOpen(window)) {
                windows.push_back(&window);
            }

            Raise(*window.host);
            return;
        }

        std::erase(windows, &window);
        std::vector<CWindow*> attached;

        for (CWindow* other : windows) {
            if (other->host == &window) {
                attached.push_back(other);
            }
        }

        for (CWindow* other : attached) {
            std::erase(windows, other);
            windows.push_back(other);
        }

        windows.push_back(&window);
    }

    // Attaches a window to another, beside it on the side given, left or
    // right - on the other side where there is no room -, top or bottom:
    // `size` wide and high, frame included, no longer or higher than the
    // other along their common side. It is laid out there as long as both
    // are open, and a press on it raises the other.
    void Attach(CWindow& window, CWindow& to, EDock side, Size size)
    {
        window.dock = EDock::None;
        window.host = &to;
        window.host_side = side;
        window.host_size = Size(std::max(size.x, window.min_size.x), std::max(size.y, window.min_size.y));
    }

    // The window floats on its own again
    void Detach(CWindow& window)
    {
        window.host = nullptr;
    }

    // The window on top, if any is open
    [[nodiscard]] CWindow* Top() const
    {
        return windows.empty() ? nullptr : windows.back();
    }

    // Focus follows stacking order: opening, raising or clicking a window
    // focuses it and selects its tab. Closing it focuses the next on top.
    [[nodiscard]] CWindow* getFocused() const
    {
        return Top();
    }

    // Explicitly focuses an open window; closed windows stay closed.
    bool Focus(CWindow& window)
    {
        if (!IsOpen(window)) {
            return false;
        }

        Raise(window);
        return true;
    }

    // Routes keyboard events only. Mouse, resize, closure and timeout
    // events remain the application's responsibility. No key is reserved
    // for switching focus, so widgets may use Tab or arrows themselves.
    bool HandleKey(const SKey& key)
    {
        if (key.type == EKey::None || key.type == EKey::Mouse ||
                key.type == EKey::Resize || key.type == EKey::Closed) {
            return false;
        }

        CWindow* focused = getFocused();
        return focused != nullptr && focused->HandleKey(key);
    }

    // Docks a window to an edge, as the innermost of those docked there.
    // `size` is its rows docked to the top or bottom, its columns to the
    // left or right, frame included. EDock::None floats it again.
    void Dock(CWindow& window, EDock dock, std::size_t size)
    {
        window.dock = dock;
        window.dock_cross_size = 0;
        window.dock_size = std::max(size, Vertical(dock) ? window.min_size.y : window.min_size.x);
        window.docked_at = next_docked_at++;
    }

    // Puts a window in the tab group of another: docked to the same
    // edge, the two then share one slot and one frame, one of them
    // showing at a time behind tabs under its title. Docked elsewhere,
    // each keeps a frame of its own until they meet at an edge again
    void Tab(CWindow& window, CWindow& with)
    {
        if (&window == &with) {
            return;
        }

        if (with.tab_group == 0) {
            with.tab_group = next_tab_group++;
        }

        window.tab_group = with.tab_group;
    }

    // Takes a window out of its tab group, docked where it was
    void Untab(CWindow& window)
    {
        window.tab_group = 0;
    }

    // Where a window is and how it is shown
    [[nodiscard]] SWindowLayout getLayout(const CWindow& window) const
    {
        return {IsOpen(window), window.dock, window.dock_size, window.docked_at, window.floating, window.tab_group, window.dock_cross_size};
    }

    // Puts a window where a layout says, opening or closing it
    void setLayout(CWindow& window, const SWindowLayout& layout)
    {
        window.floating = layout.floating;
        window.dock_cross_size = layout.dock_cross_size;
        window.dock = layout.dock;
        window.dock_size = layout.dock == EDock::None ? layout.dock_size :
                           std::max(layout.dock_size, Vertical(layout.dock) ? window.min_size.y : window.min_size.x);
        window.docked_at = layout.docked_at;
        next_docked_at = std::max(next_docked_at, layout.docked_at + 1);
        window.tab_group = layout.tab_group;
        next_tab_group = std::max(next_tab_group, layout.tab_group + 1);

        if (layout.open) {
            Open(window);
        } else {
            Close(window);
        }
    }

    // Lays the open windows out in an area of the screen: the docked ones
    // along its edges, the floating ones within it. Returns what is left
    // between the docked ones. A tab group is laid out as one window in
    // one slot, as large as the largest of it asks for.
    SRect Layout(const SRect& a_area)
    {
        area = a_area;
        SRect free = area;
        std::vector<CWindow*> laid;

        for (CWindow* window : InDrawingOrder()) {
            if (window->host != nullptr) {
                continue;
            }

            if (window->dock == EDock::None) {
                window->frame = Clamp(window->floating, window->min_size);
                continue;
            }

            // The first of a tab group to come decides where the slot is,
            // the rest of them skip along to be laid out with it
            std::vector<CWindow*> slot{window};
            const std::vector<CWindow*> group = TabGroup(*window);

            if (!group.empty()) {
                if (std::ranges::find(laid, window) != laid.end()) {
                    continue;
                }

                slot = group;
            }

            for (CWindow* member : slot) {
                laid.push_back(member);
            }

            const bool vertical = Vertical(window->dock);
            const std::size_t room = vertical ? free.size.y : free.size.x;
            const std::size_t across = vertical ? free.size.x : free.size.y;

            // What the slot has to fit at least: the largest of the
            // windows in it along the edge and across it, and as many
            // rows or columns as the largest of them wants
            std::size_t least = 0;
            std::size_t least_across = 0;
            std::size_t wanted = 0;
            std::size_t wanted_across = 0;

            for (CWindow* member : slot) {
                least = std::max(least, vertical ? member->min_size.y : member->min_size.x);
                least_across = std::max(least_across, vertical ? member->min_size.x : member->min_size.y);
                wanted = std::max(wanted, member->dock_size);
                wanted_across = std::max(wanted_across, member->dock_cross_size == 0 ? across : member->dock_cross_size);
            }

            // No room for it: it is not shown until there is
            if (room < least || across < least_across) {
                for (CWindow* member : slot) {
                    member->frame = {free.corner, Size(0, 0)};
                }

                continue;
            }

            // The tabs take as much as the largest of them, so that
            // switching one does not move the frame
            for (CWindow* member : slot) {
                member->dock_size = wanted;
            }

            const std::size_t size = std::min(wanted, room);
            const std::size_t cross_size = std::min(std::max(wanted_across, least_across), across);
            SRect frame{free.corner, Size(0, 0)};

            switch (window->dock) {
            case EDock::Top:
                frame = {free.corner, Size(cross_size, size)};
                free.corner.y += size;
                free.size.y -= size;
                break;

            case EDock::Bottom:
                frame = {Position(free.corner.x, free.Bottom() - size), Size(cross_size, size)};
                free.size.y -= size;
                break;

            case EDock::Left:
                frame = {free.corner, Size(size, cross_size)};
                free.corner.x += size;
                free.size.x -= size;
                break;

            case EDock::Right:
                frame = {Position(free.Right() - size, free.corner.y), Size(size, cross_size)};
                free.size.x -= size;
                break;

            case EDock::None:
                break;
            }

            for (CWindow* member : slot) {
                member->frame = frame;
            }
        }

        // The windows attached to others, beside them, once these are laid out
        for (CWindow* window : windows) {
            if (window->host != nullptr) {
                window->frame = Beside(*window);
            }
        }

        return free;
    }

    // Has a painter draw the open windows as laid out last, over what is
    // there. A tab group is drawn once, as the frame of all of it with the
    // tabs under its title and the content of the one that shows
    void Draw(CPainter& painter) const
    {
        std::vector<const CWindow*> drawn;

        for (CWindow* window : InDrawingOrder()) {
            if (std::ranges::find(drawn, window) != drawn.end()) {
                continue;   // it drew with the others of its tabs
            }

            const SRect& frame = window->frame;

            if (frame.size.x < 5 || frame.size.y < 3) {
                continue;
            }

            const std::vector<CWindow*> group = TabGroup(*window);
            CWindow* showing = group.empty() ? window : Active(group);

            for (CWindow* member : group) {
                drawn.push_back(member);
            }

            // What is inside the frame, tabs included: it is cleared
            // first, so that nothing of an earlier frame shows through
            painter.Clear(frame.Inset(1));
            painter.Frame(FrameOf(*showing, group));

            const SRect inside = ContentRect(*showing);
            painter.Inside(*showing, inside);

            for (const SScrollLook& bar : ScrollBarsOf(*showing, inside)) {
                painter.ScrollBar(bar);
            }
        }
    }

    // Draws the open windows in the cells of a screen, in the manager's style
    void Draw(CScreen& screen) const
    {
        CCellPainter painter(screen, style);
        Draw(painter);
    }

    // Moves, resizes, docks, closes and scrolls windows as the mouse says.
    // Returns whether it was meant for a window, rather than for what is
    // under them. Told when the mouse did it, two clicks on a title in
    // quick succession are a double-click; without, there are none.
    bool HandleMouse(const SMouse& mouse, std::optional<std::chrono::steady_clock::time_point> now = std::nullopt)
    {
        const Position pos = mouse.position;

        if (scroll_drag) {
            if (mouse.action == EMouseAction::Drag || mouse.action == EMouseAction::Release) {
                DragScroll(pos);
            }

            if (mouse.action == EMouseAction::Release) {
                scroll_drag.reset();
            }

            return true;
        }

        if (drag) {
            if (area.Empty()) {
                drag.reset();
            } else if (mouse.action == EMouseAction::Drag) {
                Drag(IntoArea(pos));
            } else if (mouse.action == EMouseAction::Release) {
                Release(IntoArea(pos));
            }

            return true;
        }

        CWindow* window = At(pos);

        if (window == nullptr) {
            return false;
        }

        switch (mouse.action) {
        case EMouseAction::Press:
            if (!PressScroll(*window, mouse)) {
                Press(*window, mouse, now);
            }

            break;

        case EMouseAction::ScrollUp:
            window->Scroll(-scroll_lines);
            break;

        case EMouseAction::ScrollDown:
            window->Scroll(scroll_lines);
            break;

        case EMouseAction::Release:
        case EMouseAction::Drag:
        case EMouseAction::Move:
            break;
        }

        return true;
    }
};

} // namespace RL
