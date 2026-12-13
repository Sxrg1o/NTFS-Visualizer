#include "platform/device_access.h"

#include <utility>

#ifdef _WIN32
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <unistd.h>
#endif

namespace platform {

DeviceGrant::DeviceGrant(std::string path, NativeHandle handle, bool raw_device)
    : path_(std::move(path)), handle_(handle), raw_device_(raw_device) {}

#ifdef _WIN32

DeviceGrant::~DeviceGrant() {
    if (handle_ && handle_ != INVALID_HANDLE_VALUE) CloseHandle(static_cast<HANDLE>(handle_));
}

NativeHandle DeviceGrant::duplicate() const {
    HANDLE copy = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), static_cast<HANDLE>(handle_), GetCurrentProcess(), &copy,
                         0, FALSE, DUPLICATE_SAME_ACCESS)) {
        return nullptr;
    }
    return copy;
}

#else

DeviceGrant::~DeviceGrant() {
    if (handle_ >= 0) ::close(handle_);
}

NativeHandle DeviceGrant::duplicate() const {
    return ::fcntl(handle_, F_DUPFD_CLOEXEC, 0);
}

bool run_elevated_helper(int* /*exit_code*/) {
    return false;
}

#endif

} // namespace platform
