#pragma once
#include <iostream>
#include <iomanip>
#include <string>
#include <cstdint>
#include <vector>

class HexPrinter {
public:
    static void print(const std::vector<uint8_t>& data, std::ostream& out = std::cout) {
        print_buffer(data.data(), data.size(), out);
    }

    template<typename T>
    static void print(const T& structure, std::ostream& out = std::cout) {
        const uint8_t* buffer = reinterpret_cast<const uint8_t*>(&structure);
        print_buffer(buffer, sizeof(T), out);
    }

private:
    //Prints a vector of bytes
    static void print_buffer(const uint8_t* buffer, size_t size, std::ostream& out) {

        const size_t BYTES_PER_LINE = 16;
        for (size_t i = 0; i < size; i += BYTES_PER_LINE) {
            out << std::setfill('0') << std::setw(8) << std::hex << i << " ";

            for (size_t j = 0; j < BYTES_PER_LINE; j++) {
                if (i + j < size) {
                    out << std::setw(2) << static_cast<int>(buffer[i + j]);
                } else {
                    out << "  ";
                }
                out << ' ';
            }

            out << " |";
            for (size_t j = 0; j < BYTES_PER_LINE && (i + j) < size; j++) {
                if (i + j < size) {
                    char c = static_cast<char>(buffer[i + j]);
                    out << (std::isprint(c) ? c : '.');
                } else {
                    break;
                }
            }
            out << "|\n";
        }
        out << std::dec << std::setfill(' ');
    }

};
