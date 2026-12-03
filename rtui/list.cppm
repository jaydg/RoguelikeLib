// A list in a window of its own, the window nothing but the list (see
// rtui.listing): for menus such as a generator browser.
module;

export module rtui.list;

export import rtui.listing;
export import rtui.windows;
import std;

export namespace RL
{

class CListWindow : public CWindow, public CList
{
public:
    // Labels are literal text, unless told to be markup. The first item is
    // selected initially; an empty list has no selection.
    CListWindow(std::string title, const SRect& floating, std::vector<std::string> labels = {},
                EWindowOptions options = EWindowOptions::None)
        : CWindow(std::move(title), floating, options), CList(std::move(labels))
    {
    }

    [[nodiscard]] SContent Content() override
    {
        return {SList{this}};
    }

    void Draw(CScreen& screen, const SRect& inside) override
    {
        CList::Draw(screen, inside);
    }

    [[nodiscard]] std::optional<SScrollInfo> getScrollInfo() const override
    {
        return CList::getScrollInfo();
    }

    [[nodiscard]] bool supportsScrollDragging() const override
    {
        return CList::supportsScrollDragging();
    }

    void setScrollOffset(Position offset) override
    {
        CList::setScrollOffset(offset);
    }

    bool HandleKey(const SKey& key) override
    {
        return CList::HandleKey(key);
    }

    void Scroll(int lines) override
    {
        CList::Scroll(lines);
    }

    void Click(Position at, EMouseButton button) override
    {
        CList::Click(at, button);
    }
};

} // namespace RL
