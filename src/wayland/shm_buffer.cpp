#include "wayland/shm_buffer.h"

#include <QDebug>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

ShmBuffer::ShmBuffer(ShmBuffer&& other) noexcept
    : pool_(other.pool_)
    , buffer_(other.buffer_)
    , data_(other.data_)
    , width_(other.width_)
    , height_(other.height_)
    , stride_(other.stride_)
    , fd_(other.fd_)
{
    other.pool_ = nullptr;
    other.buffer_ = nullptr;
    other.data_ = nullptr;
    other.fd_ = -1;
    other.width_ = other.height_ = other.stride_ = 0;
}

ShmBuffer& ShmBuffer::operator=(ShmBuffer&& other) noexcept
{
    if (this != &other) {
        destroy();
        pool_ = other.pool_;
        buffer_ = other.buffer_;
        data_ = other.data_;
        width_ = other.width_;
        height_ = other.height_;
        stride_ = other.stride_;
        fd_ = other.fd_;
        other.pool_ = nullptr;
        other.buffer_ = nullptr;
        other.data_ = nullptr;
        other.fd_ = -1;
        other.width_ = other.height_ = other.stride_ = 0;
    }
    return *this;
}

bool ShmBuffer::init(wl_shm* shm, int width, int height)
{
    destroy();
    return allocate(shm, width, height);
}

bool ShmBuffer::resize(wl_shm* shm, int width, int height)
{
    if (width == width_ && height == height_)
        return true;
    destroy();
    return allocate(shm, width, height);
}

bool ShmBuffer::allocate(wl_shm* shm, int width, int height)
{
    width_ = width;
    height_ = height;
    stride_ = width * 4; // ARGB8888 = 4 bytes per pixel
    size_t totalSize = static_cast<size_t>(stride_) * height;

    // Create an anonymous shared memory file.
    static const char shmName[] = "/pinimage-shm";
    fd_ = memfd_create(shmName, MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (fd_ < 0) {
        qCritical() << "ShmBuffer: memfd_create failed";
        return false;
    }

    if (ftruncate(fd_, static_cast<off_t>(totalSize)) < 0) {
        qCritical() << "ShmBuffer: ftruncate failed";
        ::close(fd_);
        fd_ = -1;
        return false;
    }

    // Map the memory for CPU writing.
    data_ = mmap(nullptr, totalSize, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (data_ == MAP_FAILED) {
        qCritical() << "ShmBuffer: mmap failed";
        ::close(fd_);
        fd_ = -1;
        data_ = nullptr;
        return false;
    }

    pool_ = wl_shm_create_pool(shm, fd_, totalSize);
    buffer_ = wl_shm_pool_create_buffer(pool_, 0, width, height, stride_,
                                        WL_SHM_FORMAT_ARGB8888);

    qDebug() << "ShmBuffer allocated:" << width << "x" << height
             << "stride:" << stride_ << "size:" << totalSize << "bytes";
    return true;
}

void ShmBuffer::destroy()
{
    if (buffer_) {
        wl_buffer_destroy(buffer_);
        buffer_ = nullptr;
    }
    if (pool_) {
        wl_shm_pool_destroy(pool_);
        pool_ = nullptr;
    }
    if (data_) {
        size_t totalSize = static_cast<size_t>(stride_) * height_;
        munmap(data_, totalSize);
        data_ = nullptr;
    }
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    width_ = height_ = stride_ = 0;
}
