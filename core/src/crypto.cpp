#include "ditto/core/crypto.h"

#include <chrono>
#include <cstring>
#include <iomanip>
#include <random>
#include <sstream>

#include "ditto/core/error.h"
#include "rijndael.h"
#include "sha2.h"

namespace ditto::core {
namespace {

constexpr uint32_t kTdSig1 = 0x139C5AFE;
constexpr uint32_t kTdSig2 = 0xBF3562DA;
constexpr uint32_t kKeyEncRounds = 100000;

#pragma pack(push, 1)
struct TdHeader {
    uint8_t headerHash[32];
    uint32_t sig1;
    uint32_t sig2;
    uint8_t masterSeed[16];
    uint8_t iv[16];
    uint8_t contentsHash[32];
    uint8_t masterSeed2[32];
    uint32_t keyEncRounds;
};
#pragma pack(pop)

void fillRandom(uint8_t* buffer, size_t size) {
    std::random_device rd;
    std::seed_seq seed{
        rd(), rd(), rd(), rd(),
        static_cast<unsigned>(std::chrono::high_resolution_clock::now().time_since_epoch().count())};
    std::mt19937_64 gen(seed);
    for (size_t i = 0; i < size; ++i) {
        buffer[i] = static_cast<uint8_t>(gen() & 0xFF);
    }
}

void sha256Of(const uint8_t* data, size_t len, uint8_t out[32]) {
    sha256_ctx ctx;
    sha256_begin(&ctx);
    sha256_hash(data, static_cast<unsigned long>(len), &ctx);
    sha256_end(out, &ctx);
}

bool transformMasterKey(const uint8_t* masterKey, const uint8_t* seed, uint32_t rounds,
                        uint8_t out[32]) {
    Rijndael rijndael;
    uint8_t keyCopy[32];
    std::memcpy(keyCopy, masterKey, 32);

    if (rijndael.init(Rijndael::ECB, Rijndael::Encrypt, seed, Rijndael::Key32Bytes, nullptr) !=
        RIJNDAEL_SUCCESS) {
        return false;
    }
    for (uint32_t i = 0; i < rounds; ++i) {
        rijndael.blockEncrypt(keyCopy, 256, keyCopy);
    }

    // Self-test equivalent to the legacy implementation.
    uint8_t testKey[32];
    uint8_t testBlock[16];
    const uint8_t reference[16] = {0x8e, 0xa2, 0xb7, 0xca, 0x51, 0x67, 0x45, 0xbf,
                                   0xea, 0xfc, 0x49, 0x90, 0x4b, 0x49, 0x60, 0x89};
    for (uint8_t i = 0; i < 32; ++i) testKey[i] = i;
    for (uint8_t i = 0; i < 16; ++i) testBlock[i] = static_cast<uint8_t>((i << 4) | i);
    if (rijndael.init(Rijndael::ECB, Rijndael::Encrypt, testKey, Rijndael::Key32Bytes, nullptr) !=
        RIJNDAEL_SUCCESS) {
        return false;
    }
    if (rijndael.blockEncrypt(testBlock, 128, testBlock) != 128) {
        return false;
    }
    if (std::memcmp(testBlock, reference, 16) != 0) {
        return false;
    }

    sha256Of(keyCopy, 32, out);
    return true;
}

void deriveFinalKey(const TdHeader& header, const uint8_t masterKey[32], uint8_t out[32]) {
    uint8_t transformed[32];
    if (!transformMasterKey(masterKey, header.masterSeed2, header.keyEncRounds, transformed)) {
        throw DittoError("Crypto: failed to transform master key");
    }
    sha256_ctx ctx;
    sha256_begin(&ctx);
    sha256_hash(header.masterSeed, 16, &ctx);
    sha256_hash(transformed, 32, &ctx);
    sha256_end(out, &ctx);
}

std::string toHex(const uint8_t* data, size_t len) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out.push_back(digits[(data[i] >> 4) & 0x0F]);
        out.push_back(digits[data[i] & 0x0F]);
    }
    return out;
}

} // namespace

