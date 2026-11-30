#ifndef DIVIDER_H
#define DIVIDER_H

#include <Nodes/MenuItem.h>
#include <AK/Nodes/AKThreePatch.h>

using namespace CZ;

/**
 * @brief A separator line, optionally with a section title.
 *
 * Its visibility (and its line's) is decided by its container, see MenuItemsContainer::refreshDividers().
 */
class Divider : public MenuItem
{
public:
    Divider(const std::string &title = "", AKNode *parent = nullptr) noexcept;
    ~Divider() noexcept;
    void setHover(bool hover) noexcept override;
    void setText(const std::string &title) noexcept override { setTitle(title); }
    void pointerEnterEvent(const CZPointerEnterEvent &e) override;
    void setTitle(const std::string &title) noexcept;
    AKThreePatch line { CZOrientation::H, this };
    std::unique_ptr<AKText> text;
protected:
    void applyUIScale() noexcept override;
};

#endif // DIVIDER_H
