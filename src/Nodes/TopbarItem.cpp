#include <AK/Nodes/AKImageFrame.h>
#include <Ream/RImage.h>
#include <CZ/Ream/Ream.h>
#include <Core/Events/CZPointerButtonEvent.h>
#include <Nodes/TopbarItem.h>
#include <Surfaces/TopbarSurface.h>
#include <Core/Firmament.h>
#include <AK/AKLog.h>
#include <AK/AKTheme.h>
#include <AK/Events/AKBakeEvent.h>
#include <AK/Nodes/AKSubScene.h>
#include <Ream/RPass.h>
#include <Ream/RSurface.h>
#include <CZ/skia/core/SkCanvas.h>
#include <cmath>

// A bit darker than AKTheme::SystemRed
static constexpr CZAdaptiveColor BadgeColor { 0xFFE0262B, 0xFFE0333A };

/// The icon (its child) with a red dot over its top right corner. The icon is cut around the dot:
/// what's behind it, the bar, shows through the gap.
class BadgedIcon final : public AKSubScene
{
public:
    using AKSubScene::AKSubScene;

    void setBadge(bool shown) noexcept
    {
        if (m_shown == shown)
            return;

        m_shown = shown;
        addDamage(AK_IRECT_INF); // Also the icon again, under the dot
        repaint(); // addDamage() doesn't ask for a frame
    }

    void setUIScale(float scale) noexcept
    {
        m_uiScale = scale;
        addDamage(AK_IRECT_INF);
        repaint();
    }

protected:
    void bakeEvent(const AKBakeEvent &e) override
    {
        bakeChildren(e);

        if (!m_shown || e.damage.isEmpty())
            return;

        // bakeChildren() leaves it in world coordinates
        auto geometry { e.surface->geometry() };
        geometry.viewport.offsetTo(0, 0);
        e.surface->setGeometry(geometry);

        // On a bell's shoulder (the icon is a square as tall as the node, centered)
        const SkScalar w { SkIntToScalar(worldRect().width()) }, h { SkIntToScalar(worldRect().height()) };
        const SkPoint center { w * 0.5f + h * 0.3f, h * 0.22f };
        const SkScalar radius { TOPBAR_BADGE_SIZE * 0.5f * m_uiScale };

        auto pass { e.surface->beginPass(RPassCap_SkCanvas) };
        SkCanvas &c { *pass->getCanvas() };
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setBlendMode(SkBlendMode::kClear);
        c.drawCircle(center, radius + TOPBAR_BADGE_GAP * m_uiScale, paint);
        paint.setBlendMode(SkBlendMode::kSrcOver);
        paint.setColor(BadgeColor.resolve(colorScheme()));
        c.drawCircle(center, radius, paint);
        e.damage.setRect(SkIRect::MakeSize(worldRect().size()));
    }

private:
    bool m_shown { false };
    float m_uiScale { 1.f };
};

TopbarItem::TopbarItem(AKNode *parent) noexcept : AKContainer(YGFlexDirectionRow, false, parent)
{
    setInputRegion(nullptr);
    layout().setHeightPercent(100.f);
    layout().setJustifyContent(YGJustifyCenter);
    layout().setAlignItems(YGAlignCenter);
    applyUIScale();
}

TopbarItem::~TopbarItem() noexcept = default;

void TopbarItem::setUIScale(float scale) noexcept
{
    if (m_uiScale == scale)
        return;

    m_uiScale = scale;
    applyUIScale();
}

void TopbarItem::applyUIScale() noexcept
{
    const float s { m_uiScale };
    layout().setPadding(YGEdgeHorizontal, TOPBAR_ITEM_PADDING * s);

    if (title)
        title->setFontSize(TOPBAR_FONT_SIZE * s);

    if (icon)
    {
        icon->layout().setHeight(TOPBAR_ICON_SIZE * s);
        icon->layout().setWidth((TOPBAR_ICON_SIZE + 3) * s);
    }

    if (m_badged)
        m_badged->setUIScale(s);
}

void TopbarItem::setText(const std::string &text) noexcept
{
    if (!title)
    {
        title.reset(new AKText(text, this));
        title->setFontSize(TOPBAR_FONT_SIZE * m_uiScale);
        title->setFontStyle(SkFontStyle(
            SkFontStyle::Weight::kMedium_Weight,
            SkFontStyle::Width::kNormal_Width,
            SkFontStyle::Slant::kUpright_Slant));
    }
    else
        title->setText(text);
}

void TopbarItem::setIcon(std::shared_ptr<RImage> img) noexcept
{
    if (!icon)
    {
        icon.reset(new AKImageFrame(this));
        icon->setAlignment(CZ::CZAlignCenter);
        icon->setSizeMode(AKImageFrame::SizeMode::Contain);
        applyUIScale();
    }

    GetFirm()->assets.show(*icon, img); // Sized for each screen's scale
}

void TopbarItem::setBadge(bool shown) noexcept
{
    if (!icon || (!m_badged && !shown))
        return;

    if (!m_badged)
    {
        m_badged = std::make_unique<BadgedIcon>();
        m_badged->insertBefore(icon.get());
        icon->setParent(m_badged.get());
        applyUIScale();
    }

    m_badged->setBadge(shown);
}

void TopbarItem::pointerEnterEvent(const CZPointerEnterEvent &e)
{
    AKContainer::pointerEnterEvent(e);

    if (GetFirm()->activeTopbarItem && GetFirm()->activeTopbarItem != this)
        GetFirm()->setActiveTopbarItem(this);
}

void TopbarItem::pointerButtonEvent(const CZPointerButtonEvent &e)
{
    AKContainer::pointerButtonEvent(e);

    if (e.button != BTN_LEFT)
        return;

    // Whether its menu is open is known on press only: the press outside the menu closes it (the
    // compositor dismisses the popup, before or after the press gets here), so on release it'd
    // always open again
    if (e.pressed)
    {
        m_menuWasOpen = GetFirm()->topbarMenuOpenOrJustClosed(this);
        m_pressSeen = true;
        return;
    }

    // The press may not get here (taken by the menu's dismissal): asked now then
    const bool wasOpen { m_pressSeen ? m_menuWasOpen : GetFirm()->topbarMenuOpenOrJustClosed(this) };
    m_menuWasOpen = m_pressSeen = false;

    // Clicked again: closes it, like macOS
    GetFirm()->setActiveTopbarItem(wasOpen ? nullptr : this);
}
