#pragma once

#include <cstdint>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>

// An open file or device of the operating system: HANDLE on Windows, fd elsewhere
#ifdef _WIN32
using NativeHandle = void*;
#else
using NativeHandle = int;
#endif

// Why Reader::open() failed
enum class OpenError {
    None,
    NotFound,           // The file or device does not exist
    PermissionDenied,   // Typical for raw partitions without administrator rights
    Busy,               // Locked by another program (Windows sharing violation)
    Other,
};

/*
 * Random-access, read-only byte source (disk image file or raw partition).
 *
 * All reads are positional (read_at) and serialized by an internal mutex, so a
 * single Reader can be shared between the GUI thread and worker threads.
 */
class Reader {
public:
    virtual ~Reader() = default;
    // Opens the resource and returns true if it succeeded. On failure,
    // open_error() and open_error_text() (the system's message) say why.
    virtual bool open(const std::string& path) = 0;
    // Closes the resource
    virtual void close() = 0;
    // Total size in bytes of the resource (0 if unknown)
    virtual uint64_t size() const = 0;

    // Reads up to `count` bytes starting at absolute `offset`.
    // Returns the number of bytes read (less than `count` at end of file) or -1 on error.
    int64_t read_at(uint64_t offset, uint8_t* buffer, size_t count) {
        std::lock_guard<std::mutex> lock(mutex_);
        return do_read_at(offset, buffer, count);
    }

    // Reads exactly `count` bytes; returns false on short read or error.
    bool read_exact(uint64_t offset, uint8_t* buffer, size_t count) {
        return read_at(offset, buffer, count) == static_cast<int64_t>(count);
    }

    OpenError open_error() const { return open_error_; }
    const std::string& open_error_text() const { return open_error_text_; }

protected:
    virtual int64_t do_read_at(uint64_t offset, uint8_t* buffer, size_t count) = 0;

    void set_open_error(OpenError error, std::string text) {
        open_error_ = error;
        open_error_text_ = std::move(text);
    }

private:
    std::mutex mutex_;
    OpenError open_error_ = OpenError::None;
    std::string open_error_text_;
};

// Reader for regular files and, on POSIX systems, block devices (/dev/sdXN).
class FileReader : public Reader {
public:
    FileReader() = default;
    ~FileReader() override;

    bool open(const std::string& path) override;
    void close() override;
    uint64_t size() const override { return size_; }

    // Takes ownership of a file or device that is already open for reading, e.g.
    // a partition opened with the system's authorization by another process.
    // `raw_device` (Windows only) selects sector-aligned reads, as for \\.\X: paths.
    bool adopt(NativeHandle handle, bool raw_device = false);

protected:
    int64_t do_read_at(uint64_t offset, uint8_t* buffer, size_t count) override;

private:
#ifdef _WIN32
    void* handle_ = nullptr;   // HANDLE
    bool raw_device_ = false;  // \\.\X: style paths need sector-aligned reads
#else
    int fd_ = -1;
#endif
    uint64_t size_ = 0;
};

class ReaderFactory {
public:
    // Images and partitions share the same positional reader. On Windows the
    // reader switches to sector-aligned reads when the path is a raw device.
    static std::unique_ptr<Reader> createReader(bool /*is_partition*/) {
        return std::make_unique<FileReader>();
    }
};
