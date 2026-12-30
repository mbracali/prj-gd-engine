// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "data/mogg.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "data/aes128.h"

namespace {

// The version 11 key: 16 bytes in the executable's .data at RB 0x828B9AB4,
// handed to the cipher set-up by the mogg header reader (RB 0x827E02A8) [C].
// DECISIONS.md D3: kept here as a constant (the executable on the disc is
// itself encrypted); OPEN_QUESTIONS.md asks the owner.
constexpr uint8_t kMoggKey[16] = {0x37, 0xB2, 0xE2, 0xB9, 0x1C, 0x74, 0xFA, 0x9E,
                                  0x38, 0x81, 0x08, 0xEA, 0x36, 0x23, 0xDB, 0xE4};

}  // namespace

MoggHeader parseMoggHeader(const uint8_t* data, size_t size, bool checkOgg) {
    ByteReader r(data, size);
    if (size < 20) throw std::runtime_error("too short for a mogg header");
    MoggHeader h;
    h.version = r.u32le();
    h.oggOffset = r.u32le();
    r.u32le();  // map version (14)
    r.u32le();  // map interval (20000)
    h.mapEntries = r.u32le();
    if (h.version != 10 && h.version != 11 && h.version != 12)
        throw std::runtime_error("mogg version " + std::to_string(h.version) + ": not a mogg this game reads");
    // Version 12 (every RB2 song mogg, 84 of 84) [C data: all 84 headers]:
    // 72 bytes after the map, not 16 (the 16-byte counter, then two u64,
    // a 32-byte block and a u64 0..10).
    const uint64_t extra = h.version == 11 ? 16 : h.version == 12 ? 72 : 0;
    if (uint64_t(20) + 8 * uint64_t(h.mapEntries) + extra != h.oggOffset)
        throw std::runtime_error("mogg map size does not match its Ogg offset");
    if (checkOgg && h.version == 10 && size >= uint64_t(h.oggOffset) + 4 && std::memcmp(data + h.oggOffset, "OggS", 4) != 0)
        throw std::runtime_error("no Ogg stream at the mogg's Ogg offset");
    return h;
}

uint64_t moggMapLengthSamples(const uint8_t* data, size_t size) {
    if (size < 20) return 0;
    ByteReader r(data, size);
    r.u32le(), r.u32le(), r.u32le();
    const uint32_t interval = r.u32le(), entries = r.u32le();
    return uint64_t(interval) * entries;
}

namespace {

// ---- AES-128 inverse cipher (FIPS-197), for the version 12 key mask: one
// ECB block (docs/spec/gd08_mogg_v12.md step 4). data/aes128.h has the
// forward cipher only.
uint8_t xt(uint8_t a) { return uint8_t((a << 1) ^ ((a & 0x80) ? 0x1B : 0)); }
uint8_t gm(uint8_t a, uint8_t b) {
    uint8_t p = 0;
    for (; b; b >>= 1, a = xt(a))
        if (b & 1) p ^= a;
    return p;
}
struct Boxes {
    uint8_t s[256], inv[256];
    Boxes() {
        for (int x = 0; x < 256; ++x) {
            uint8_t v = 0;
            for (int y = 1; y < 256 && x; ++y)
                if (gm(uint8_t(x), uint8_t(y)) == 1) { v = uint8_t(y); break; }
            uint8_t b = v, r = v;
            for (int i = 0; i < 4; ++i) { b = uint8_t((b << 1) | (b >> 7)); r ^= b; }
            s[x] = uint8_t(r ^ 0x63);
        }
        for (int x = 0; x < 256; ++x) inv[s[x]] = uint8_t(x);
    }
};
const Boxes& boxes() { static const Boxes b; return b; }

void aesDecryptBlock(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
    const Boxes& bx = boxes();
    uint8_t rk[176];
    std::memcpy(rk, key, 16);
    uint8_t rcon = 1;
    for (int i = 16; i < 176; i += 4) {
        uint8_t t[4] = {rk[i - 4], rk[i - 3], rk[i - 2], rk[i - 1]};
        if (i % 16 == 0) {
            const uint8_t f = t[0];
            t[0] = uint8_t(bx.s[t[1]] ^ rcon), t[1] = bx.s[t[2]], t[2] = bx.s[t[3]], t[3] = bx.s[f];
            rcon = xt(rcon);
        }
        for (int k = 0; k < 4; ++k) rk[i + k] = uint8_t(rk[i - 16 + k] ^ t[k]);
    }
    uint8_t st[16];
    for (int k = 0; k < 16; ++k) st[k] = uint8_t(in[k] ^ rk[160 + k]);
    for (int round = 9; round >= 0; --round) {
        uint8_t t[16];  // InvShiftRows + InvSubBytes (column-major state)
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) t[4 * ((c + r) % 4) + r] = bx.inv[st[4 * c + r]];
        for (int k = 0; k < 16; ++k) st[k] = uint8_t(t[k] ^ rk[16 * round + k]);
        if (round == 0) break;
        for (int c = 0; c < 4; ++c) {  // InvMixColumns
            const uint8_t a0 = st[4 * c], a1 = st[4 * c + 1], a2 = st[4 * c + 2], a3 = st[4 * c + 3];
            st[4 * c] = uint8_t(gm(a0, 14) ^ gm(a1, 11) ^ gm(a2, 13) ^ gm(a3, 9));
            st[4 * c + 1] = uint8_t(gm(a0, 9) ^ gm(a1, 14) ^ gm(a2, 11) ^ gm(a3, 13));
            st[4 * c + 2] = uint8_t(gm(a0, 13) ^ gm(a1, 9) ^ gm(a2, 14) ^ gm(a3, 11));
            st[4 * c + 3] = uint8_t(gm(a0, 11) ^ gm(a1, 13) ^ gm(a2, 9) ^ gm(a3, 14));
        }
    }
    std::memcpy(out, st, 16);
}

