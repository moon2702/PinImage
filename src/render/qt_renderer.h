#pragma once

#include <QImage>
#include <QPainter>

class ShmBuffer;

/**
 * @brief Renders a QImage into a Wayland SHM buffer using QPainter.
 *
 * Stateless — all parameters are passed per call.  The target buffer's
 * pixel data is overwritten on every render() invocation.
 */
class QtRenderer {
public:
    QtRenderer() = default;

    /**
     * @brief Render @p image at the given scale and opacity into @p buffer.
     *
     * The image is drawn centred in the buffer with SmoothPixmapTransform
     * for high-quality scaling.  The buffer is filled with transparent
     * pixels first, then the image is composited on top with @p opacity.
     *
     * @param image   Source image (any format — QPainter handles conversion).
     * @param scale   Scale factor applied to the image dimensions.
     * @param opacity Opacity applied to the painter (0.0 = transparent,
     *                1.0 = fully opaque).
     * @param buffer  Target SHM buffer (must already be allocated).
     */
    void render(const QImage& image, double scale, double opacity,
                ShmBuffer& buffer);

    /** Convenience: render at 1:1 scale, full opacity. */
    void render(const QImage& image, ShmBuffer& buffer) {
        render(image, 1.0, 1.0, buffer);
    }
};
