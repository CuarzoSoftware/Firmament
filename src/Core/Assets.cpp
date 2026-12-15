#include <Core/Assets.h>
#include <Core/Firmament.h>
#include <Core/Log.h>
#include <AssetBroker/ABCore.h>
#include <Ream/RSurface.h>
#include <Ream/RPass.h>
#include <Ream/RCore.h>
#include <Ream/RDevice.h>
#include <drm_fourcc.h>
#include <cstring>
#include <CZ/skia/core/SkPath.h>
#include <CZ/skia/core/SkRRect.h>
#include <cassert>

std::shared_ptr<RImage> Assets::loadIcon(const std::string &icon, Int32 size) noexcept
{
    if (!m_ab || icon.empty())
        return {};

    ABIconKey key;
    key.names = { icon };
    key.size = size;
    key.themes = { DEFAULT_ICON_THEME, FALLBACK_ICON_THEME, "" };

    auto img { m_ab->icon(key, { size, size }) };

    if (img)
        remember(img, { img, key, {} });

    return img;
}

void Assets::init() noexcept
{
    // Icons and images: through the cz-asset-broker service if it's running (shared with other
    // apps as DMA-bufs, looked up and rasterized once), otherwise loaded here. Local lookups reuse
    // Firmament's XDGKit.
    m_ab = ABCore::GetOrMake();

    if (m_ab)
    {
        m_ab->setXDGKit(GetFirm()->xdgkit);
        Log(CZInfo, CZLN, "Icons from {}", m_ab->remote() ? "the asset broker service" : "this process");

        // Installed with Firmament (see meson.build).
        const auto logoPath { std::filesystem::path(CZ_FIRMAMENT_ASSETS_DIR) / "Cuarzo.png" };
        logo = m_ab->image(logoPath);

        if (logo)
            remember(logo, { logo, {}, logoPath });
    }
    else
        Log(CZError, CZLN, "Failed to create the ABCore: icons won't load");

    if (!logo)
        Log(CZError, CZLN, "Failed to load the logo from {} (is Firmament installed?)", CZ_FIRMAMENT_ASSETS_DIR);

    // A 5x3 nine-slice-ish patch with a 1px horizontal line, used by menu dividers.
    auto surface { RSurface::Make(SkISize(5, 3), 1, true) };
    assert(surface);
    auto pass { surface->beginPass(RPassCap::RPassCap_SkCanvas) };
    assert(pass);
    auto *c { pass->getCanvas() };
    c->clear(SK_ColorTRANSPARENT);
    SkPaint p;
    p.setColor(SK_ColorBLACK);
    p.setAntiAlias(true);
    p.setStroke(true);
    p.setStrokeWidth(1);
    c->drawLine(SkPoint(0, 1), SkPoint(5, 1), p);
    pass.reset();
    divider3Patch = surface->image();

    // Toggle marks (see Toggle): an outlined rounded box (or circle, radio), with a check mark
    // (dot) when on and a dash when mixed. Drawn black, recolored like the text. 48 px for 16 pt.
    enum class Mark { None, Check, Dash, Dot };

    const auto drawMark = [](bool circle, Mark mark) -> std::shared_ptr<RImage> {
        auto glyph { RSurface::Make(SkISize(48, 48), 1, true) };

        if (!glyph)
            return {};

        auto glyphPass { glyph->beginPass(RPassCap::RPassCap_SkCanvas) };

        if (!glyphPass)
            return {};

        auto *gc { glyphPass->getCanvas() };
        gc->clear(SK_ColorTRANSPARENT);
        SkPaint gp;
        gp.setColor(SK_ColorBLACK);
        gp.setAntiAlias(true);
        gp.setStroke(true);
        gp.setStrokeWidth(3.5f);
        gp.setStrokeCap(SkPaint::kRound_Cap);
        gp.setStrokeJoin(SkPaint::kRound_Join);

        const SkRect box { SkRect::MakeXYWH(5.f, 5.f, 38.f, 38.f) };

        if (circle)
            gc->drawOval(box, gp);
        else
            gc->drawRRect(SkRRect::MakeRectXY(box, 9.f, 9.f), gp);

        gp.setStrokeWidth(4.5f);

        switch (mark)
        {
        case Mark::Check:
        {
            SkPath path;
            path.moveTo(15.f, 24.5f);
            path.lineTo(21.5f, 31.f);
            path.lineTo(33.f, 17.f);
            gc->drawPath(path, gp);
            break;
        }
        case Mark::Dash:
            gc->drawLine(SkPoint::Make(16.f, 24.f), SkPoint::Make(32.f, 24.f), gp);
            break;
        case Mark::Dot:
            gp.setStroke(false);
            gc->drawCircle(24.f, 24.f, 8.f, gp);
            break;
        case Mark::None:
            break;
        }

        glyphPass.reset();
        return glyph->image();
    };

    checkOff = drawMark(false, Mark::None);
    check = drawMark(false, Mark::Check);
    mixed = drawMark(false, Mark::Dash);
    radioOff = drawMark(true, Mark::None);
    radio = drawMark(true, Mark::Dot);
    radioMixed = drawMark(true, Mark::Dash);

    caret = loadIcon("arrow-right", 48);
    if (caret) Log(CZInfo, "Found arrow-right icon for submenu");
    else       Log(CZError, "Failed to find arrow-right icon for submenu");
}

