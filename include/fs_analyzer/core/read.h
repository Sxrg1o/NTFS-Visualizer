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
    int64_t currentPos;
public:
    ImageReader() : currentPos(0) {}
    bool open(const std::string& path) override {
        file.open(path, std::ios::binary | std::ios::in);
        currentPos = 0;
        return file.is_open();
    }
    void close() override {
        file.close();
        currentPos = 0;
    }
    int64_t seek(int64_t offset, bool relative) override {
        if(relative) {
            file.seekg(offset, std::ios::cur);
            if (file.fail()) return -1;
            currentPos += offset;
        } else {
            file.seekg(offset, std::ios::beg);
            if (file.fail()) return -1;
            currentPos = offset;
        }
        return currentPos;
    }
    int64_t read(uint8_t* buffer, size_t size) override {
        if (!file.is_open()) {
            std::cerr << "Stream not open" << std::endl;
            return -1;
        }
        file.read(reinterpret_cast<char*>(buffer), size);
        if (file.fail() && !file.eof()) {
            std::cerr << "Error reading file" << std::endl;
            return -1;
        }
        auto bytesRead = file.gcount();
        currentPos += bytesRead;
        return bytesRead;
    }
    int64_t tell() const override {
        return currentPos;
    }
};

#ifdef _WIN32
class PartitionReader : public Reader {
private:
    HANDLE hDevice;
    int64_t currentPos;
public:
    PartitionReader() : hDevice(INVALID_HANDLE_VALUE), currentPos(0) {}
    
    bool open(const std::string& path) override {
        hDevice = CreateFileA(
            path.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL
        );
        
        currentPos = 0;
        return hDevice != INVALID_HANDLE_VALUE;
    }
    
    void close() override {
        if (hDevice != INVALID_HANDLE_VALUE) {
            CloseHandle(hDevice);
            hDevice = INVALID_HANDLE_VALUE;
        }
        currentPos = 0;
    }
    
    int64_t seek(int64_t offset, bool relative) override {
        LARGE_INTEGER liDistanceToMove;
        LARGE_INTEGER liNewFilePointer;
        
        liDistanceToMove.QuadPart = offset;
        
        DWORD moveMethod = relative ? FILE_CURRENT : FILE_BEGIN;
        
        if (!SetFilePointerEx(hDevice, liDistanceToMove, &liNewFilePointer, moveMethod)) {
            return -1;
        }
        
        currentPos = liNewFilePointer.QuadPart;
        return currentPos;
    }
    
    int64_t read(uint8_t* buffer, size_t size) override {
        DWORD bytesRead = 0;
        
        if (!ReadFile(hDevice, buffer, static_cast<DWORD>(size), &bytesRead, NULL)) {
            return -1;
        }
        
        currentPos += bytesRead;
        return bytesRead;
    }
    
    int64_t tell() const override {
        return currentPos;
    }
};
#else
class PartitionReader : public Reader {
private:
    int fd;
    int64_t currentPos;
public:
    PartitionReader() : fd(-1), currentPos(0) {}
    bool open(const std::string& path) override {
        fd = ::open(path.c_str(), O_RDONLY);
        currentPos = 0;
        return fd != -1;
    }
    void close() override {
        if (fd != -1) {
            ::close(fd);
            fd = -1;
        }
        currentPos = 0;
    }
    int64_t seek(int64_t offset, bool relative) override {
        if (relative) {
            auto newPos = ::lseek(fd, offset, SEEK_CUR);
            if (newPos == -1) return -1;
            currentPos = newPos;
        } else {
            auto newPos = ::lseek(fd, offset, SEEK_SET);
            if (newPos == -1) return -1;
            currentPos = newPos;
        }
        return currentPos;
    }
    int64_t read(uint8_t* buffer, size_t size) override {
        auto bytesRead = ::read(fd, buffer, size);
        if (bytesRead > 0) {
            currentPos += bytesRead;
        }
        return bytesRead;
    }
    int64_t tell() const override {
        return currentPos;
    }
};
#endif

class ReaderFactory {
public:
    static std::unique_ptr<Reader> createReader(bool isPartition) {
        if (isPartition) {
            return std::make_unique<PartitionReader>();
        }
        return std::make_unique<ImageReader>();
    }
};