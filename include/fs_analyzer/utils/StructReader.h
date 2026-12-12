#pragma once

#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

#include "fs_analyzer/core/read.h"

class StructReader {
public:
    // Reads a structure from an absolute offset of the reader
    template<typename T>
    static bool read_at(T& struct_obj, Reader* reader, uint64_t offset) {
        static_assert(std::is_trivially_copyable<T>::value, "Only trivially copyable structures");
        if (!reader) return false;
        return reader->read_exact(offset, reinterpret_cast<uint8_t*>(&struct_obj), sizeof(T));
    }

    // Copies a structure from a byte buffer; fails if it does not fit
    template<typename T>
    static bool from_bytes(T& struct_obj, const uint8_t* data, size_t data_size, size_t offset = 0) {
        static_assert(std::is_trivially_copyable<T>::value, "Only trivially copyable structures");
        if (offset > data_size || data_size - offset < sizeof(T)) return false;
        std::memcpy(&struct_obj, data + offset, sizeof(T));
        return true;
    }

    template<typename T>
    static bool from_bytes(T& struct_obj, const std::vector<uint8_t>& bytes, size_t offset = 0) {
        return from_bytes(struct_obj, bytes.data(), bytes.size(), offset);
    }

    // Copies as many bytes as available and zero-fills the rest
    // (used for structures with optional trailing fields, e.g. $STANDARD_INFORMATION)
    template<typename T>
    static size_t from_bytes_flexible(T& struct_obj, const std::vector<uint8_t>& bytes) {
        static_assert(std::is_trivially_copyable<T>::value, "Only trivially copyable structures");
        std::memset(&struct_obj, 0, sizeof(T));
        size_t n = bytes.size() < sizeof(T) ? bytes.size() : sizeof(T);
        if (n) std::memcpy(&struct_obj, bytes.data(), n);
        return n;
    }

    // Little-endian helpers over raw buffers (bounds must be checked by the caller)
    static uint16_t u16(const uint8_t* p) { uint16_t v; std::memcpy(&v, p, 2); return v; }
    static uint32_t u32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
    static uint64_t u64(const uint8_t* p) { uint64_t v; std::memcpy(&v, p, 8); return v; }
    static uint64_t u48(const uint8_t* p) {
        uint64_t v = 0;
        std::memcpy(&v, p, 6);
        return v;
    }
};
