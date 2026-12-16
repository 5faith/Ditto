#include "ditto/core/qr.h"

#include <qrencode.h>

#include "ditto/core/error.h"

namespace ditto::core {

QrMatrix generateQrCode(const std::string& text) {
    if (text.empty()) {
        throw DittoError("QR code requires non-empty text");
    }
    QRcode* code = QRcode_encodeString(text.c_str(), 0, QR_ECLEVEL_M, QR_MODE_8, 1);
    if (!code) {
        throw DittoError("Failed to encode QR code");
    }
    QrMatrix matrix;
    matrix.size = code->width;
    matrix.modules.resize(static_cast<size_t>(code->width) * static_cast<size_t>(code->width));
    for (int y = 0; y < code->width; ++y) {
        for (int x = 0; x < code->width; ++x) {
            matrix.modules[static_cast<size_t>(y) * static_cast<size_t>(code->width) +
                           static_cast<size_t>(x)] = (code->data[y * code->width + x] & 1) ? 1 : 0;
        }
    }
    QRcode_free(code);
    return matrix;
}

} // namespace ditto::core
