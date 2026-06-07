#pragma once

extern "C" {
#include <wayland-client.h>
}

#include <QImage>
#include <cstdint>

/**
 * @brief RAII wrapper around a wl_shm_pool and its wl_buffer.
 *
 * Allocates a single WL_SHM_FORMAT_ARGB8888 buffer via memfd_create +
 * mmap, exposing a raw pixel pointer for CPU-side writes (e.g. QPainter).
 *
 * Move-only — copying would alias the underlying fd and mmap region.
 * Double-destroy is safe (idempotent).
 */
class ShmBuffer {
public:
    ShmBuffer() = default;
    ~ShmBuffer() { destroy(); }

    ShmBuffer(const ShmBuffer&) = delete;
    ShmBuffer& operator=(const ShmBuffer&) = delete;
    ShmBuffer(ShmBuffer&& other) noexcept;
    ShmBuffer& operator=(ShmBuffer&& other) noexcept;

    /**
     * @brief Allocate a buffer of @p width × @p height in ARGB8888.
     * @return true on success.
     */
    bool init(wl_shm* shm, int width, int height);

    /**
     * @brief Re-allocate the buffer to new dimensions.
     *
     * Equivalent to destroy() + init().  If the new size matches the
     * current size this is a no-op.
     */
    bool resize(wl_shm* shm, int width, int height);

    /** @brief Raw pixel pointer (ARGB32, suitable for QImage wrapping). */
    void* data() const { return data_; }

    /** @brief Total size of the pixel data in bytes (stride × height). */
    size_t size() const { return static_cast<size_t>(stride_ * height_); }

    /** @brief The Wayland buffer object to pass to wl_surface_attach. */
    wl_buffer* buffer() const { return buffer_; }

    int width()  const { return width_; }
    int height() const { return height_; }
    int stride() const { return stride_; }

    /** @brief Release the wl_buffer and shm pool, unmap memory.  Idempotent. */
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
