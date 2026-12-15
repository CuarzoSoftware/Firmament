#include <Nodes/MenuItemsContainer.h>
#include <Nodes/MenuItem.h>
#include <Nodes/Divider.h>
#include <Nodes/ShortcutLabel.h>
#include <algorithm>
#include <Core/Types.h>

MenuItemsContainer::MenuItemsContainer(AKNode *parent) noexcept : AKContainer(YGFlexDirectionColumn, false, parent)
{
    // This container is the content of a MenuSurface: a menu owns it and reparents it into whichever
    // of the surface's two pooled MenuSurfaces is active, so it carries the dropdown's own styling.
    layout().setAlignItems(YGAlignStretch);
    layout().setMinWidth(MENU_MIN_WIDTH);
    layout().setMinHeight(MENU_MIN_HEIGHT);

    onChildAdded.subscribe(this, [this](AKNode *, AKNode *)
    {
        for (AKNode *c : children())
        {
            auto *child { dynamic_cast<MenuItem*>(c) };
            if (child)
                child->setUIScale(m_uiScale);
        }

        refreshDividers();
        refreshShortcuts();
    });

    onChildRemoved.subscribe(this, [this](AKNode *)
    {
        refreshDividers();
        refreshShortcuts();
    });
}

void MenuItemsContainer::refreshDividers() noexcept
{
    // Whether a shown item (not a divider) follows each position
    const auto &items { children() };
    std::vector<bool> contentAfter(items.size() + 1, false);
    size_t i { items.size() };

    for (auto it = items.rbegin(); it != items.rend(); it++, i--)
    {
        auto *item { dynamic_cast<MenuItem*>(*it) };
        const bool content { item && !item->hidden() && !dynamic_cast<Divider*>(item) };
        contentAfter[i - 1] = contentAfter[i] || content;
    }

    bool contentBefore { false };      // A shown item precedes (at all)
    bool contentSinceDivider { false }; // A shown item precedes, after the last shown divider
    i = 0;

    for (AKNode *node : items)
    {
        auto *item { dynamic_cast<MenuItem*>(node) };
        const bool after { contentAfter[i + 1] };
        i++;

        if (!item)
            continue;

        if (auto *divider { dynamic_cast<Divider*>(item) })
        {
            bool shown;

            if (divider->hidden())
                shown = false;
            else if (divider->text)
                shown = true;
            else
                shown = contentSinceDivider && after;

            divider->setVisible(shown);
            divider->line.setVisible(shown && contentBefore && after);

            if (shown)
                contentSinceDivider = false;
        }
        else if (!item->hidden())
        {
            contentBefore = true;
            contentSinceDivider = true;
        }
    }
}

void MenuItemsContainer::refreshShortcuts() noexcept
{
    std::vector<std::pair<ShortcutLabel*, bool>> labels;
    float width { 0.f };

    for (AKNode *c : children())
    {
        auto *item { dynamic_cast<MenuItem*>(c) };

        if (!item)
            continue;

        for (AKNode *n : item->children())
            if (auto *label { dynamic_cast<ShortcutLabel*>(n) })
            {
                const bool shown { !item->hidden() };
                labels.emplace_back(label, shown);

                if (shown)
                    width = std::max(width, label->naturalWidth());
            }
    }

    for (auto &[label, shown] : labels)
        label->setColumnWidth(width);
}

void MenuItemsContainer::setUIScale(float scale) noexcept
{
    if (m_uiScale == scale)
        return;

    m_uiScale = scale;
    layout().setMinWidth(MENU_MIN_WIDTH * scale);
    layout().setMinHeight(MENU_MIN_HEIGHT * scale);

    for (AKNode *c : children())
        if (auto *child { dynamic_cast<MenuItem*>(c) })
            child->setUIScale(scale);
}
