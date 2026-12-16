#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ditto::core {

struct QrMatrix {
    int size = 0;
    std::vector<uint8_t> modules; // row-major, 1 = dark

    bool at(int x, int y) const {
        if (size <= 0 || x < 0 || y < 0 || x >= size || y >= size) return false;
        return modules[static_cast<size_t>(y) * static_cast<size_t>(size) +
                       static_cast<size_t>(x)] != 0;
    }
};

// Encodes UTF-8 text into a QR Code matrix (error correction level M).
QrMatrix generateQrCode(const std::string& text);

} // namespace ditto::core
