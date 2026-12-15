#ifndef TOGGLE_H
#define TOGGLE_H

#include <Nodes/MenuItem.h>
#include <Nodes/ShortcutLabel.h>
#include <AK/Nodes/AKImageFrame.h>
#include <Heaven/Bar/HNToggle.h>
#include <memory>

/**
 * @brief A menu row with a checked/unchecked/mixed state, shown as a leading box (a circle for
 *        radio toggles): empty, with a check mark (dot) or with a dash.
 */
class Toggle final : public MenuItem
{
public:
    Toggle(const std::string &text = "", AKNode *parent = nullptr) noexcept;
    ~Toggle() noexcept;

    void setText(const std::string &text) noexcept override;
    void setShortcut(const HNShortcut &shortcut) noexcept override;
    void setEnabled(bool enabled) noexcept override;
    bool enabled() const noexcept override { return m_enabled; }
    void setChecked(bool checked) noexcept override;

    void setState(CZ::HNBarAPI::HNToggle::State state) noexcept;
    void setStyle(CZ::HNBarAPI::HNToggle::Style style) noexcept;
    void setHover(bool hover) noexcept override;

    void pointerButtonEvent(const CZPointerButtonEvent &e) override;

    AKImageFrame icon { this }; ///< The box: empty, checked (radio: a dot) or mixed (a dash).
    AKText text;
    AKContainer spacer;
    std::unique_ptr<ShortcutLabel> shortcut;

private:
    void applyColors() noexcept;
    bool m_hover { false };
    bool m_enabled { true };
    void updateMark() noexcept;
    CZ::HNBarAPI::HNToggle::State m_state { CZ::HNBarAPI::HNToggle::State::Off };
    CZ::HNBarAPI::HNToggle::Style m_style { CZ::HNBarAPI::HNToggle::Style::Check };
protected:
    void applyUIScale() noexcept override;
};

#endif // TOGGLE_H
