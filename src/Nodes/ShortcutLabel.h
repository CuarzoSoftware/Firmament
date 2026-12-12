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
 * larger than the text (they're thin), and they're all centered on the key's capital letters. Its
 * size follows its content.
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
};

#endif // SHORTCUTLABEL_H
