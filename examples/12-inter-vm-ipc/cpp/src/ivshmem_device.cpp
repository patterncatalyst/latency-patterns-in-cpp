#include "ch12/ivshmem_device.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace ch12 {

namespace {

namespace fs = std::filesystem;

constexpr const char* ivshmem_vendor_id = "0x1af4";
constexpr const char* ivshmem_device_id = "0x1110";

std::string read_trimmed(const fs::path& path) {
    std::ifstream in(path);
    std::string value;
    std::getline(in, value);
    while (!value.empty() && (value.back() == '\n' || value.back() == '\r' || value.back() == ' ')) {
        value.pop_back();
    }
    return value;
}

fs::path find_ivshmem_device() {
    std::error_code error_code;
    for (const auto& entry : fs::directory_iterator("/sys/bus/pci/devices", error_code)) {
        if (read_trimmed(entry.path() / "vendor") == ivshmem_vendor_id &&
            read_trimmed(entry.path() / "device") == ivshmem_device_id) {
            return entry.path();
        }
    }
    throw std::runtime_error(
        "no ivshmem-plain PCI device found under /sys/bus/pci/devices (looked for vendor=" +
        std::string(ivshmem_vendor_id) + " device=" + std::string(ivshmem_device_id) +
        "); is this guest's qemu invocation missing -device ivshmem-plain?");
}

}  // namespace

IvshmemDevice::IvshmemDevice() {
    sysfs_path_ = find_ivshmem_device();
    const fs::path resource_path = sysfs_path_ / "resource2";

    const int fd = ::open(resource_path.c_str(), O_RDWR | O_SYNC);  // NOLINT(cppcoreguidelines-pro-type-vararg)
    if (fd < 0) {
        throw std::runtime_error("failed to open " + resource_path.string() + ": " + std::strerror(errno));
    }

    struct stat file_stat {};
    if (::fstat(fd, &file_stat) != 0) {
        const std::string message = "failed to stat " + resource_path.string() + ": " + std::strerror(errno);
        ::close(fd);
        throw std::runtime_error(message);
    }
    size_ = static_cast<std::size_t>(file_stat.st_size);

    void* mapped = ::mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    // The mapping stays valid after the descriptor is closed (see mmap(2)),
    // so the fd does not need its own RAII wrapper here; it never leaves
    // this constructor.
    ::close(fd);
    if (mapped == MAP_FAILED) {
        throw std::runtime_error("failed to mmap " + resource_path.string() + ": " + std::strerror(errno));
    }
    base_ = mapped;
}

IvshmemDevice::~IvshmemDevice() { unmap(); }

IvshmemDevice::IvshmemDevice(IvshmemDevice&& other) noexcept
    : sysfs_path_(std::move(other.sysfs_path_)), base_(std::exchange(other.base_, nullptr)),
      size_(std::exchange(other.size_, 0)) {}

IvshmemDevice& IvshmemDevice::operator=(IvshmemDevice&& other) noexcept {
    if (this != &other) {
        unmap();
        sysfs_path_ = std::move(other.sysfs_path_);
        base_ = std::exchange(other.base_, nullptr);
        size_ = std::exchange(other.size_, 0);
    }
    return *this;
}

void IvshmemDevice::unmap() noexcept {
    if (base_ != nullptr) {
        ::munmap(base_, size_);
        base_ = nullptr;
        size_ = 0;
    }
}

}  // namespace ch12