// ---- version 12 key (docs/spec/gd08_mogg_v12.md) ----
uint32_t lcg(uint32_t s) { return s * 0x19660Du + 0x3C6EF35Fu; }

// The hidden-key table, decoded (spec step 2, "Decoded table"): 16 B each,
// by index 0..11. A song uses entry (n mod 6) + 6 with step 4's AES key
// mask; entries 0..5 only feed the alt-mask cross-check.
const uint8_t kHidden[12][16] = {
    {0x37, 0xb2, 0xe2, 0xb9, 0x1c, 0x74, 0xfa, 0x9e, 0x38, 0x81, 0x08, 0xea, 0x36, 0x23, 0xdb, 0xe4},  // k[0],
    {0x34, 0xe9, 0xa8, 0xee, 0x9e, 0x12, 0xee, 0xae, 0x98, 0x7f, 0x6a, 0x84, 0x97, 0x79, 0x80, 0xdb},  // k[1],
    {0x60, 0x03, 0x8e, 0xcf, 0xbd, 0x31, 0xce, 0xeb, 0x5e, 0x68, 0x0f, 0x99, 0x5e, 0x8b, 0xa5, 0x8d},  // k[2],
    {0x75, 0x2f, 0x58, 0xd1, 0x83, 0x18, 0xd5, 0xd1, 0x10, 0x5c, 0x95, 0x97, 0x64, 0x24, 0x42, 0x1b},  // k[3],
    {0x4a, 0x5a, 0x4d, 0x5d, 0xee, 0xb4, 0x7c, 0x28, 0x11, 0x21, 0x14, 0xe1, 0x68, 0x1c, 0x37, 0xbe},  // k[4],
    {0xf4, 0x8e, 0x1a, 0x59, 0x1f, 0xf0, 0x0d, 0xd7, 0x25, 0x0e, 0xc9, 0x96, 0x54, 0xe0, 0x1b, 0xb2},  // k[5],
    {0xf4, 0xb0, 0x74, 0x1a, 0x99, 0x83, 0x3c, 0x0e, 0x29, 0x36, 0x0c, 0x2f, 0xa0, 0xf1, 0xea, 0x13},  // k[6],
    {0xdf, 0x60, 0x0c, 0xcc, 0x86, 0x92, 0x4f, 0x59, 0x91, 0xce, 0x09, 0x40, 0x94, 0x40, 0x46, 0x58},  // k[7],
    {0x78, 0x43, 0xa6, 0x1c, 0x73, 0x97, 0x19, 0xf8, 0x63, 0x56, 0x05, 0x34, 0x24, 0x49, 0xe4, 0xe2},  // k[8],
    {0xa4, 0x22, 0x2a, 0x5c, 0x8c, 0xb3, 0xb9, 0xaa, 0xfd, 0x01, 0x13, 0x73, 0x6b, 0x4f, 0xa1, 0x38},  // k[9],
    {0x11, 0x00, 0x45, 0x8a, 0x20, 0x90, 0xd9, 0x88, 0x4f, 0xe0, 0x8e, 0x6c, 0x24, 0xd4, 0xa8, 0x6f},  // k[10],
    {0xca, 0xc0, 0x8c, 0x4c, 0x04, 0x55, 0x2e, 0x4d, 0x2e, 0x3b, 0xab, 0x4c, 0xa9, 0x8f, 0x8a, 0xf9},  // k[11]
};
constexpr uint8_t kMaskKey[16] = {0x01, 0x22, 0x00, 0x38, 0xD2, 0x01, 0x78, 0x8B,
                                  0xDD, 0xCD, 0xD0, 0xF0, 0xFE, 0x3E, 0x24, 0x7F};

