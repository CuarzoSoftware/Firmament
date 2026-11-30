#ifndef MENUITEM_H
#define MENUITEM_H

#include <AK/Nodes/AKContainer.h>
#include <AK/Nodes/AKText.h>
#include <Heaven/HNShortcut.h>
#include <Heaven/HNIconPixels.h>
#include <functional>
#include <string>

using namespace CZ;

/**
 * @brief Base class for every row shown inside a MenuSurface (action, toggle, divider, submenu).
 *
 * On pointer enter it becomes the surface's active item (hover + selection outline). The virtual
 * setters below let the Heaven layer update the item generically without knowing its concrete type;
 * the default implementations are no-ops so each subclass only overrides what it supports.
 */
class MenuItem : public AKContainer
{
public:
    MenuItem(AKNode *parent = nullptr) noexcept;

    virtual void setHover(bool hover) noexcept { CZ_UNUSED(hover) }

    virtual void setText(const std::string &text) noexcept { CZ_UNUSED(text) }
    virtual void setIconName(const std::string &iconName) noexcept { CZ_UNUSED(iconName) }

    /// Icon pixels sent by an app: shown instead of the named icon while set. @p flat: tinted with
    /// the text color (a template image) instead of keeping its colors.
    virtual void setIconPixels(const HNIconPixels &pixels, bool flat) noexcept { CZ_UNUSED(pixels) CZ_UNUSED(flat) }

    /// Shown with symbols, e.g. "⇧⌘N" (strings are parsed, see HNShortcut::FromString()).
    virtual void setShortcut(const HNShortcut &shortcut) noexcept { CZ_UNUSED(shortcut) }
    virtual void setEnabled(bool enabled) noexcept { CZ_UNUSED(enabled) }
    virtual void setChecked(bool checked) noexcept { CZ_UNUSED(checked) }

    /**
     * @brief Hides the item without removing it (an app hid it, see HNWithVisible).
     *
     * Not the same as AKNode::setVisible(): dividers also hide themselves when they have nothing to
     * separate (see MenuItemsContainer::refreshDividers()), which takes hidden items into account.
     */
    void setHidden(bool hidden) noexcept;
    bool hidden() const noexcept { return m_hidden; }

    /// Whether the item can be selected/activated. Disabled items are not hovered and do not get the
    /// selection outline. Defaults to true; interactive subclasses override it.
    virtual bool enabled() const noexcept { return true; }

    /// Scales paddings, fonts and icons (the screen's UI scale, see Firmament::uiScale()).
    void setUIScale(float scale) noexcept;
    float uiScale() const noexcept { return m_uiScale; }

    /// Invoked when the item is activated (pointer released over it). Set by the owner (Firmament)
    /// to forward the click to the backing Heaven object; left unset for non-interactive items.
    std::function<void()> onClicked;

    void pointerEnterEvent(const CZPointerEnterEvent &e) override;
    void pointerButtonEvent(const CZPointerButtonEvent &e) override;

protected:
    /// Applies uiScale() to the item's sizes. Subclasses call the base and add theirs.
    virtual void applyUIScale() noexcept;
    float m_uiScale { 1.f };
    bool m_hidden { false };
};

#endif // MENUITEM_H