std::vector<uint8_t> Crypto::encrypt(const std::vector<uint8_t>& plain,
                                     const std::string& password) {
    if (plain.empty()) {
        throw DittoError("Crypto: input is empty");
    }
    if (password.empty()) {
        throw DittoError("Crypto: password is empty");
    }

    TdHeader header;
    std::memset(&header, 0, sizeof(header));
    header.sig1 = kTdSig1;
    header.sig2 = kTdSig2;
    header.keyEncRounds = kKeyEncRounds;
    fillRandom(header.masterSeed, sizeof(header.masterSeed));
    fillRandom(header.iv, sizeof(header.iv));
    fillRandom(header.masterSeed2, sizeof(header.masterSeed2));

    uint8_t masterKey[32];
    sha256Of(reinterpret_cast<const uint8_t*>(password.data()), password.size(), masterKey);

    uint8_t finalKey[32];
    deriveFinalKey(header, masterKey, finalKey);

    sha256Of(plain.data(), plain.size(), header.contentsHash);
    sha256Of(reinterpret_cast<const uint8_t*>(&header) + 32, sizeof(TdHeader) - 32,
             header.headerHash);

    size_t paddedSize = ((plain.size() / 16) + 1) * 16;
    std::vector<uint8_t> output(sizeof(TdHeader) + paddedSize, 0);
    std::memcpy(output.data(), &header, sizeof(TdHeader));

    Rijndael aes;
    if (aes.init(Rijndael::CBC, Rijndael::Encrypt, finalKey, Rijndael::Key32Bytes, header.iv) !=
        RIJNDAEL_SUCCESS) {
        throw DittoError("Crypto: failed to initialize AES");
    }
    int encryptedSize = aes.padEncrypt(const_cast<uint8_t*>(plain.data()),
                                       static_cast<int>(plain.size()),
                                       output.data() + sizeof(TdHeader));
    if (encryptedSize < 0) {
        throw DittoError("Crypto: encryption failed");
    }
    output.resize(sizeof(TdHeader) + static_cast<size_t>(encryptedSize));
    return output;
}

std::vector<uint8_t> Crypto::decrypt(const std::vector<uint8_t>& cipher,
                                     const std::string& password) {
    if (cipher.size() < sizeof(TdHeader)) {
        throw DittoError("Crypto: ciphertext too short");
    }
    if (password.empty()) {
        throw DittoError("Crypto: password is empty");
    }

    TdHeader header;
    std::memcpy(&header, cipher.data(), sizeof(TdHeader));

    uint8_t headerCheck[32];
    sha256Of(reinterpret_cast<const uint8_t*>(&header) + 32, sizeof(TdHeader) - 32, headerCheck);
    if (std::memcmp(headerCheck, header.headerHash, 32) != 0) {
        throw DittoError("Crypto: header integrity check failed");
    }
    if (header.sig1 != kTdSig1 || header.sig2 != kTdSig2) {
        throw DittoError("Crypto: invalid signature");
    }

    uint8_t masterKey[32];
    sha256Of(reinterpret_cast<const uint8_t*>(password.data()), password.size(), masterKey);
    uint8_t finalKey[32];
    deriveFinalKey(header, masterKey, finalKey);

    size_t encryptedSize = cipher.size() - sizeof(TdHeader);
    if (encryptedSize == 0 || encryptedSize % 16 != 0) {
        throw DittoError("Crypto: invalid ciphertext length");
    }
    std::vector<uint8_t> plain(encryptedSize, 0);
    Rijndael aes;
    if (aes.init(Rijndael::CBC, Rijndael::Decrypt, finalKey, Rijndael::Key32Bytes, header.iv) !=
        RIJNDAEL_SUCCESS) {
        throw DittoError("Crypto: failed to initialize AES");
    }
    int plainSize = aes.padDecrypt(const_cast<uint8_t*>(cipher.data() + sizeof(TdHeader)),
                                   static_cast<int>(encryptedSize), plain.data());
    if (plainSize < 0) {
        throw DittoError("Crypto: decryption failed");
    }
    plain.resize(static_cast<size_t>(plainSize));

    uint8_t contentsHash[32];
    sha256Of(plain.data(), plain.size(), contentsHash);
    if (std::memcmp(contentsHash, header.contentsHash, 32) != 0) {
        throw DittoError("Crypto: content integrity check failed");
    }
    return plain;
}

std::vector<uint8_t> Crypto::sha256(const std::vector<uint8_t>& data) {
    std::vector<uint8_t> out(32);
    sha256Of(data.data(), data.size(), out.data());
    return out;
}

std::string Crypto::sha256Hex(const std::vector<uint8_t>& data) {
    auto hash = sha256(data);
    return toHex(hash.data(), hash.size());
}

std::string Crypto::sha256Hex(const std::string& text) {
    std::vector<uint8_t> bytes(text.begin(), text.end());
    return sha256Hex(bytes);
}

std::string Crypto::randomHex(size_t byteCount) {
    std::vector<uint8_t> bytes(byteCount);
    fillRandom(bytes.data(), bytes.size());
    return toHex(bytes.data(), bytes.size());
}

} // namespace ditto::core
