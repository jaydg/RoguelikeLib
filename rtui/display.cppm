//////////////////////////////////////////////////////////////////////////
// Display
//
// What a terminal shows: the screen sent to it last. Each screen shown
// goes out as only what differs from the one before it, and nothing at
// all when nothing does. Everything that is drawn on a terminal goes
// through one display, so that it always knows what the terminal shows;
// a screen written some other way calls for Invalidate().
//
// A terminal that is resized may show anything after, its lines reflowed
// or cleared, so the screen after a resize goes out whole. A display
// notices a resize by itself, from the terminal's count of them.
//////////////////////////////////////////////////////////////////////////

module;

export module rtui.display;

export import rtui.screen;
import std;

export namespace RL
{

// What a display draws on: anything that takes text and counts how often
// it changed size, as CTerminal does
template <typename T>
concept DisplayTerminal = requires(T& terminal, std::string_view text)
{
    terminal.Write(text);
    terminal.getResizeCount();
};

class CDisplay
{
private:
    bool true_color;

    // The cells the terminal shows, of a screen of that size; none while
    // that is not known
    std::vector<SCell> shown;
    Size shown_size = Size(0, 0);
    bool known = false;
    unsigned resizes_seen = 0;

    // What goes out, kept from frame to frame for its room
    std::string frame;

public:
    // In 24-bit colours, or the nearest of 256
    explicit CDisplay(bool a_true_color) : true_color(a_true_color) {}

    [[nodiscard]] bool isTrueColor() const noexcept
    {
        return true_color;
    }

    // Shows a screen on the terminal, from its top left corner: all of it
    // if what the terminal shows is not known, and else only what changed
    template <DisplayTerminal Terminal>
    void Show(Terminal& terminal, const CScreen& screen)
    {
        const unsigned resizes = terminal.getResizeCount();

        if (resizes != resizes_seen) {
            resizes_seen = resizes;
            known = false;
        }

        if (known) {
            screen.Compose(frame, true_color, shown_size, shown);
        } else {
            screen.Compose(frame, true_color);
        }

        // Taken as shown only once it went out: if writing fails, the
        // terminal shows who knows what
        known = false;

        if (!frame.empty()) {
            terminal.Write(frame);
        }

        const std::span<const SCell> cells = screen.getCells();
        shown.assign(cells.begin(), cells.end());
        shown_size = screen.getSize();
        known = true;
    }

    // Forgets what the terminal shows, so that the next screen goes out
    // whole: after something else was written to it, or it was cleared
    void Invalidate() noexcept
    {
        known = false;
    }
};

} // namespace RL
