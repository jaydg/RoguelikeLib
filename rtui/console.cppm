//////////////////////////////////////////////////////////////////////////
// Console
//
// Where a program's screens are shown and its keys come from: a terminal,
// or a window of its own that draws the same grid of cells. A program that
// keeps to a console does not know which it has, so that the terminal is
// one backend among others.
//////////////////////////////////////////////////////////////////////////

module;

export module rtui.console;

export import rtui.display;
export import rtui.screen;
export import rtui.terminal;
import std;

export namespace RL
{

/// Shows screens of cells and reads keys, mouse included.
class CConsole
{
public:
    virtual ~CConsole() = default;

    /// Waits for the next key, as CTerminal::ReadKey() does: a change of
    /// size is a key of its own (EKey::Resize), and given a time to wait,
    /// in milliseconds, a key of the type None comes once it has passed.
    /// EKey::Closed tells that nothing more will come.
    virtual SKey ReadKey(int timeout_ms = -1) = 0;

    /// Columns and rows of cells there is room for.
    [[nodiscard]] virtual Size getSize() const = 0;

    /// Shows a screen, from the top left corner.
    virtual void Show(const CScreen& screen) = 0;

    /// Forgets what is shown, so that the next screen is shown whole.
    virtual void Invalidate() = 0;
};

/// The console of the terminal the program runs in: raw mode on the
/// alternate screen, for as long as it lives.
class CTerminalConsole final : public CConsole
{
private:
    CTerminal terminal;
    CDisplay display;

public:
    /// In 24-bit colours or the nearest of 256; with movements of the mouse
    /// reported while no button is held, if asked.
    CTerminalConsole(bool true_color, bool report_hover) : terminal(report_hover), display(true_color) {}

    SKey ReadKey(int timeout_ms = -1) override
    {
        return terminal.ReadKey(timeout_ms);
    }

    [[nodiscard]] Size getSize() const override
    {
        return CTerminal::getSize();
    }

    void Show(const CScreen& screen) override
    {
        display.Show(terminal, screen);
    }

    void Invalidate() override
    {
        display.Invalidate();
    }
};

} // namespace RL
