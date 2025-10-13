#pragma once
#include <cstdint>
#include <memory>
#include <system_error>
#include <vector>
#include <iostream>
#include <fstream>
#include <iomanip>
#include <string>

#ifdef _WIN32
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <unistd.h>
#endif

class Reader {
public:
    virtual ~Reader() = default;
    // Opens the resource and returns true if it succeeded
    virtual bool open(const std::string& path) = 0;
    // Closes the resource
    virtual void close() = 0;
    // Moves the cursor to the current position
    // Returns the new position or -1 in case of error
    virtual int64_t seek(int64_t offset, bool relative = false) = 0;
    // Reads size bytes and stores them in buffer
    // Returns the number of bytes read or -1 in case of error
    virtual int64_t read(uint8_t* buffer, size_t size) = 0;
    // Gets the current position of the cursor
    virtual int64_t tell() const = 0;
};

class ImageReader : public Reader {
private:
    std::fstream file;
    int64_t current_pos;
public:
    ImageReader() : current_pos(0) {}
    ~ImageReader() override {
        close();
    }
    bool open(const std::string& path) override {
        file.open(path, std::ios::binary | std::ios::in);
        current_pos = 0;
        return file.is_open();
    }
    void close() override {
        file.close();
        current_pos = 0;
    }
    int64_t seek(int64_t offset, bool relative) override {
        if(relative) {
            file.seekg(offset, std::ios::cur);
            if (file.fail()) return -1;
            current_pos += offset;
        } else {
            file.seekg(offset, std::ios::beg);
            if (file.fail()) return -1;
            current_pos = offset;
        }
        return current_pos;
    }
    int64_t read(uint8_t* buffer, size_t size) override {
        if (!file.is_open()) {
            std::cerr << "Stream not open" << std::endl;
            return -1;
        }
        file.clear();
        file.read(reinterpret_cast<char*>(buffer), size);
        auto bytes_read = file.gcount();
        current_pos += bytes_read;
        if (file.fail() && !file.eof()) {
            std::cerr << "Error de lectura irrecuperable en el archivo" << std::endl;
            return -1;
        }
        return bytes_read;
    }
    int64_t tell() const override {
        return current_pos;
    }
};

#ifdef _WIN32
class PartitionReader : public Reader {
private:
    HANDLE h_device;
    int64_t current_pos;
public:
    PartitionReader() : h_device(INVALID_HANDLE_VALUE), current_pos(0) {}
    ~PartitionReader() override {
        close();
    }

    bool open(const std::string& path) override {
        h_device = CreateFileA(
            path.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );

        current_pos = 0;
        return h_device != INVALID_HANDLE_VALUE;
    }

    void close() override {
        if (h_device != INVALID_HANDLE_VALUE) {
            CloseHandle(h_device);
            h_device = INVALID_HANDLE_VALUE;
        }
        current_pos = 0;
    }

    int64_t seek(int64_t offset, bool relative) override {
        LARGE_INTEGER liDistanceToMove;
        LARGE_INTEGER liNewFilePointer;

        liDistanceToMove.QuadPart = offset;

        DWORD moveMethod = relative ? FILE_CURRENT : FILE_BEGIN;

        if (!SetFilePointerEx(h_device, liDistanceToMove, &liNewFilePointer, moveMethod)) {
            return -1;
        }

        current_pos = liNewFilePointer.QuadPart;
        return current_pos;
    }

    int64_t read(uint8_t* buffer, size_t size) override {
        DWORD bytesRead = 0;

        if (!ReadFile(h_device, buffer, static_cast<DWORD>(size), &bytesRead, NULL)) {
            return -1;
        }

        current_pos += bytesRead;
        return bytesRead;
    }

    int64_t tell() const override {
        return current_pos;
    }
};
#else
class PartitionReader : public Reader {
private:
    int fd;
    int64_t current_pos;
public:
    PartitionReader() : fd(-1), current_pos(0) {}
    ~PartitionReader() override {
        close();
    }
    bool open(const std::string& path) override {
        fd = ::open(path.c_str(), O_RDONLY);
        current_pos = 0;
        return fd != -1;
    }
    void close() override {
        if (fd != -1) {
            ::close(fd);
            fd = -1;
        }
        current_pos = 0;
    }
    int64_t seek(int64_t offset, bool relative) override {
        if (relative) {
            auto new_pos = ::lseek(fd, offset, SEEK_CUR);
            if (new_pos == -1) return -1;
            current_pos = new_pos;
        } else {
            auto new_pos = ::lseek(fd, offset, SEEK_SET);
            if (new_pos == -1) return -1;
            current_pos = new_pos;
        }
        return current_pos;
    }
    int64_t read(uint8_t* buffer, size_t size) override {
        auto bytes_read = ::read(fd, buffer, size);
        if (bytes_read > 0) {
            current_pos += bytes_read;
        }
        return bytes_read;
    }
    int64_t tell() const override {
        return current_pos;
    }
};
#endif

class ReaderFactory {
public:
    static std::unique_ptr<Reader> createReader(bool is_partition) {
        if (is_partition) {
            return std::make_unique<PartitionReader>();
        }
        return std::make_unique<ImageReader>();
    }
};
