#include "render/qt_renderer.h"
#include "wayland/shm_buffer.h"

void QtRenderer::render(const QImage& image, double scale, double opacity,
                        ShmBuffer& buffer)
{
    if (image.isNull()) return;

    int bw = buffer.width();
    int bh = buffer.height();

    // Create a QImage that wraps the SHM buffer memory (ARGB32, no copy).
    QImage canvas(static_cast<uchar*>(buffer.data()), bw, bh,
                  buffer.stride(), QImage::Format_ARGB32_Premultiplied);

    // Fill transparent background first.
    canvas.fill(Qt::transparent);

    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setRenderHint(QPainter::Antialiasing, true);

    // Apply opacity via painter opacity.
    painter.setOpacity(opacity);

    // Scale the image to fit the buffer, maintaining aspect ratio.
    QSize targetSize = image.size() * scale;
    QRect targetRect(QPoint(0, 0), targetSize);
    targetRect.moveCenter(QPoint(bw / 2, bh / 2));

    painter.drawImage(targetRect, image);
    painter.end();
}
