//////////////////////////////////////////////////////////////////////////
// Text windows
//
// A window of lines of text, which may be more than it has rows: it shows
// them from the first it is scrolled to, and tells the window manager how
// far that is, which shows it on the frame and lets it be dragged there.
// The wheel scrolls it. Which lines it shows, wrapped to its width, a
// window derived from it says; one that follows the latest, like a log of
// messages, stays at the last line until scrolled back from it.
//
// A log of messages, for instance, derives from CTextWindow, describes its
// messages in Content() (see rtui.content), and is made following the
// latest.
//////////////////////////////////////////////////////////////////////////

module;

export module rtui.text;

export import rtui.content;
export import rtui.windows;
import std;

export namespace RL
{

class CTextWindow : public CWindow
{
private:
    // How far it is scrolled, following the last line while scrolled to it
    // if it is told so; and how wide it was, as drawn last
    CScroll scroll;
    std::size_t width = 0;

protected:
    // Brings what is marked with an anchor into sight the next time it is
    // drawn, scrolled as little as will do
    void Reveal(std::size_t anchor)
    {
        scroll.reveal = anchor;
    }

    // The lines to show in cells, as markup the screen prints, wrapped to
    // a width: the content laid out. A window that lays its lines out
    // itself gives them here instead of its content, as windows did before
    // there was content to describe.
    [[nodiscard]] virtual std::vector<std::string> Lines(const CScreen& screen, std::size_t a_width)
    {
        return LayOutCells(screen, Content(), a_width);
    }

public:
    // A window that floats at first where it is given, and is never made
    // smaller than its minimum size, frame included; following the latest
    // line, or not
    CTextWindow(std::string title, const SRect& floating, Size min_size, bool follows = false,
                EWindowOptions options = EWindowOptions::None)
        : CWindow(std::move(title), floating, min_size, options), scroll(follows)
    {
    }

    void Draw(CScreen& screen, const SRect& inside) override
    {
        const std::vector<std::string> shown = Lines(screen, inside.size.x);
        width = inside.size.x;
        scroll.Lay(shown.size(), inside.size.y);
        const std::size_t first = scroll.getFirst();

        for (std::size_t row = 0; row < inside.size.y && first + row < shown.size(); ++row) {
            screen.Print(inside.corner.x, inside.corner.y + row, shown[first + row]);
        }
    }

    // As a painter draws it: the content, scrolled as far as in cells
    [[nodiscard]] SContent Shown() override
    {
        return {SScroll{&scroll, Content()}};
    }

    void Prepare(const SRect& inside) override
    {
        width = inside.size.x;
    }

    void Scroll(int by) override
    {
        scroll.ScrollBy(by);
    }

    [[nodiscard]] std::optional<SScrollInfo> getScrollInfo() const override
    {
        return SScrollInfo{Size(width, scroll.getRows()), Size(width, scroll.getRoom()), Position(0, scroll.getFirst())};
    }

    [[nodiscard]] bool supportsScrollDragging() const override
    {
        return true;
    }

    void setScrollOffset(Position offset) override
    {
        scroll.setFirst(offset.y);
    }

    // Back to the first line, as when the window shows something else
    void ScrollToTop()
    {
        scroll.ToFirst();
    }

    // Lines scrolled down from the first, and back from the last
    [[nodiscard]] std::size_t getScrolled() const
    {
        return scroll.getFirst();
    }

    [[nodiscard]] std::size_t getScrolledBack() const
    {
        return scroll.Last() - std::min(scroll.getFirst(), scroll.Last());
    }
};

} // namespace RL
