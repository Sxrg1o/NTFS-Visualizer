#pragma once

#include <type_traits>
#include <memory>
#include <iostream>
#include <cstring>

#include "../core/read.h"

class StructReader {
public:
    // Reads a structure from the current reader
    template<typename T>
    static bool read(T& struct_obj, Reader* reader) {
        static_assert(std::is_standard_layout<T>::value,
                     "Only standard-layout structures");

        if (!reader) {
            std::cerr << "Invalid Reader" << std::endl ;
            return false;
        }

        auto bytesRead = reader->read(reinterpret_cast<uint8_t*>(&struct_obj), sizeof(T));

        if (bytesRead != sizeof(T)) {
            std::cerr << "Error reading structure. Bytes read: "
                     << bytesRead << " of " << sizeof(T) << " bytes" << std::endl;
            return false;
        }

        return true;
    }

    template<typename T>
    static bool from_bytes(T& struct_obj, const std::vector<uint8_t>& bytes) {
        static_assert(std::is_standard_layout<T>::value,
                    "Only standard-layout structures");

        if (bytes.size() < sizeof(T)) {
            std::cerr << "Byte vector too small. Size: "
                << bytes.size() << " bytes, need " << sizeof(T) << std::endl;
            return false;
        }

        std::memcpy(&struct_obj, bytes.data(), sizeof(T));
        return true;
    }

    template<typename T>
    static bool from_bytes(T& struct_obj, const std::vector<uint8_t>& bytes, size_t offset) {
        static_assert(std::is_standard_layout<T>::value,
                        "Only standard-layout structures");

        if (offset + sizeof(T) > bytes.size()) {
            std::cerr << "Byte vector too small for offset. Size: "
                        << bytes.size() << " bytes, need " << sizeof(T)
                        << " at offset " << offset << std::endl;
            return false;
        }

        std::memcpy(&struct_obj, bytes.data() + offset, sizeof(T));
        return true;
    }

    template<typename T>
    static bool from_bytes_flexible(T& struct_obj, const std::vector<uint8_t>& bytes) {
        static_assert(std::is_standard_layout<T>::value,
                        "Only standard-layout structures");

        std::memset(&struct_obj, 0, sizeof(T));
        size_t bytes_to_copy = std::min(bytes.size(), sizeof(T));

        if (bytes.size() > sizeof(T)) {
            std::cerr << "Warning: Input data is larger than the struct. "
                        << "Read: " << bytes.size() << ", Struct: " << sizeof(T)
                        << ". Data will be truncated." << std::endl;
        }

        std::memcpy(&struct_obj, bytes.data(), bytes_to_copy);
        return true;
    }

};