std::shared_ptr<RImage> Assets::imageFromPixels(const HNIconPixels &pixels) noexcept
{
    if (pixels.empty() || !pixels.valid())
        return {};

    auto ream { RCore::Get() };

    if (!ream || !ream->mainDevice())
        return {};

    // The pixels are 0xAARRGGBB words: ARGB8888 in DRM terms. Swizzled to ABGR8888 if the device
    // can't sample the former.
    const auto &formats { ream->mainDevice()->textureFormats().formats() };
    auto format { formats.find(DRM_FORMAT_ARGB8888) };
    std::vector<UInt8> swizzled;
    const UInt8 *data { pixels.data.data() };

    if (format == formats.end())
    {
        format = formats.find(DRM_FORMAT_ABGR8888);

        if (format == formats.end())
            return {};

        swizzled.resize(pixels.data.size());

        for (size_t i = 0; i < pixels.data.size(); i += 4)
        {
            UInt32 argb;
            std::memcpy(&argb, data + i, 4);
            const UInt32 abgr { (argb & 0xFF00FF00) | ((argb & 0x00FF0000) >> 16) | ((argb & 0x000000FF) << 16) };
            std::memcpy(swizzled.data() + i, &abgr, 4);
        }

        data = swizzled.data();
    }

    RPixelBufferInfo info {};
    info.pixels = const_cast<UInt8*>(data);
    info.stride = pixels.width * 4;
    info.format = format->format();
    info.size = SkISize::Make(Int32(pixels.width), Int32(pixels.height));
    return RImage::MakeFromPixels(info, *format);
}

/* ---------------------------------- Scale specific images ---------------------------------- */

void Assets::remember(const std::shared_ptr<RImage> &image, Source source) noexcept
{
    std::erase_if(m_sources, [](const auto &pair){ return pair.second.image.expired(); });
    m_sources[image.get()] = std::move(source);
}

std::shared_ptr<RImage> Assets::sized(const std::shared_ptr<RImage> &image, Int32 pixels, Int32 scale) noexcept
{
    CZ_UNUSED(scale) // pixels are already physical: the same artwork for every scale

    if (!image || !m_ab)
        return image;

    auto src { m_sources.find(image.get()) };

    if (src == m_sources.end() || src->second.image.expired())
        return image;

    // Its larger side at that size, keeping the proportions. The same lookup (so an SVG is rendered
    // again from the same file: other sizes of a theme may be different artwork, e.g. padded for
    // panels). Shared and cached by the ABCore (and the service).
    const SkISize box { std::max(1, pixels), std::max(1, pixels) };
    const Source &source { src->second };
    auto img { source.path.empty() ? m_ab->icon(source.key, box) : m_ab->image(source.path, box) };
    return img ? img : image;
}

AKImageFrame::ImageProvider Assets::provider(std::shared_ptr<RImage> image) noexcept
{
    if (!image)
        return nullptr;

    return [this, image](Int32 pixels, Int32 scale){ return sized(image, pixels, scale); };
}

void Assets::show(AKImageFrame &frame, std::shared_ptr<RImage> image) noexcept
{
    if (image)
        frame.setImageProvider(provider(image));
    else
        frame.setImage(nullptr);
}