uint8_t rr(unsigned v, unsigned s) { return uint8_t(((v & 0xFF) * 257u) >> s); }
uint8_t ror8(unsigned v, unsigned s) { return rr(v, s); }
unsigned z(unsigned v) { return (v & 0xFF) == 0 ? 1u : 0u; }

uint8_t grindOp(int k, unsigned a, unsigned f) {
    switch (k) {
        case 0: return uint8_t(a ^ f);
        case 1: return uint8_t(f + a);
        case 2: return rr(f, a & 7);
        case 3: return rr(f, z(a));
        case 4: return uint8_t((257u * z(f)) >> z(a));
        case 5: return rr(~f, a & 7);
        case 6: return uint8_t(a ^ z(f));
        case 7: return uint8_t(z(f) + a);
        case 8: return uint8_t(uint8_t(f + a) ^ a);
        case 9: return uint8_t((f ^ a) + a);
        case 10: return uint8_t(rr(f, z(a)) ^ a);
        case 11: return uint8_t(rr(f, a & 7) ^ a);
        case 12: return uint8_t(rr(f, a & 7) + a);
        case 13: return uint8_t(rr(f, z(a)) + a);
        case 28: return uint8_t(uint8_t(ror8(f, 5) + a) ^ a);
        case 29: return uint8_t(uint8_t(ror8(f, 3) + a) ^ a);
        case 30: return uint8_t((ror8(f, 3) ^ a) + a);
        case 31: return uint8_t((ror8(f, 5) ^ a) + a);
        default:
            if (k <= 20) return uint8_t(ror8(f, unsigned(k - 13)) + a);  // 14..20: ror 1..7, + a
            return uint8_t(ror8(f, unsigned(k - 20)) ^ a);               // 21..27: ror 1..7, ^ a
    }
}

struct Picker {
    uint32_t s;
    bool used[32] = {};
    explicit Picker(uint32_t seed) : s(seed) {}
    int next() {
        for (;;) {
            s = lcg(s);
            const int v = int((s >> 2) & 31);
            if (!used[v]) { used[v] = true; return v; }
        }
    }
};

void grind(uint8_t key[16], uint32_t A, uint32_t B) {
    uint8_t T[256];
    for (uint32_t i = 0, s = A; i < 256; ++i, s = lcg(s)) T[i] = uint8_t((s >> 3) & 31);
    int opOfName[32];
    Picker names(0xD5);
    for (int k = 0; k < 32; ++k) opOfName[names.next()] = k;
    int opOfCase[32];
    Picker cases(B);
    for (int c = 0; c < 32; ++c) opOfCase[c] = opOfName[cases.next()];
    for (int i = 0; i < 16; ++i) {
        unsigned f = key[i];
        for (int ix = 0; ix < 16; ix += 2) f = grindOp(opOfCase[T[key[ix]]], key[ix + 1], f);
        key[i] = uint8_t(f);
    }
}

uint32_t lo32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

uint32_t hmx(uint32_t v, int m) {
    uint32_t t = lcg(v ^ (m == 2 ? 0x36363636u : 0x5C5C5C5Cu));
    return m == 1 ? lcg(t) : t;
}

