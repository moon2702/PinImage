#pragma once

extern "C" {
#include <wayland-client.h>
}

#include <QImage>
#include <cstdint>

/**
 * @brief RAII wrapper around wl_shm_pool and wl_buffer.
 *
 * Allocates a shared-memory buffer of the given size, creates a wl_buffer
 * from it, and exposes a raw pointer for CPU-side pixel writes (QPainter).
 */
class ShmBuffer {
public:
    ShmBuffer() = default;
    ~ShmBuffer() { destroy(); }

    ShmBuffer(const ShmBuffer&) = delete;
    ShmBuffer& operator=(const ShmBuffer&) = delete;
    ShmBuffer(ShmBuffer&& other) noexcept;
    ShmBuffer& operator=(ShmBuffer&& other) noexcept;

    /// Allocate a buffer of `width` x `height` in WL_SHM_FORMAT_ARGB8888.
    /// @return true on success.
    bool init(wl_shm* shm, int width, int height);

    /// Release current buffer and re-allocate with new dimensions.
    bool resize(wl_shm* shm, int width, int height);

    /// Pointer to the pixel data (ARGB32, suitable for QImage).
    void* data() const { return data_; }

    /// Size of the data buffer in bytes.
    size_t size() const { return static_cast<size_t>(stride_ * height_); }

    wl_buffer* buffer() const { return buffer_; }

    int width() const { return width_; }
    int height() const { return height_; }
    int stride() const { return stride_; }

    /// Release the wl_buffer and shm pool.
    void destroy();

private:
    bool allocate(wl_shm* shm, int width, int height);

    wl_shm_pool* pool_ = nullptr;
    wl_buffer* buffer_ = nullptr;
    void* data_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    int stride_ = 0;
    int fd_ = -1;
};
