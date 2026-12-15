#ifndef SHORTCUTLABEL_H
#define SHORTCUTLABEL_H

#include <AK/Nodes/AKBakeable.h>
#include <Heaven/HNShortcut.h>
#include <CZ/Core/CZAdaptive.h>
#include <CZ/skia/core/SkFont.h>
#include <string>
#include <vector>

using namespace CZ;

/**
 * @brief A menu item's shortcut, e.g. "⌃⇧S": the modifiers' symbols in macOS order (⌃ Ctrl, ⌥ Alt,
 *        ⇧ Shift, ⌘ Super) followed by the key (HNShortcut::keyLabel(): "S", "⌫", "→", "F2", "Space").
 *
 * Drawn glyph by glyph instead of with an AKText so each symbol can have its own font and size: the
 * key is in Inter (like the item's text), the symbols come from a font that draws them well, a bit
 * larger than the text (they're thin), and they're all centered on the key's capital letters.
 *
 * Monospaced: each symbol (and single-character key) is centered in a cell of the same width, so
 * shortcuts line up symbol by symbol. Semibold, always at the tertiary label's opacity (like a
 * disabled item's text). The menu gives all its shortcuts the width of its widest one (see
 * MenuItemsContainer::refreshShortcuts()), drawn from the left: they all start at the same position.
 */
class ShortcutLabel final : public AKBakeable
{
public:
    enum Changes
    {
        CHGlyphs = AKBakeable::CHLast,
        CHLast
    };

    ShortcutLabel(AKNode *parent = nullptr) noexcept;

    void setShortcut(const HNShortcut &shortcut) noexcept;
    const HNShortcut &shortcut() const noexcept { return m_shortcut; }

    void setColor(CZAdaptiveColor color) noexcept;
    void setUIScale(float scale) noexcept;

    /// The width its symbols need.
    float naturalWidth() const noexcept { return m_naturalWidth; }

    /// Its width: @p width, or its natural width if wider (the widest shortcut of its menu).
    void setColumnWidth(float width) noexcept;

protected:
    void bakeEvent(const AKBakeEvent &event) override;

private:
    struct Part
    {
        std::string text;
        SkFont font;
        float width;
    };

    void relayout() noexcept;

    HNShortcut m_shortcut;
    std::vector<Part> m_parts;
    CZAdaptiveColor m_color { 0xFF000000 };
    SkColor m_resolved { 0xFF000000 };
    float m_scale { 1.f };
    float m_naturalWidth { 0.f };
    float m_columnWidth { 0.f };
};

#endif // SHORTCUTLABEL_H
