#pragma once
#include <cstdint>

// The factory's DES variant of the .ZTK files (scripts/bin_to_ztk.py, ZtkCipher): its bit order, PC-2 and S-box
// changes. Decrypts only; self_install.cpp reads part 1 of an update with it.
namespace openosc::ztk {
namespace table {
inline constexpr uint8_t Ip[] = {58, 50, 42, 34, 26, 18, 10, 2, 60, 52, 44, 36, 28, 20, 12, 4, 62, 54, 46, 38, 30, 22, 14, 6, 64, 56, 48, 40, 32, 24, 16, 8, 57, 49, 41, 33, 25, 17, 9, 1, 59, 51, 43, 35, 27, 19, 11, 3, 61, 53, 45, 37, 29, 21, 13, 5, 63, 55, 47, 39, 31, 23, 15, 7};
inline constexpr uint8_t Fp[] = {40, 8, 48, 16, 56, 24, 64, 32, 39, 7, 47, 15, 55, 23, 63, 31, 38, 6, 46, 14, 54, 22, 62, 30, 37, 5, 45, 13, 53, 21, 61, 29, 36, 4, 44, 12, 52, 20, 60, 28, 35, 3, 43, 11, 51, 19, 59, 27, 34, 2, 42, 10, 50, 18, 58, 26, 33, 1, 41, 9, 49, 17, 57, 25};
inline constexpr uint8_t Expansion[] = {32, 1, 2, 3, 4, 5, 4, 5, 6, 7, 8, 9, 8, 9, 10, 11, 12, 13, 12, 13, 14, 15, 16, 17, 16, 17, 18, 19, 20, 21, 20, 21, 22, 23, 24, 25, 24, 25, 26, 27, 28, 29, 28, 29, 30, 31, 32, 1};
inline constexpr uint8_t Perm[] = {16, 7, 20, 21, 29, 12, 28, 17, 1, 15, 23, 26, 5, 18, 31, 10, 2, 8, 24, 14, 32, 27, 3, 9, 19, 13, 30, 6, 22, 11, 4, 25};
inline constexpr uint8_t Pc1[] = {57, 49, 41, 33, 25, 17, 9, 1, 58, 50, 42, 34, 26, 18, 10, 2, 59, 51, 43, 35, 27, 19, 11, 3, 60, 52, 44, 36, 63, 55, 47, 39, 31, 23, 15, 7, 62, 54, 46, 38, 30, 22, 14, 6, 61, 53, 45, 37, 29, 21, 13, 5, 28, 20, 12, 4};
inline constexpr uint8_t Pc2[] = {14, 17, 11, 24, 1, 5, 3, 28, 15, 6, 21, 10, 23, 19, 12, 4, 26, 8, 16, 7, 27, 20, 13, 2, 41, 52, 31, 37, 47, 55, 30, 40, 51, 34, 33, 48, 44, 49, 39, 56, 34, 53, 46, 42, 50, 36, 29, 32};
inline constexpr uint8_t Shifts[] = {1, 1, 2, 2, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 2, 1};
// Row * 16 + column, two a byte (low nibble first); the ZTK changes and the bit order applied.
inline constexpr uint8_t Sboxes[] = {39, 139, 244, 29, 92, 54, 154, 224, 240, 46, 71, 139, 101, 211, 169, 28, 130, 23, 107, 212, 63, 233, 92, 10, 63, 65, 146, 232, 218, 124, 5, 182, 143, 113, 214, 44, 233, 180, 3, 90, 188, 226, 79, 113, 3, 88, 150, 173, 112, 222, 37, 139, 26, 99, 201, 244, 27, 133, 252, 66, 109, 62, 160, 151, 5, 121, 198, 175, 184, 227, 45, 20, 235, 144, 44, 86, 20, 122, 211, 143, 107, 146, 241, 12, 141, 52, 90, 231, 88, 11, 150, 225, 242, 199, 173, 52, 190, 199, 96, 89, 72, 161, 61, 242, 27, 173, 246, 192, 226, 52, 88, 151, 101, 9, 211, 190, 143, 124, 74, 33, 252, 96, 133, 27, 41, 218, 227, 116, 52, 130, 94, 109, 161, 252, 11, 151, 215, 52, 226, 139, 10, 95, 156, 97, 66, 216, 181, 30, 159, 163, 198, 112, 29, 227, 120, 180, 246, 144, 37, 202, 131, 245, 73, 22, 176, 44, 231, 218, 245, 66, 62, 160, 134, 123, 208, 28, 121, 175, 20, 195, 14, 82, 184, 109, 194, 52, 169, 95, 125, 232, 6, 177, 210, 116, 15, 177, 60, 233, 90, 134, 11, 237, 2, 88, 199, 58, 244, 97, 40, 189, 195, 126, 245, 22, 160, 73, 214, 27, 40, 229, 169, 240, 71, 60, 75, 33, 246, 141, 149, 124, 10, 227, 248, 27, 197, 46, 163, 214, 112, 73, 222, 130, 57, 71, 96, 181, 207, 26, 132, 231, 82, 177, 63, 9, 172, 214};
}

class Cipher {
public:
    explicit Cipher(const uint8_t (&key)[8]) {
        uint64_t v = permute(load(key), 64, table::Pc1, 56);
        uint32_t left = uint32_t(v >> 28), right = uint32_t(v & 0xFFFFFFF);
        for (unsigned i = 0; i < 16; ++i) {
            const unsigned s = table::Shifts[i];
            left = ((left << s) | (left >> (28 - s))) & 0xFFFFFFF;
            right = ((right << s) | (right >> (28 - s))) & 0xFFFFFFF;
            keys_[i] = permute((uint64_t(left) << 28) | right, 56, table::Pc2, 48);
        }
        for (unsigned box = 0; box < 8; ++box)
            for (unsigned value = 0; value < 64; ++value) {
                const unsigned index = (((value >> 4) & 2) | (value & 1)) * 16 + ((value >> 1) & 15);
                const unsigned result = (table::Sboxes[box * 32 + index / 2] >> (index & 1) * 4) & 15;
                sp_[box][value] = uint32_t(permute(uint64_t(result) << (28 - box * 4), 32, table::Perm, 32));
            }
    }
    void decrypt(const uint8_t *in, uint8_t *out) const {
        const uint64_t v = permute(load(in), 64, table::Ip, 64);
        uint32_t left = uint32_t(v), right = uint32_t(v >> 32); // Swapped: decryption.
        for (unsigned k = 16; k--;) {
            const uint64_t mixed = permute(right, 32, table::Expansion, 48) ^ keys_[k];
            uint32_t f = 0;
            for (unsigned box = 0; box < 8; ++box) f ^= sp_[box][(mixed >> (42 - box * 6)) & 63];
            const uint32_t next = left ^ f;
            left = right; right = next;
        }
        const uint64_t result = permute((uint64_t(right) << 32) | left, 64, table::Fp, 64);
        for (unsigned i = 0; i < 8; ++i) out[i] = reverse(uint8_t(result >> (56 - 8 * i)));
    }
private:
    static uint8_t reverse(uint8_t b) {
        b = uint8_t((b >> 4) | (b << 4));
        b = uint8_t(((b & 0xCC) >> 2) | ((b & 0x33) << 2));
        return uint8_t(((b & 0xAA) >> 1) | ((b & 0x55) << 1));
    }
    [[gnu::noinline]] static uint64_t load(const uint8_t *b) {
        uint64_t v = 0;
        for (unsigned i = 0; i < 8; ++i) v = (v << 8) | reverse(b[i]);
        return v;
    }
    [[gnu::noinline]] static uint64_t permute(uint64_t value, unsigned width, const uint8_t *positions, unsigned count) {
        uint64_t out = 0;
        for (unsigned i = 0; i < count; ++i) out = (out << 1) | ((value >> (width - positions[i])) & 1);
        return out;
    }
    uint64_t keys_[16];
    uint32_t sp_[8][64];
};
} // namespace openosc::ztk
