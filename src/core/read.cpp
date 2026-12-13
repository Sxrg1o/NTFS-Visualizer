#include "fs_analyzer/core/read.h"

#include <algorithm>
#include <vector>

#ifdef _WIN32
    #include <windows.h>
    #include <winioctl.h>
#else
    #include <cerrno>
    #include <cstring>
    #include <fcntl.h>
    #include <sys/stat.h>
    #include <unistd.h>
#endif

FileReader::~FileReader() {
    close();
}

#ifdef _WIN32

namespace {

// The system's description of a Win32 error code
std::string win32_message(DWORD code) {
    char* buffer = nullptr;
    const DWORD length = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, reinterpret_cast<char*>(&buffer), 0, nullptr);
    std::string text = length ? std::string(buffer, length) : "error " + std::to_string(code);
    if (buffer) LocalFree(buffer);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == '.')) text.pop_back();
    return text;
}

// Paths come as UTF-8 (from Qt). If the bytes aren't valid UTF-8 (a command line
// argument in the ANSI code page), they are passed to the ANSI API unchanged.
HANDLE open_for_reading(const std::string& path) {
    const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE;
    const int wide_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, nullptr, 0);
    if (wide_length > 0) {
        std::wstring wide(static_cast<size_t>(wide_length), L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, wide.data(), wide_length);
        return CreateFileW(wide.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    return CreateFileA(path.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
}

} // namespace

bool FileReader::open(const std::string& path) {
    close();
    set_open_error(OpenError::None, "");
    HANDLE h = open_for_reading(path);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        OpenError error = OpenError::Other;
        switch (code) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_INVALID_DRIVE:
            error = OpenError::NotFound;
            break;
        case ERROR_ACCESS_DENIED:
            error = OpenError::PermissionDenied;
            break;
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
            error = OpenError::Busy;
            break;
        default:
            break;
        }
        set_open_error(error, win32_message(code));
        return false;
    }
    return adopt(h, path.rfind("\\\\.\\", 0) == 0);
}

bool FileReader::adopt(NativeHandle handle, bool raw_device) {
    close();
    set_open_error(OpenError::None, "");
    if (!handle || handle == INVALID_HANDLE_VALUE) {
        set_open_error(OpenError::Other, "invalid handle");
        return false;
    }
    HANDLE h = static_cast<HANDLE>(handle);
    handle_ = h;
    raw_device_ = raw_device;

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

    // Positional reads (offset in OVERLAPPED, still synchronous): they don't move
    // the shared file pointer, so duplicated handles can be read independently.
    uint64_t total = 0;
    const uint64_t wanted = end - start;
    while (total < wanted) {
        const uint64_t position = start + total;
        OVERLAPPED at = {};
        at.Offset = static_cast<DWORD>(position & 0xFFFFFFFFu);
        at.OffsetHigh = static_cast<DWORD>(position >> 32);
        DWORD chunk = static_cast<DWORD>(std::min<uint64_t>(wanted - total, 1u << 30));
        DWORD got = 0;
        if (!ReadFile(h, target + total, chunk, &got, &at)) {
            if (GetLastError() == ERROR_HANDLE_EOF) break;
            return total ? static_cast<int64_t>(total) : -1;
        }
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
    set_open_error(OpenError::None, "");
    fd_ = ::open(path.c_str(), O_RDONLY);
    if (fd_ < 0) {
        const int code = errno;
        OpenError error = OpenError::Other;
        if (code == ENOENT || code == ENXIO || code == ENODEV) error = OpenError::NotFound;
        else if (code == EACCES || code == EPERM) error = OpenError::PermissionDenied;
        else if (code == EBUSY) error = OpenError::Busy;
        set_open_error(error, std::strerror(code));
        return false;
    }
    const int fd = fd_;
    fd_ = -1;
    return adopt(fd);
}

bool FileReader::adopt(NativeHandle handle, bool /*raw_device*/) {
    close();
    set_open_error(OpenError::None, "");
    if (handle < 0) {
        set_open_error(OpenError::Other, "invalid file descriptor");
        return false;
    }
    fd_ = handle;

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
