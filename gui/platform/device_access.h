#pragma once

#include <memory>
#include <string>

#include "fs_analyzer/core/read.h"

/*
 * Reading a partition needs administrator rights. Instead of running the whole
 * application elevated, only the opening of the device is authorized by the
 * system, and the application receives it already open, read-only:
 *
 *   Linux    UDisks2 (Block.OpenDevice), which asks polkit: the desktop shows its
 *            password dialog. No helper runs as root.
 *   Windows  The application relaunches itself elevated (UAC prompt) as a short
 *            helper that opens the volume, duplicates the handle into this
 *            process and exits.
 */
namespace platform {

// A device opened with the system's authorization. Kept while the device is
// shown, so that File > Refresh doesn't ask again.
class DeviceGrant {
public:
    DeviceGrant(std::string path, NativeHandle handle, bool raw_device);
    ~DeviceGrant();
    DeviceGrant(const DeviceGrant&) = delete;
    DeviceGrant& operator=(const DeviceGrant&) = delete;

    const std::string& path() const { return path_; }
    bool raw_device() const { return raw_device_; }
    // A new handle to the device, owned by the caller (FileReader::adopt)
    NativeHandle duplicate() const;

private:
    std::string path_;
    NativeHandle handle_;
    bool raw_device_;
};

enum class GrantStatus {
    Granted,
    Cancelled,     // The user dismissed the prompt
    Unavailable,   // No way to ask on this system (no UDisks2, no D-Bus...)
    Failed,        // Asked, but the device could not be opened
};

struct GrantResult {
    GrantStatus status = GrantStatus::Unavailable;
    std::shared_ptr<DeviceGrant> grant;
    std::string message;   // Details when not granted
};

// Asks the system for read access to the device at `path` and blocks until the
// user answers (call it from a worker thread). `parent_window` is the window the
// Windows UAC prompt belongs to (may be null).
GrantResult request_device_access(const std::string& path, void* parent_window);

// Windows: when this process is the elevated helper (see above), does its job,
// sets `exit_code` and returns true; the caller must then exit with that code.
// Elsewhere it always returns false.
bool run_elevated_helper(int* exit_code);

} // namespace platform
