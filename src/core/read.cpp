#include "fs_analyzer/core/read.h"

#include <algorithm>
#include <vector>

#ifdef _WIN32
    #include <windows.h>
    #include <winioctl.h>
#else
    #include <fcntl.h>
    #include <sys/stat.h>
    #include <unistd.h>
#endif

FileReader::~FileReader() {
    close();
}

#ifdef _WIN32

bool FileReader::open(const std::string& path) {
    close();
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    handle_ = h;
    raw_device_ = path.rfind("\\\\.\\", 0) == 0;

    LARGE_INTEGER sz;
    if (GetFileSizeEx(h, &sz)) {
        size_ = static_cast<uint64_t>(sz.QuadPart);
    } else {
        GET_LENGTH_INFORMATION info;
        DWORD ret = 0;
        if (DeviceIoControl(h, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &info, sizeof(info), &ret, nullptr)) {
            size_ = static_cast<uint64_t>(info.Length.QuadPart);
        }
    }
    return true;
}

void FileReader::close() {
    if (handle_) {
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
    size_ = 0;
}

int64_t FileReader::do_read_at(uint64_t offset, uint8_t* buffer, size_t count) {
    if (!handle_) return -1;
    HANDLE h = static_cast<HANDLE>(handle_);

    // Raw volumes only accept sector-aligned reads: read through a bounce buffer.
    const uint64_t align = raw_device_ ? 4096 : 1;
    const uint64_t start = offset - (offset % align);
    const uint64_t end_unaligned = offset + count;
    const uint64_t end = ((end_unaligned + align - 1) / align) * align;

    std::vector<uint8_t> bounce;
    uint8_t* target = buffer;
    if (align > 1) {
        bounce.resize(static_cast<size_t>(end - start));
        target = bounce.data();
    }

    LARGE_INTEGER pos;
    pos.QuadPart = static_cast<LONGLONG>(start);
    if (!SetFilePointerEx(h, pos, nullptr, FILE_BEGIN)) return -1;

    uint64_t total = 0;
    const uint64_t wanted = end - start;
    while (total < wanted) {
        DWORD chunk = static_cast<DWORD>(std::min<uint64_t>(wanted - total, 1u << 30));
        DWORD got = 0;
        if (!ReadFile(h, target + total, chunk, &got, nullptr)) return total ? static_cast<int64_t>(total) : -1;
        if (got == 0) break;
        total += got;
    }

    if (align > 1) {
        const uint64_t skip = offset - start;
        if (total <= skip) return 0;
        const uint64_t usable = std::min<uint64_t>(total - skip, count);
        std::copy_n(bounce.data() + skip, usable, buffer);
        return static_cast<int64_t>(usable);
    }
    return static_cast<int64_t>(total);
}

#else

bool FileReader::open(const std::string& path) {
    close();
    fd_ = ::open(path.c_str(), O_RDONLY);
    if (fd_ < 0) return false;

    // lseek(SEEK_END) works for both regular files and block devices
    off_t end = ::lseek(fd_, 0, SEEK_END);
    size_ = end > 0 ? static_cast<uint64_t>(end) : 0;
    return true;
}

void FileReader::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    size_ = 0;
}

int64_t FileReader::do_read_at(uint64_t offset, uint8_t* buffer, size_t count) {
    if (fd_ < 0) return -1;
    size_t total = 0;
    while (total < count) {
        ssize_t got = ::pread(fd_, buffer + total, count - total, static_cast<off_t>(offset + total));
        if (got < 0) return total ? static_cast<int64_t>(total) : -1;
        if (got == 0) break;   // EOF
        total += static_cast<size_t>(got);
    }
    return static_cast<int64_t>(total);
}

#endif
