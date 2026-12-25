// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <stdexcept>

#include "data/bytes.h"

// The header of a .mogg (docs/formats.md "Song audio", tools/mogg.py). All
// little-endian u32:
//   0x00 version         10 = plain Ogg (GH2); 11 = the Ogg encrypted with
//                        AES-128 in counter mode (every Rock Band song) [C
//                        RB 0x827E02A8: a version above 10 reads the nonce
//                        and starts the cipher]
//   0x04 Ogg offset      where the Ogg data starts: 20 + 8 * map entries,
//                        plus 16 for version 11's nonce
//   0x08 map version     14
//   0x0C map interval    20000 PCM samples per map entry
//   0x10 map entries     then that many (u32 byte offset, u32 sample) pairs:
//                        the console streamer's seek table (checked only)
//   version 11: then the 16-byte initial counter (nonce)
//   version 12 (RB2's song moggs): then 72 bytes (nonce, A, B, alt mask,
//                        mask block, n); the Ogg is AES-128-CTR with a key
//                        derived from them (docs/spec/gd08_mogg_v12.md).
struct MoggHeader {
    uint32_t version = 0;
    uint32_t oggOffset = 0;
    uint32_t mapEntries = 0;
};

// Parses and checks the header of a .mogg's first bytes (at least 20).
// Throws std::runtime_error with the reason when it is not a mogg this game
// reads. The "OggS" check is made only on plain (or decrypted) data.
MoggHeader parseMoggHeader(const uint8_t* data, size_t size, bool checkOgg = true);

// A version 12 mogg whose key cannot be derived (a header too short).
struct MoggCipherUnknown : std::runtime_error {
    MoggCipherUnknown() : std::runtime_error("mogg version 12: its key cannot be derived from the header") {}
};

// The version 12 stream key from the header (spec steps 1-4); false when
// not version 12 or the header is short.
bool moggV12Key(const uint8_t* data, size_t size, uint8_t key[16]);
// True unless a version 12 mogg's key is unknown (it would play silent).
bool moggPlayable(const uint8_t* data, size_t size);

// The song's length in samples from the seek map (map entries x interval):
// an upper bound within one interval (20000 samples) [C data].
uint64_t moggMapLengthSamples(const uint8_t* data, size_t size);

// Decrypts a version 11 or 12 mogg's Ogg data in place (the whole file, or its
// first `size` bytes); the header is left as it is, so call it once per
// buffer. A version 10 mogg is left as is; a version 12 one with an unknown
// key throws MoggCipherUnknown. Throws when the result does not
// start with an Ogg page (wrong key or data).
void decryptMogg(uint8_t* data, size_t size);
inline void decryptMogg(Bytes& mogg) { decryptMogg(mogg.data(), mogg.size()); }
