#pragma once

#include <QImage>
#include <QPainter>

class ShmBuffer;

/**
 * @brief Renders a QImage into a Wayland SHM buffer using QPainter.
 *
 * Supports scale and opacity parameters. The image is drawn centered
 * and scaled to fit the buffer dimensions.
 */
class QtRenderer {
public:
    QtRenderer() = default;

    /// Render `image` at the given scale & opacity into `buffer`.
    /// The buffer's pixel data is overwritten.
    void render(const QImage& image, double scale, double opacity,
                ShmBuffer& buffer);

    /// Convenience: render at 1:1 scale, full opacity.
    void render(const QImage& image, ShmBuffer& buffer) {
        render(image, 1.0, 1.0, buffer);
    }
};
