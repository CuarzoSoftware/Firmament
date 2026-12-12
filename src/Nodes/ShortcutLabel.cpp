#include <Nodes/ShortcutLabel.h>
#include <Core/Types.h>
#include <AK/AKApp.h>
#include <CZ/AK/Events/AKBakeEvent.h>
#include <CZ/Ream/RPass.h>
#include <CZ/skia/core/SkCanvas.h>
#include <CZ/skia/core/SkFontMgr.h>
#include <CZ/skia/core/SkFontMetrics.h>
#include <CZ/skia/core/SkTypeface.h>
#include <cmath>

// Sizes at UI scale 1
static constexpr float KeySize { ITEM_FONT_SIZE };
static constexpr float SymbolSize { ITEM_FONT_SIZE + 1.f }; // ⌃ ⌥ ⇧ ⌘ ⌫ → are thin
static constexpr float Spacing { 1.f };
static constexpr float Height { 16.f };

namespace
{
    const SkFontStyle Style { SkFontStyle::kMedium_Weight, SkFontStyle::kNormal_Width, SkFontStyle::kUpright_Slant };

    SkUnichar FirstCodePoint(const std::string &s) noexcept
    {
        if (s.empty()) return 0;
        const auto *b { reinterpret_cast<const unsigned char*>(s.data()) };
        if (b[0] < 0x80) return b[0];
        if ((b[0] & 0xE0) == 0xC0 && s.size() >= 2) return ((b[0] & 0x1F) << 6) | (b[1] & 0x3F);
        if ((b[0] & 0xF0) == 0xE0 && s.size() >= 3) return ((b[0] & 0x0F) << 12) | ((b[1] & 0x3F) << 6) | (b[2] & 0x3F);
        if ((b[0] & 0xF8) == 0xF0 && s.size() >= 4) return ((b[0] & 0x07) << 18) | ((b[1] & 0x3F) << 12) | ((b[2] & 0x3F) << 6) | (b[3] & 0x3F);
        return 0;
    }

    sk_sp<SkTypeface> Match(const char *family) noexcept
    {
        auto mgr { AKApp::Get()->fontManager() };
        sk_sp<SkTypeface> face { mgr->matchFamilyStyle(family, Style) };
        return face ? face : mgr->legacyMakeTypeface(nullptr, Style);
    }

    sk_sp<SkTypeface> Inter() noexcept
    {
        static const sk_sp<SkTypeface> face { Match("Inter") };
        return face;
    }

    // Inter if it has the symbol, else the first of these fonts that does (Adwaita Sans draws ⌃ big
    // and centered, Noto Sans Symbols tiny and low), else any
    sk_sp<SkTypeface> FaceFor(SkUnichar cp) noexcept
    {
        if (Inter()->unicharToGlyph(cp) != 0)
            return Inter();

        static const sk_sp<SkTypeface> preferred[]
        {
            AKApp::Get()->fontManager()->matchFamilyStyle("Adwaita Sans", Style),
            AKApp::Get()->fontManager()->matchFamilyStyle("Noto Sans Symbols", Style),
        };

        for (const auto &face : preferred)
            if (face && face->unicharToGlyph(cp) != 0)
                return face;

        if (auto other { AKApp::Get()->fontManager()->matchFamilyStyleCharacter(nullptr, Style, nullptr, 0, cp) })
            return other;

        return Inter();
    }
}

ShortcutLabel::ShortcutLabel(AKNode *parent) noexcept : AKBakeable(parent)
{
    const SkRegion empty;
    setInputRegion(&empty);
    onColorSchemeChanged.subscribe(this, [this](CZColorScheme){ setColor(m_color); });
    relayout();
}

void ShortcutLabel::setShortcut(const HNShortcut &shortcut) noexcept
{
    if (shortcut == m_shortcut)
        return;

    m_shortcut = shortcut;
    relayout();
}

void ShortcutLabel::setColor(CZAdaptiveColor color) noexcept
{
    m_color = color;
    const SkColor resolved { color.resolve(colorScheme()) };

    if (resolved == m_resolved)
        return;

    m_resolved = resolved;
    addChange(CHGlyphs);
    addDamage(AK_IRECT_INF);
}

void ShortcutLabel::setUIScale(float scale) noexcept
{
    if (scale == m_scale)
        return;

    m_scale = scale;
    relayout();
}

void ShortcutLabel::relayout() noexcept
{
    const float k { m_scale };
    m_parts.clear();

    const auto add = [&](const std::string &text, float size){
        const SkUnichar cp { FirstCodePoint(text) };
        SkFont font { cp < 0x80 ? Inter() : FaceFor(cp), size * k };
        font.setEdging(SkFont::Edging::kAntiAlias);
        font.setSubpixel(true);
        m_parts.push_back({ text, font, font.measureText(text.data(), text.size(), SkTextEncoding::kUTF8) });
    };

    if (!m_shortcut.empty())
    {
        if (m_shortcut.has(HNShortcut::Ctrl))  add("⌃", SymbolSize);
        if (m_shortcut.has(HNShortcut::Alt))   add("⌥", SymbolSize);
        if (m_shortcut.has(HNShortcut::Shift)) add("⇧", SymbolSize);
        if (m_shortcut.has(HNShortcut::Super)) add("⌘", SymbolSize);
        const std::string key { m_shortcut.keyLabel() };
        add(key, FirstCodePoint(key) < 0x80 ? KeySize : SymbolSize);
    }

    float width { 0.f };
    for (const auto &p : m_parts)
        width += p.width;
    if (!m_parts.empty())
        width += Spacing * k * float(m_parts.size() - 1);

    layout().setWidth(std::ceil(width));
    layout().setHeight(std::ceil(Height * k));
    addChange(CHGlyphs);
    addDamage(AK_IRECT_INF);
}

void ShortcutLabel::bakeEvent(const AKBakeEvent &e)
{
    if (e.damage.isEmpty() && !e.changes.testAnyOf(CHGlyphs, CHSize))
        return;

    auto pass { e.surface->beginPass(RPassCap_SkCanvas) };

    if (!pass)
        return;

    SkCanvas &c { *pass->getCanvas() };
    c.save();
    c.clipIRect(SkIRect::MakeSize(worldRect().size()));
    c.clear(SK_ColorTRANSPARENT);

    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(m_resolved);

    // Everything is centered on the middle of Inter's capital letters
    SkFontMetrics metrics;
    SkFont(Inter(), KeySize * m_scale).getMetrics(&metrics);
    const float capHeight { metrics.fCapHeight > 0.f ? metrics.fCapHeight : KeySize * m_scale * 0.7f };
    const float baseline { (Height * m_scale + capHeight) / 2.f };
    const float middle { baseline - capHeight / 2.f };

    float x { 0.f };

    for (const auto &p : m_parts)
    {
        float y { baseline };

        // Symbols on their ink's center (they sit high or low in their fonts)
        if (FirstCodePoint(p.text) >= 0x80)
        {
            SkRect ink;
            p.font.measureText(p.text.data(), p.text.size(), SkTextEncoding::kUTF8, &ink);
            y = middle - ink.centerY();
        }

        c.drawSimpleText(p.text.data(), p.text.size(), SkTextEncoding::kUTF8, x, y, p.font, paint);
        x += p.width + Spacing * m_scale;
    }

    c.restore();
}
