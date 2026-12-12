#ifndef ACTION_H
#define ACTION_H

#include <Nodes/MenuItem.h>
#include <Nodes/ShortcutLabel.h>
#include <AK/Nodes/AKImageFrame.h>
#include <memory>

/**
 * @brief A clickable menu row: optional leading icon, title and optional trailing shortcut.
 */
class Action final : public MenuItem
{
public:
    Action(const std::string &text = "", AKNode *parent = nullptr) noexcept;
    ~Action() noexcept;

    void setText(const std::string &text) noexcept override;
    void setIconName(const std::string &iconName) noexcept override;
    void setIconPixels(const HNIconPixels &pixels, bool flat) noexcept override;
    void setShortcut(const HNShortcut &shortcut) noexcept override;
    void setEnabled(bool enabled) noexcept override;
    bool enabled() const noexcept override { return m_enabled; }
    void setHover(bool hover) noexcept override;

    void pointerButtonEvent(const CZPointerButtonEvent &e) override;

    std::unique_ptr<AKImageFrame> icon;
    AKText text;
    AKContainer spacer;
    std::unique_ptr<ShortcutLabel> shortcut;

private:
    void applyColors() noexcept;
    void updateIcon() noexcept;
    std::string m_iconName;
    std::shared_ptr<RImage> m_pixelsImage; ///< From HNIconPixels (preferred over m_iconName)
    bool m_pixelsFlat { false };
    bool m_hover { false };
    bool m_enabled { true };
protected:
    void applyUIScale() noexcept override;
};

#endif // ACTION_H
