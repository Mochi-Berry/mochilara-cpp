#pragma once

#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

// SHA-256 + HMAC-SHA256 for the bridge signature.  The LaravelCpp packages ship
// no hash primitive, and the payload has to match the lane byte for byte, so
// the two small functions live here instead of reaching for an OS crypto API.
namespace Mochi::Bridge::Signature {

namespace detail {

inline std::uint32_t rotr(std::uint32_t value, int count) {
    return (value >> count) | (value << (32 - count));
}

inline std::uint32_t loadBigEndian(const unsigned char* data) {
    return (static_cast<std::uint32_t>(data[0]) << 24) | (static_cast<std::uint32_t>(data[1]) << 16) |
           (static_cast<std::uint32_t>(data[2]) << 8) | static_cast<std::uint32_t>(data[3]);
}

inline void storeBigEndian(unsigned char* out, std::uint32_t value) {
    out[0] = static_cast<unsigned char>((value >> 24) & 0xFF);
    out[1] = static_cast<unsigned char>((value >> 16) & 0xFF);
    out[2] = static_cast<unsigned char>((value >> 8) & 0xFF);
    out[3] = static_cast<unsigned char>(value & 0xFF);
}

inline void compress(std::uint32_t state[8], const unsigned char block[64]) {
    static const std::uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

    std::uint32_t w[64];
    for (int i = 0; i < 16; ++i) w[i] = loadBigEndian(block + i * 4);
    for (int i = 16; i < 64; ++i) {
        const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    std::uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    std::uint32_t e = state[4], f = state[5], g = state[6], h = state[7];

    for (int i = 0; i < 64; ++i) {
        const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        const std::uint32_t ch = (e & f) ^ ((~e) & g);
        const std::uint32_t temp1 = h + s1 + ch + k[i] + w[i];
        const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t temp2 = s0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

}  // namespace detail

inline std::string sha256Raw(const std::string& message) {
    std::uint32_t state[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                              0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};

    std::string padded = message;
    const std::uint64_t bitLength = static_cast<std::uint64_t>(message.size()) * 8u;
    padded += static_cast<char>(0x80);
    while (padded.size() % 64 != 56) padded += static_cast<char>(0x00);
    for (int i = 7; i >= 0; --i) padded += static_cast<char>((bitLength >> (i * 8)) & 0xFF);

    for (std::size_t offset = 0; offset < padded.size(); offset += 64) {
        detail::compress(state, reinterpret_cast<const unsigned char*>(padded.data() + offset));
    }

    std::string digest(32, '\0');
    for (int i = 0; i < 8; ++i) {
        detail::storeBigEndian(reinterpret_cast<unsigned char*>(&digest[i * 4]), state[i]);
    }
    return digest;
}

inline std::string hex(const std::string& raw) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(raw.size() * 2);
    for (unsigned char c : raw) {
        out += digits[(c >> 4) & 0x0F];
        out += digits[c & 0x0F];
    }
    return out;
}

inline std::string sha256Hex(const std::string& message) {
    return hex(sha256Raw(message));
}

inline std::string hmacSha256Hex(const std::string& key, const std::string& message) {
    constexpr std::size_t blockSize = 64;
    std::string block = key.size() > blockSize ? sha256Raw(key) : key;
    block.resize(blockSize, '\0');

    std::string inner(blockSize, '\0');
    std::string outer(blockSize, '\0');
    for (std::size_t i = 0; i < blockSize; ++i) {
        inner[i] = static_cast<char>(block[i] ^ 0x36);
        outer[i] = static_cast<char>(block[i] ^ 0x5c);
    }
    return hex(sha256Raw(outer + sha256Raw(inner + message)));
}

/** "<timestamp>\n<METHOD>\n<path>\n<sha256hex(body)>" — the signed bytes. */
inline std::string payload(const std::string& timestamp, const std::string& method,
                           const std::string& path, const std::string& body) {
    std::string upperMethod = method;
    for (char& c : upperMethod) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return timestamp + "\n" + upperMethod + "\n" + path + "\n" + sha256Hex(body);
}

inline std::string sign(const std::string& secret, const std::string& timestamp,
                        const std::string& method, const std::string& path,
                        const std::string& body) {
    return hmacSha256Hex(secret, payload(timestamp, method, path, body));
}

}  // namespace Mochi::Bridge::Signature
