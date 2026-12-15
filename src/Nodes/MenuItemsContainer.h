#ifndef MENUITEMSCONTAINER_H
#define MENUITEMSCONTAINER_H

#include <AK/Nodes/AKContainer.h>

using namespace CZ;

class MenuItemsContainer : public AKContainer
{
public:
    MenuItemsContainer(AKNode *parent = nullptr) noexcept;

    /**
     * @brief Shows only the dividers that separate something.
     *
     * An untitled divider is hidden when no shown item precedes it (since the last shown divider)
     * or none follows it, so hidden items, menus starting/ending with a divider or consecutive
     * dividers never show stray lines. Titled dividers (section labels) stay, without their line
     * at the edges. Called whenever items are added, removed or hidden.
     */
    void refreshDividers() noexcept;

    /**
     * @brief Gives every item's shortcut the width of the widest one (of the shown items), so they
     *        all start at the same position (see ShortcutLabel::setColumnWidth()).
     *
     * Called whenever items are added, removed or hidden, or a shortcut changes.
     */
    void refreshShortcuts() noexcept;

    /// Applies a UI scale to the container and every item (also to items added later).
    void setUIScale(float scale) noexcept;
    float uiScale() const noexcept { return m_uiScale; }

private:
    float m_uiScale { 1.f };
};

#endif // MENUITEMSCONTAINER_H