// Counter mode as the game runs it [C data: every song decodes to its last
// Ogg page]: keystream block i = AES(nonce + i), the 128-bit counter added
// to little-endian (its first byte is the lowest).
void ctrDecrypt(const uint8_t key[16], const uint8_t* nonce, uint8_t* data, size_t start, size_t size) {
    const Aes128 aes(key);
    // Blocks [from, to) of the stream: block i's counter is the nonce + i,
    // so the stream splits into ranges deciphered side by side (GD08-073: a
    // song's mogg took 100..240 ms on one thread, at every preview).
    auto run = [&](size_t from, size_t to) {
        uint8_t counter[16];
        std::memcpy(counter, nonce, 16);
        uint64_t add = from;  // the 128-bit little-endian nonce + from
        unsigned carry = 0;
        for (int k = 0; k < 16; ++k) {
            const unsigned sum = unsigned(counter[k]) + unsigned(add & 0xFF) + carry;
            counter[k] = uint8_t(sum);
            carry = sum >> 8;
            add >>= 8;
        }
        uint8_t ks[16];
        for (size_t b = from; b < to; ++b) {
            const size_t pos = start + b * 16;
            aes.encryptBlock(counter, ks);
            const size_t n = size - pos < 16 ? size - pos : 16;
            for (size_t k = 0; k < n; ++k) data[pos + k] ^= ks[k];
            for (int k = 0; k < 16; ++k)
                if (++counter[k] != 0) break;
        }
    };
    const size_t blocks = (size - start + 15) / 16;
    const size_t workers = blocks < 65536 ? 1 : std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
    std::vector<std::thread> pool;
    const size_t per = (blocks + workers - 1) / workers;
    for (size_t w = 1; w < workers; ++w) pool.emplace_back(run, std::min(blocks, w * per), std::min(blocks, (w + 1) * per));
    run(0, std::min(blocks, per));
    for (std::thread& t : pool) t.join();
}

}  // namespace

bool moggV12Key(const uint8_t* data, size_t size, uint8_t key[16]) {
    MoggHeader h = parseMoggHeader(data, size, false);
    if (h.version != 12 || size < h.oggOffset) return false;
    const uint8_t* x = data + h.oggOffset - 72;  // nonce, A, B, alt mask, mask block, n
    const uint32_t A = lo32(x + 16), B = lo32(x + 24), n = lo32(x + 64);
    std::memcpy(key, kHidden[n % 6 + 6], 16);
    uint8_t mask[16];
    aesDecryptBlock(kMaskKey, x + 48, mask);
    grind(key, A, B);
    for (int k = 0; k < 16; ++k) key[k] ^= mask[k];
    return true;
}

bool moggPlayable(const uint8_t* data, size_t size) {
    if (parseMoggHeader(data, size, false).version != 12) return true;
    uint8_t key[16];
    return moggV12Key(data, size, key);
}

void decryptMogg(uint8_t* data, size_t size) {
    MoggHeader h = parseMoggHeader(data, size, false);
    if (h.version != 11 && h.version != 12) return;
    if (size < h.oggOffset) throw std::runtime_error("mogg header longer than the bytes read");
    uint8_t key[16];
    if (h.version == 11) std::memcpy(key, kMoggKey, 16);
    else if (!moggV12Key(data, size, key)) throw MoggCipherUnknown();
    ctrDecrypt(key, data + h.oggOffset - (h.version == 11 ? 16 : 72), data, h.oggOffset, size);
    uint8_t* o = data + h.oggOffset;
    if (h.version == 12 && size >= uint64_t(h.oggOffset) + 24 && std::memcmp(o, "HMXA", 4) == 0) {
        // Step 5: "HMXA" back to "OggS", bytes 12..15 and 20..23 unmasked.
        const uint8_t* x = data + h.oggOffset - 72;
        const uint32_t ha = hmx(lo32(x + 16), 1), hb = hmx(lo32(x + 24), 2);
        if (ha || hb) {
            std::memcpy(o, "OggS", 4);
            for (int k = 0; k < 4; ++k) o[12 + k] ^= uint8_t(ha >> (8 * k)), o[20 + k] ^= uint8_t(hb >> (8 * k));
        }
    }
    if (size >= uint64_t(h.oggOffset) + 4 && std::memcmp(o, "OggS", 4) != 0)
        throw std::runtime_error(h.version == 12 ? "the version 12 mogg did not decrypt to an Ogg stream" : "the mogg did not decrypt to an Ogg stream");
}
