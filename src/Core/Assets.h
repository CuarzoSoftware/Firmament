#ifndef ASSETS_H
#define ASSETS_H

#include <Core/Types.h>
#include <Ream/RImage.h>
#include <AK/Nodes/AKImageFrame.h>
#include <Heaven/HNIconPixels.h>
#include <string>

namespace CZ { class ABCore; }
using namespace CZ;

/**
 * @brief Loads and holds the images/icons shared across Firmament nodes.
 *
 * Owned by Firmament and reachable through GetFirm()->assets.
 */
class Assets
{
public:
    Assets() noexcept = default;

    /// Loads every asset. Call once, after XDGKit and RCore are available.
    void init() noexcept;

    /**
     * @brief Loads a themed icon by freedesktop name at @p size logical px (rendered at 2x).
     *
     * Through the cz-asset-broker service if it's running (shared with other apps as DMA-bufs),
     * otherwise loaded here.
     *
     * @return The image, or nullptr if the icon could not be found/decoded.
     */
    std::shared_ptr<RImage> loadIcon(const std::string &icon, Int32 size) noexcept;

    /**
     * @brief Shows @p image in @p frame at the size it's drawn at on each screen (scale specific,
     *        see ABCore::SizedProvider()): never a 2x image scaled down on a 1x screen.
     */
    void show(AKImageFrame &frame, std::shared_ptr<RImage> image) noexcept;

    /**
     * @brief An image from icon pixels sent by an app (see HNIconPixels), or nullptr if empty or
     *        the pixels can't be uploaded.
     */
    std::shared_ptr<RImage> imageFromPixels(const HNIconPixels &pixels) noexcept;

    std::shared_ptr<RImage> logo;          ///< System (Cuarzo) logo shown at the far left.
    std::shared_ptr<RImage> checkOff;      ///< Empty rounded box: unchecked toggles.
    std::shared_ptr<RImage> check;         ///< The box with a check mark: checked toggles.
    std::shared_ptr<RImage> mixed;         ///< The box with a dash: toggles in the mixed state.
    std::shared_ptr<RImage> radioOff;      ///< Empty circle: unselected radio toggles.
    std::shared_ptr<RImage> radio;         ///< The circle with a dot: the selected radio toggle.
    std::shared_ptr<RImage> radioMixed;    ///< The circle with a dash: radio toggles in the mixed state.

private:
    std::shared_ptr<ABCore> m_ab;
};

#endif // ASSETS_H
