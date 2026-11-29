#pragma once

#include <cstddef>
#include <filesystem>
#include <span>

namespace ch12 {

// RAII wrapper around one mmap'd ivshmem-plain PCI BAR2 (vendor 0x1af4,
// device 0x1110; the device the feasibility spike behind this chapter
// proved two qemu guests can both mmap and see each other's writes
// through). The discovered device's `resource2` sysfs file is opened
// O_RDWR|O_SYNC and mapped PROT_READ|PROT_WRITE, MAP_SHARED, whole-BAR.
class IvshmemDevice {
public:
    // Scans /sys/bus/pci/devices/*/ for the first device whose `vendor`
    // and `device` files read "0x1af4" and "0x1110", then opens and mmaps
    // its `resource2`. Throws std::runtime_error if no such device is
    // found, or if opening/mmapping it fails.
    IvshmemDevice();
    ~IvshmemDevice();

    IvshmemDevice(const IvshmemDevice&) = delete;
    IvshmemDevice& operator=(const IvshmemDevice&) = delete;
    IvshmemDevice(IvshmemDevice&& other) noexcept;
    IvshmemDevice& operator=(IvshmemDevice&& other) noexcept;

    // The whole mapped BAR2, read-write.
    [[nodiscard]] std::span<std::byte> bar() noexcept { return {static_cast<std::byte*>(base_), size_}; }
    [[nodiscard]] const std::filesystem::path& sysfs_path() const noexcept { return sysfs_path_; }

private:
    void unmap() noexcept;

    std::filesystem::path sysfs_path_;
    void* base_ = nullptr;
    std::size_t size_ = 0;
};

}  // namespace ch12
