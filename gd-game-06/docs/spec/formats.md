# gd06 file formats (Guitar Hero: Aerosmith, Xbox 360)

Every file type on the disc, by extension and by inner type. All values were
re-checked on this disc (`docs/binary-manifest.json`) on 2026-12-09: every
container below was read over every file of its kind, and every byte of every
file was accounted for, unless the row says otherwise. Byte order is
big-endian unless a field says "LE". `u8/u16/u32` are unsigned, `s16/s32`
signed, `f32` IEEE single. A field whose meaning is not proven is `UNKNOWN`.

## 1. The disc

| Item | Value |
| --- | --- |
| Image size | 7,835,492,352 bytes |
| File system | Xbox DVD file system (XDVDFS), 2048-byte sectors |
| Game partition | starts at byte 0xFD90000 of the image |
| Volume descriptor | at sector 32 of the partition: 20 bytes `MICROSOFT*XBOX*MEDIA`, u32 LE root directory sector, u32 LE root directory size |
| Directory entry (LE) | u16 left child offset, u16 right child offset (both in 4-byte units; 0 = none), u32 first sector, u32 size, u8 attributes (0x10 = directory), u8 name length, name bytes (Latin-1). Entries are 4-byte aligned and never cross a sector; offset 0xFFFF fills the rest of a sector. A directory is a binary tree of these entries. |
| Files | 806 files, 4,666,046,318 bytes in total (19 directories) |

Folders and file kinds (counts are files on the disc):

| Path | Files | Kind | Section |
| --- | --- | --- | --- |
| `default.xex` | 1 | the executable (XEX2) | 2 |
| `$SYSTEMUPDATE/su20076000_00000000` | 1 | console system update | not read by the game: out of scope |
| `DATA/COMPRESSED/compress.toc.xen` | 1 | TOC1 index of the compressed files | 3.2 |
| `DATA/COMPRESSED/compress.toc.lst.xen` | 1 | text listing of the same index | 3.3 |
| `DATA/COMPRESSED/PAK/*.pak.xen` | 546 | archives (pak) | 3, 4 |
| `DATA/COMPRESSED/PAK/*.pab.xen` | 6 | archive data parts (pab) | 4 |
| `DATA/COMPRESSED/SONGS/<song>_song.pak.xen` | 60 | one archive per chart | 4, 7 |
| `DATA/COMPRESSED/ZONES/*.pak.xen` | 12 | venue / global archives | 4 |
| `DATA/COMPRESSED/ZONES/global.pab.xen` | 1 | data part of `global.pak.xen` | 4 |
| `DATA/COMPRESSED/FONTS/*.pak.xen` | 2 | font archives (`debug`, `text_a1`) | 4 |
| `DATA/COMPRESSED/IMAGES/LOADINGSCREENS/*.img.xen` | 14 | loose single images | 3, 8.1 |
| `DATA/COMPRESSED/FXFILES/MaterialLibrary.bin.xen` | 1 | compressed copy of the material library | 3, 8.9 |
| `DATA/FXFILES/MaterialLibrary.bin.xen` | 1 | material library (not compressed) | 8.9 |
| `DATA/ANIMS/standardkeyQ.bin.xen`, `standardkeyT.bin.xen` | 2 | animation key tables | 8.4 |
| `DATA/SCRIPTS/ENGINE/engine_params.qb.xen` | 1 | one QB file, not compressed | 5 |
| `DATA/MUSIC/<song>.fsb.xen` + `.dat.xen` | 60 + 60 | song audio banks (encrypted FSB3) + index | 9.1, 9.2 |
| `DATA/STREAMS/streamall.fsb.xen` + `.dat.xen` | 1 + 1 | menu / effect audio bank (plain FSB3) + index | 9.1, 9.2 |
| `DATA/MOVIES/BIK/*.bik.xen` | 32 | Bink video | 10 |
| `DATA/MEMCARD/gh.png`, `ICON0.png` | 2 | PNG images (2,037 and 40,831 bytes) | 11 |

Names on the disc are case-insensitive: the game's own lists use lower case
(`compress.toc.lst.xen`), the directory entries use mixed case.

## 2. The executable

XEX2 container, identity in `docs/binary-manifest.json`. Fields read: magic
`XEX2`, u32 module flags (1 = title), u32 PE data offset (0x3000), u32
reserved, u32 security info offset (0x90), u32 optional header count (15),
then 15 pairs (u32 key, u32 value or offset). The execution info header
(key 0x00040006): u32 media ID, u32 version, u32 base version, u32 title ID,
u8 platform, u8 executable table, u8 disc number, u8 disc count, u32 save
game ID. The game regions word of the security info is 0xFFFFFFFF. The code
inside is out of this file's scope.

## 3. Compressed files

### 3.1 Every file under `DATA/COMPRESSED/`

Each file is one raw deflate stream (RFC 1951, no zlib or gzip header) of the
whole original file. Inflated size = TOC field "size" (3.2). 642 files, all
inflate to exactly the listed size.

### 3.2 `compress.toc.xen` (12,288 bytes)

| Offset | Type | Value |
| --- | --- | --- |
| 0x00 | 4 bytes | `TOC1` |
| 0x04 | u32 | entry count (642) |
| 0x08 | u32 | offset of the first entry (0x20) |
| 0x0C | u32 | 0x006A20D8: `UNKNOWN` |
| 0x10 | 16 bytes | zero |
| 0x20 | 16 bytes x count | entries |
| after | | zero to the end of the file |

Entry (16 bytes):

| Offset | Type | Value |
| --- | --- | --- |
| 0 | u32 | QB key (section 3.4) of the file's path relative to `DATA/COMPRESSED`, lower case, backslash separators, with the `.xen` extension (example: `pak\crowd_ped_03.pak.xen`) |
| 4 | u32 | inflated size in bytes |
| 8 | u32 | size on the disc in bytes |
| 12 | u32 | 3 in all 642 entries: `UNKNOWN` |

Entries are sorted by key (ascending, unsigned). Every key matches its path;
every disc size matches the file; every inflated size matches.

### 3.3 `compress.toc.lst.xen` (32,688 bytes, text)

642 lines, each ending CR LF: `Name: <path> <disc size in decimal> <key in lower-case hex>`. Same
set as the TOC. It is a listing; the reader needs only the TOC.

### 3.4 QB keys (names as numbers)

A QB key is the CRC-32 of the lower-cased name (reflected polynomial
0xEDB88320, initial value 0xFFFFFFFF) **without** the final inversion. Paths
use backslashes. Examples: `.qb` = 0xA7F505C4. The disc carries a debug name
table (`DATA/COMPRESSED/PAK/dbg.pak.xen`, `.dbg` entries) from which 41,234
key-to-name pairs are built; the game does not need it to run.

## 4. Archives: `.pak.xen` and `.pab.xen`

After inflating (3.1), a pak is a table of 32-byte entries followed by the
data. When a `.pab.xen` of the same name exists (7 paks: `global`, `qb`,
`qb_f`, `qb_g`, `qb_i`, `qb_s`, `dbgq`), the pak holds only the table and the
data lives in the pab: offsets then count through the pak and the pab as one
buffer (pab bytes start right after the pak's last byte).

Entry (32 bytes):

| Offset | Type | Value |
| --- | --- | --- |
| 0 | u32 | QB key of the extension, with the dot (`.qb`, `.img`, ...); the entry of type `.last` ends the table |
| 4 | u32 | offset of the data from the start of **this entry** |
| 8 | u32 | data size in bytes |
| 12 | u32 | QB key of the archive's asset name (example: `Aero_Guitar`), or 0 (6,900 of 39,372 entries); which entries carry 0 is `UNKNOWN` |
| 16 | u32 | QB key of the file's full name (a path such as `songs\dreampolice.mid.qb`, or an asset name) |
| 20 | u32 | QB key of the short name |
| 24 | u32 | QB key of the parent file's full name (a scene's texture dictionary), or 0 (719 entries set) |
| 28 | u32 | flags: 0, or 4 on 50 entries (10 each of `.pfx`, `.tex`, `.scn`, `.hkc`, `.nqb`); meaning of 4 `UNKNOWN` |

The `.last` entry has size 4 and flags 0 in all 620 archives.

Placement and padding (all 620 archives, every byte accounted for):

- The data follow the table in table order (offset order = table order).
- After the table, zero bytes up to the next multiple of 4,096; the first
  data starts there. With a `.pab.xen`, the `.pak.xen` is the table plus
  zero bytes up to a multiple of 4,096, and the first data is byte 0 of the
  pab.
- Each next data starts at the first offset at or after the end of the
  previous data that is a multiple of its type's alignment, zero bytes in
  between: 4,096 for `.img`, `.tex`, `.fnt`, `.scn`, `.skin`, `.mdl`; 128
  for `.ska`; 32 for every other type (`.qb`, `.dbg`, `.hkc`, `.rag`,
  `.ske`, `.pfx`, `.nqb`, `.last`; `.table` only ever comes first). A `.wav` starts at the first
  offset at or after the previous end that equals 1,988 modulo 2,048, so its
  sample data (60 bytes into the `.wav`) sits on a 2,048-byte boundary. A
  `.last` that follows a `.wav` (4 archives) starts 32 bytes past the next
  multiple of 32 instead.
- The `.last` data is the 4 bytes `AB AB AB AB`. After it: zero bytes up to
  the next multiple of 16, then `0xAB` bytes up to the next multiple of
  4,096; the buffer (pak, or pak + pab) ends there. Data offsets
(absolute) are 16-byte aligned except the 243 `.wav` entries (4-byte
aligned). Totals: 620 archives, 39,372 entries (without `.last`), no entry
outside its buffer, no overlap.

Inner types (entries on the whole disc):

| Type | Entries | Section |
| --- | --- | --- |
| `.ska` | 33,213 | 8.3 animation clip |
| `.qb` | 2,525 | 5 QB file |
| `.dbg` | 1,267 | debug name lists (not needed to run) |
| `.img` | 768 | 8.1 single image |
| `.tex` | 603 | 8.2 texture dictionary |
| `.skin` | 432 | 8.5 skinned scene |
| `.wav` | 243 | 9.3 sound effect |
| `.scn` | 159 | 8.5 scene |
| `.ske` | 36 | 8.4 skeleton |
| `.rag` | 29 | 8.7 Havok ragdoll |
| `.hkc` | 20 | 8.7 Havok collision |
| `.nqb` | 20 | 5 QB file (a zone's node array) |
| `.pfx` | 20 | 8.8 node-name prefix index |
| `.fnt` | 16 | 8.6 font |
| `.mdl` | 11 | 8.5 model |
| `.table` | 10 | 8.8 one word |

## 5. QB files (`.qb`, `.nqb`, `engine_params.qb.xen`)

2,545 QB files, 46,883 root sections, 17,912 scripts; every byte accounted for.

| Part | Layout |
| --- | --- |
| Header (28 bytes) | u32 0, u32 file size, then the fixed 20 bytes `1c 08 02 04 10 04 08 0c 0c 08 02 04 14 02 04 0c 10 10 0c 00` |
| Root section (20 bytes) | u32 type `0x0020TT00`, u32 name key, u32 file key (QB key of the file's full name), u32 value (simple types) or offset of the data (which follows at once), u32 0 |
| Struct | u32 0x00000100, u32 offset of the first item (0 = empty) |
| Struct item (16 bytes) | u32 type `0x00TT0000` with TT = 0x80 OR type, u32 name key (0 = unnamed), u32 value or offset, u32 offset of the next item (0 = last) |
| Array | u32 `0x0001TT00`, u32 count, u32 one inline value (count 1, simple), or offset of a list of `count` u32 values / offsets; type 0 = empty array |
| Pair / vector | u32 0x00010000, then 2 / 3 f32 |
| String / wide string | NUL-terminated Latin-1 / NUL-terminated UTF-16 BE; then zero padding to 4 |
| Script | u32 key, u32 size, u32 packed size, the bytes (LZSS packed when the two sizes differ), zero padding to 4 |

Offsets count from the start of the QB file.

Value types (TT): 1 integer (s32), 2 float (f32), 3 string, 4 wide string,
5 pair, 6 vector, 7 script, 0x0A struct, 0x0C array, 0x0D key, 0x1A key
reference (a key that names another global), 0x1B string reference.

Script packing (LZSS): a 4,096-byte ring filled with spaces (0x20), writing
starts at ring position 4,078; one flag byte per 8 tokens, least significant
bit first, 1 = one literal byte, 0 = a 2-byte reference: position = b0 OR
((b1 AND 0xF0) << 4), length = (b1 AND 0x0F) + 3. Every packed script on the
disc unpacks to exactly its size.

### 5.1 Script bytecode

Scripts are token streams; numbers inside them are **little-endian**. Every
token on the disc is in this table (17,912 scripts tokenize with no unknown
byte). Operand sizes in bytes.

| Byte | Token | Operand |
| --- | --- | --- |
| 0x00 | end of stream | - |
| 0x01 | new line | - |
| 0x02 | new line with line number | u32 |
| 0x03 / 0x04 | `{` / `}` (struct) | - |
| 0x05 / 0x06 | `[` / `]` (array) | - |
| 0x07 | `=` | - |
| 0x08 | `.` (member) | - |
| 0x09 | `,` | - |
| 0x0A / 0x0B / 0x0C / 0x0D | `-` / `+` / `/` / `*` | - |
| 0x0E / 0x0F | `(` / `)` | - |
| 0x10 | debug info | - |
| 0x11 / 0x12 / 0x13 / 0x14 / 0x15 | `==` / `<` / `<=` / `>` / `>=` | - |
| 0x16 | name | u32 key |
| 0x17 | integer | s32 |
| 0x18 | hex integer | u32 |
| 0x19 | enum | u32 |
| 0x1A | float | f32 |
| 0x1B | string | u32 length (with NUL), bytes |
| 0x1C | wide string | u32 length, bytes |
| 0x1D | array | - |
| 0x1E | vector | 3 x f32 |
| 0x1F | pair | 2 x f32 |
| 0x20 / 0x21 / 0x22 | loop begin / loop repeat / break | - |
| 0x23 / 0x24 | script / end of script | - |
| 0x25 / 0x26 / 0x27 / 0x28 | if / else / else-if / end-if | 0x27: 2 x u16 |
| 0x29 | return | - |
| 0x2A | undefined | - |
| 0x2B | checksum table | the rest of the script |
| 0x2C | all parameters (`<...>`) | - |
| 0x2D | parameter (`<name>`) | - |
| 0x2E | jump | u32 |
| 0x2F, 0x37, 0x40, 0x41 | random choice (4 kinds) | u32 count, count x u16 weights, count x s32 offsets |
| 0x30, 0x38 | random range (2 kinds) | - |
| 0x31 | at | - |
| 0x32 / 0x33 / 0x34 | `or` / `and` / `xor` | - |
| 0x35 / 0x36 | shift left / right | - |
| 0x39 | `not` | - |
| 0x3A / 0x3B | second `and` / `or` form | - |
| 0x3C / 0x3D / 0x3E / 0x3F | switch / end switch / case / default | - |
| 0x42 | `:` (call on an object) | - |
| 0x47 | short if | u16 skip |
| 0x48 | short else | u16 skip |
| 0x49 | short jump | u16 skip |
| 0x4A, 0x4E | inline struct (2 kinds) | u16 length, zero pad to 4, a QB struct (5) of that length |
| 0x4B | global reference (`$`) | - |
| 0x4C | second wide-string form | u32 length, bytes |
| 0x4D | `!=` | - |

Not present on the disc: 0x43-0x46. What each token **does** is in
`boot.md` ("Scripts"); the exact meaning of tokens 0x10, 0x2A, 0x30/0x38,
0x31, 0x3A/0x3B and the random kinds is `UNKNOWN`.

## 6. Audio, video and image containers that sit outside paks

See 8.1 (loose `.img.xen`), 9 (audio), 10 (Bink).

## 7. Charts: `songs\<song>.mid.qb`

Each of the 60 song archives holds `songs\<song>.mid.qb`, `songs\<song>_song_scripts.qb`
and the song's `.ska` singer animations. The chart is a QB file with exactly
83 root sections, named `<song>_<suffix>`:

| Suffix | Type | Content |
| --- | --- | --- |
| `song_<Diff>` (4) | array of s32 | lead guitar notes, 3 values per note |
| `<Diff>_Star` (4) | array of 3-int arrays | star power phrases: time ms, length ms, note count |
| `<Diff>_StarBattleMode` (4) | as above | battle-mode phrases |
| `song_rhythm_<Diff>`, `rhythm_<Diff>_Star`, `rhythm_<Diff>_StarBattleMode` (12) | as above | bass / rhythm part |
| `song_aux_<Diff>`, `aux_<Diff>_Star`, `aux_<Diff>_StarBattleMode` (12) | as above | aux part (no player is assigned it; see README) |
| `song_guitarcoop_<Diff>` ... (12) | as above | co-op lead part |
| `song_rhythmcoop_<Diff>` ... (12) | as above | co-op bass / rhythm part |
| `FaceOffP1`, `FaceOffP2` | array of [time ms, length ms] | face-off sections per player |
| `BossBattleP1`, `BossBattleP2` | as above | boss sections |
| `timesig` | array of [time ms, numerator, denominator] | time signatures |
| `fretbars` | array of s32 | beat lines, ms |
| `markers` | array of {time, marker} | section names (marker = wide-string key) |
| `scripts_notes`, `anim_notes`, `triggers_notes`, `cameras_notes`, `lightshow_notes`, `crowd_notes`, `drums_notes`, `performance_notes` | arrays of [time ms, note, length/velocity] | MIDI-derived event notes; third value meaning per track `UNKNOWN` |
| `scripts`, `anim`, `triggers`, `cameras`, `lightshow`, `crowd`, `drums`, `performance` | arrays of structs | script events |

`<Diff>` is `Easy`, `Medium`, `Hard`, `Expert`. A note is 3 consecutive
values: start time (ms), sustain length (ms), mask. Mask bits 0-4 = green,
red, yellow, blue, orange (the fret count per note follows the set bits);
bit 5 (value 32) is set on 6,095 of 250,429 notes on the disc, meaning
`UNKNOWN`; no higher bit is used. Notes are in time order in every chart.

## 8. Graphics and animation

### 8.1 `.img` (single image) and loose `.img.xen`

A 0x28-byte image header, a 0x34-byte GPU texture header, then the texel
data starting at the next 4,096-byte boundary. Image header:

| Offset | Type | Value |
| --- | --- | --- |
| 0x00 | u16 | 0x0A28 |
| 0x02 | u8 | flags: 0x11 for a single image |
| 0x03 | u8 | class: 0 for a single image |
| 0x04 | u32 | name key |
| 0x08 | 3 x u16 | width, height, depth |
| 0x0E | 3 x u16 | the same three again |
| 0x14 | u8 | mip level count |
| 0x15 | u8 | bits per texel |
| 0x16 | u8 | compression code |
| 0x17 | u8 | 0 |
| 0x18 | u32 | mip data offset |
| 0x1C | u32 | GPU header offset (0x28) |
| 0x20 | u32 | texel data size |
| 0x24 | u32 | base data offset |

GPU header (0x34 bytes): 7 fixed words 0x00200003, 1, 0, 0, 0, 0xFFFF0000,
0xFFFF0000, then the six-word GPU texture fetch constant (format, size,
tiling, endianness). Formats on the disc (images inside every pak and loose):
DXT1 3,919, DXN 1,968, DXT5 2,083 (+1 volume), 8_8_8_8 4 (+221 cube maps),
DXT3 5, 16_16_FLOAT 1: 8,202 textures in 1,385 files. Texel data is in the
GPU's tiled order, 16-bit (block formats) or 32-bit (8_8_8_8, 16_16_FLOAT)
big-endian words; mip levels of 16 texels or less share one tile. The exact
tiling rule is the console GPU's; field-level description of the fetch
constant: `UNKNOWN` here (phase 2).

End rule of a single `.img` (all 768 in paks): the image header page is
4,096 bytes; the texel data runs from offset 0x1000
to the end of the file, and the file length is 4,096 + (texel data size at
0x20) / (mip level count at 0x14). For the 749 images with one mip level
that is 4,096 + the size; the 19 mipmapped images (all in `global.pak`,
mip counts 6 to 10) store a size field equal to mip count x the bytes
actually stored. Mip data offset (0x18) and base data offset (0x24) are 0
in every single image.

### 8.2 `.tex` (texture dictionary)

Header 0x1C bytes: u32 0xFACECAA7, u8 1, u8 0x1C, u16 texture count, u32
offset of the image-header table, u32 offset of the GPU headers, s32 -1, u32
hash-table size in bits, u32 0x1C. Then a hash table (filled at load), then
`count` image headers (8.1, flags 0x02 or 0x12, class 0-5), then `count` GPU
headers, then the texel data. Class meaning: `UNKNOWN`.

Hash table (all 603 dictionaries): it fills from 0x1C to the image-header
table, 28 + 12 x 2^bits bytes of `0xEF`, where bits (header word at 0x18)
= 1 for 0 or 1 textures, else the bit length of (count - 1) + 1. An empty
dictionary (count 0; 4 files of 4,096 bytes) has both table offsets 0x50,
the 52 bytes of `0xEF`, then zero bytes to the end of the file (4,096).
Base data offsets (image header 0x24) count from the start of the
dictionary: in every non-empty dictionary the file ends exactly at
the largest (base offset + texel data size). In 80 dictionaries the lowest
base offset (0x1000) lies inside the GPU-header table (which ends at
0x1028); the texel data are read from the base offsets regardless.

### 8.3 `.ska` (animation clip)

| Offset | Type | Value |
| --- | --- | --- |
| 0x00 | 8 x u32 | 0, 0xFFFFFFFF, file size, 0x20, 0xFFFFFFFF, 0xFFFFFFFF, `UNKNOWN`, 0xFFFFFFFF |
| 0x20 | u32 | 0x48 |
| 0x24 | u32 | flags |
| 0x28 | f32 | duration, seconds |
| 0x2C | u16, u16 | bone count, `UNKNOWN` |
| 0x30 | 4 x f32 | `UNKNOWN` |
| 0x40 | 4 x f32 | `UNKNOWN` |
| 0x50 | u16, u16 | `UNKNOWN`, 0 |
| 0x54 | u32 | 0xFFFFFFFF |
| 0x58 | 4 x u32 | offsets of: rotation keys (0x80), translation keys, rotation sizes (u16 per bone), translation sizes (u16 per bone); all multiples of 128 |
| 0x68 | | zero to 0x80 |

Rotation key: [u16 time if flags AND 0x100] u16 W. If W AND 0x4000 is clear:
three s16 (x, y, z). If set and W AND 0x3800 = 0: one byte, an index into
`standardkeyQ` (8.4). Else x, y, z are each one unsigned byte when bit
0x2000 / 0x1000 / 0x800 is set, else an s16 at the next 2-byte boundary.
Time = W (plain) or W AND 0x7FF, unless the 0x100 flag gave it. Components
are divided by 32,768; w = square root of max(0, 1 - x² - y² - z²). Keys end
2-byte aligned. Translation key: byte b; b AND 0x40: time = b AND 0x3F, else
an s16 time follows; b AND 0x80: no value (hold); else three f32 at the next
16-byte-aligned file offset. Times are frames at 60 per second.
Flags 0x10000000: float keys of 16 bytes. With 0x4000 also set (7 clips, all
in `perm_anims.pak`): each 16-byte key is (0, x, y, z), more than one key per
bone; without 0x4000: one pose, (x, y, z, w) / (x, y, z, 1). The time of the
float keys of the 7 multi-key clips: `UNKNOWN`. Flags 0x8000 and 0x2000 are
never set. 33,213 clips parse.

After the translation size table (it ends at its offset + 2 x bone count):
- flags without 0x80000 (553 clips): word 0x18 is 0xFFFFFFFF; zero bytes up
  to the next multiple of 4; the file ends there.
- flags with 0x80000 (32,660 clips): zero bytes up to the next multiple of
  4, where word 0x18 points: the bone mask. u32 bone count (= the clip's
  bone count), then (count + 31) / 32 u32 words; bone i is bit (i AND 31)
  of word i / 32, least significant bit first; 1 = the bone has at least
  one rotation or translation key in this clip (true in every clip without
  flag 0x10000000). The unused high bits of the last word are 1 (0 unused
  bits in 287 clips). The file ends right after the last word.

### 8.4 `.ske` (skeleton) and `standardkey{Q,T}.bin.xen`

`.ske`: header 0x30: u32 0x00010030, u32 `UNKNOWN` (a hash, not the bone
count), u32 0, u32 0, then 8 u32 offsets: bone names (u32 keys), parent keys
(0 = root; a parent precedes its children), mirror names, mirror indices
(s32; -1 when the mirror name is 0), flags (u8 per bone: 0, 5, 7, 8, 9, 10,
meaning `UNKNOWN`), inverse bind matrices (16 x f32, row vectors),
translations (4 x f32, w = 1) at 0x30, rotations (quaternion x, y, z, w).
Bone count = (rotations offset - 0x30) / 16. Zero padding to 4. 36 files.

`standardkey{Q,T}.bin.xen`: 2,048 bytes = 256 entries of 4 x u16 **LE**:
(0, 0, 0, i) for entry i, in both files. Every rotation index key on the
disc uses index 0, whose entry is (0, 0, 0, 0): x = y = z = 0 (w = 1)
whichever three of the four u16 give x, y, z. That mapping is not needed
for this disc and stays `UNKNOWN`.

### 8.5 `.scn`, `.mdl`, `.skin` (scenes)

| Offset | Content |
| --- | --- |
| 0x00 | u32: `.skin`: file size - 0x30; others 0 |
| 0x04 | 7 x 0xFAAABACA |
| 0x20 | material header: u8 4, u8 0x10, u16 material count, u32 section size (from 0x20), u32 0x10, u32 0xFFFFFFFF |
| 0x30 | materials (variable size) |
| then | u32 0xBABEFACE, u32 n (8 or 0x18), n - 4 zero bytes, u32 0xEA, then the scene base B |
| B | scene header 0x90 bytes, sectors (0x60 each), geometries (0x60 each), one zero 0x14-byte record per sector (padded to 16), meshes (0x80 each), three u32 tables (one entry per mesh), 0xAA padding, then per mesh a vertex block (0x20-byte descriptor + data) and an index block (0x20-byte descriptor + u16 strips); `.skin` adds a skinning block aligned to 0x1000 from B |
| end | `.skin`: 16-byte trailer 01 10 00 FE, 8 zero bytes, 00 00 00 10 |

Offsets inside the scene count from B. Field-level layout of materials,
sectors, geometries, meshes and vertex descriptors: `UNKNOWN` here (phase 2).
159 `.scn`, 11 `.mdl`, 432 `.skin` parse to their last byte.

### 8.6 `.fnt` (font)

0x00: s32 vertical shift, s32 bearing, s32 tracking, f32 line height, u32
glyph table offset (0x200A4); 0x14: 65,536 x u16 character-to-glyph map;
0x20014: 32 x u16 button map; 0x20054: u32 0x0001DEAD, u32 0xFFFFFFFF, f32
space width; 0x20060-0x2009F zero; 0x200A0: u32 texture offset (multiple of
0x1000); 0x200A4: glyphs, 0x24 bytes each (7 f32: the first 4 in 0..1,
then 2 s32; field meanings `UNKNOWN`). The texture: 0x28-byte header (u32
0x0A281102, u16 width at +8, u16 height at +10, u32 0x28 at +0x1C), the GPU
header, texels from the next 4,096-byte boundary to the end. 16 files.

Glyph count = 1 + the largest value in the character map and the button
map. Zero bytes follow the last glyph up to the next multiple of 4,096: the
texture offset. The texture header (0x28) and its GPU header (0x34) are
followed by zero bytes up to the next multiple of 4,096 after them; the
texels (format code 2, one byte per texel, all 16 fonts) run from there to
the end of the file, roundup(width, 128) x roundup(height, 128) bytes.

### 8.7 `.hkc`, `.rag` (Havok 4.6.0-r1 packfiles)

0x40-byte header, one 0x30-byte record per section (`__classnames__`,
`__data__`, `__types__`), then the sections. Each section's data is followed
by its fix-up tables: local (u32 source, u32 target), global (u32 source,
u32 target section, u32 target), virtual (u32 source, 0, u32 class-name
offset). 32-bit pointers stored as 0 and set by the fix-ups. `__types__`
holds the class descriptions (0x30 bytes each: name, parent, object size,
interface count, enums, enum count, members, member count, defaults, 3 zero
words; members 0x14 bytes: name, class, enum, u8 type, u8 subtype, s16 array
size, u16 flags, u16 offset). The data object of a `.hkc` is a physics data
object. 20 `.hkc`, 29 `.rag`: 981 rigid bodies, 949 constraints, every
fix-up used.

Padding (all 49 files): each section starts right where the previous one
ends (the first right after the section records); every section's data
part ends on a 16-byte boundary (the class-name list is followed by `0xFF`
bytes up to it). Each fix-up table is its entries followed by `0xFF` bytes
up to the next multiple of 16 (relative to the section start, which is
16-aligned); the `__data__` section's global table carries one extra
12-byte entry of `0xFF` before that padding. A fix-up whose source word is
0xFFFFFFFF ends the table. The file ends at the end of the last section's
last table (its `0xFF` padding is the file's tail).

### 8.8 `.pfx`, `.table`, `.dbg`

`.pfx`: u32 node array name key, u32 count, count x {u32 prefix key, u32 byte
offset into the index list, u32 index count} sorted by key, then the u16 node
indices. `.table`: one u32, 0xE5F50254 in every file, meaning `UNKNOWN`.
`.dbg`: debug names, not needed to run. Text, CRLF line ends, all 1,267
files: `[LineNumbers]`, then one line per script: `<name> <n> ` followed by
n pairs `(<byte offset>,<source line>) ` (offsets increasing), then an empty
line, `[Checksums]`, one line per key: `0x<8 lowercase hex digits> <text>`,
then two empty lines (the file ends with CRLF CRLF). In 79,309 of 115,540
checksum lines the number is the QB key of the text; in the others the text
is another spelling of the keyed name (a build path such as
an absolute `c:/` build path ending in `.qb.ps3`, mixed case, other slashes).

### 8.9 `MaterialLibrary.bin.xen`

0x00: `MATL`, u32 2, u32 template count, u32 0, u32 string base, u32 0, u32
offsets[count]; template records of 0x28 bytes (u32 0, u32 name offset, u32
QB key of the name, rest `UNKNOWN`); then compiled console GPU shaders, one
vertex (magic 0x102A1101) and one pixel (magic 0x102A1100) shader per
technique, 4,804 shaders. Shader header: 0x00 magic, 0x04 region offset, 0x08
region size, 0x0C 0x24, 0x10 constant-table size word, 0x14 literal ranges
or 0, 0x18 shader info, 0x24 hash, path length, path. Shader microcode
semantics: the console GPU's; field list beyond this `UNKNOWN`.

Measured (the one file, 420 templates): the offsets table holds 0x28 x
(i + 1) for 419 of the 420 entries; the template records start right after
it. Record words (from +0): 0; name offset; name key; a flag word (values
0, 1, 2, 512, 1024, 2048, 9216, 32768, 49153, 66048); a word with 240
distinct values; 0; a pass count (1 to 47, 550 in all); an offset, always a
multiple of 0x28 (the lowest points right after the 420 template
records; what it holds: `UNKNOWN`); a parameter count (0 to 3, 446 in all);
the offset of the parameter list, 0xFFFFFFFF when the count is 0. Names and
offsets in a record count from the end of the offsets table. The blocks those
offsets point to, the parameter lists and the string table lie between the template
records and the first shader; their field layout: `UNKNOWN`. Shaders:
4,804, back to back with no gap (each is region offset + region size bytes
long); the file ends with 8 bytes `0xCD` after the last shader.

## 9. Audio

### 9.1 `.fsb.xen` (FSB3 banks, little-endian)

Song banks are encrypted: plain byte = bit-reverse(encrypted byte XOR
key[i mod 10]), i the byte position, key = the ASCII string `5atu6w4zaw`
(the string is in the disc's scripts). `streamall` is not encrypted.
Plain layout: `FSB3`, u32 sample count, u32 sample-header bytes, u32 data
bytes, u32 version 0x00030001, u32 mode; per sample: u16 header size, 30
bytes name (NUL padded, truncated at 30), u32 length in samples, u32 stored
bytes, u32 loop start, u32 loop end, u32 mode, s32 rate, u16 volume, s16 pan,
u16 priority, u16 channels, f32 min distance, f32 max distance, then (header
size - 80) bytes of codec data (below); zeros pad the headers
to 16 bytes; then the sample data back to back. 24 + headers + data = file
size in all 61 banks (648 samples). Song bank samples: `<song>_crowd`,
`_guitar`, `_preview`, `_rhythm`, `_song` (XMA, 44,100 Hz, 2 channels, mode
0x01100040 in the bank checked).

Codec data (all 648 samples): a 24-byte head of six u32 (little-endian):
0x20; `UNKNOWN`; a value 0x03, 0x13, 0x23 or 0x33 (`UNKNOWN`); the codec
data size - 16; 1; the packet count (= stored bytes / 2,048). Then the seek
table: one u32 per 2,048-byte packet, the first 0, non-decreasing. Unit of
the seek values: `UNKNOWN` (in 618 samples every value is below the
sample's length in samples). The codec data size is 24 + 4 x packet
count.

### 9.2 `.dat.xen` (bank index, big-endian)

u32 entry count, u32 size of the `.fsb.xen`, then count x 20 bytes: u32 QB
key of the stem's name (`<song>_guitar`), u32 sample index in the bank, 12
zero bytes. The one mismatch on the disc is a name longer than the bank's
30-byte limit (`GH3_Guitarist_Judy_A_loss_armsUp`), the index still points
at the right sample.

### 9.3 `.wav` (in paks; little-endian)

RIFF/WAVE with exactly three chunks in this order: `fmt ` (32 bytes: u16 tag
0x165 = XMA, u16 16, u16 encode options, u16 `UNKNOWN`, u16 stream count 1,
u8 loop count, u8 version 2, u32 `UNKNOWN`, u32 sample rate, u32 loop start,
u32 loop end, u8 `UNKNOWN`, u8 channels 1 or 2, u16 0), `data` (whole
2,048-byte XMA packets), `seek` (u32 1, u32 packet count, packet-count x u32,
non-decreasing, first 0). 243 entries.

## 10. Movies: `.bik.xen`

Bink 1 video, revision `i` (`BIKi`), little-endian header: 4 bytes `BIKi`,
u32 file size - 8, u32 frame count, u32 largest frame size, u32 frame count,
u32 width, u32 height, u32 frame-rate numerator, u32 frame-rate denominator,
u32 flags, u32 audio track count. The `.xen` suffix adds nothing: the file is
the plain Bink file. Per movie (frames / rate = length):

| Movie | Size | Frames | Rate (fps) | Length (s) | Audio tracks |
| --- | --- | --- | --- | --- | --- |
| atvi | 1280x720 | 622 | 10000000/166833 = 59.940 | 10.38 | 6 |
| ro_logo | 1280x780 | 260 | 25 | 10.40 | 6 |
| ns_logo | 1280x720 | 423 | 29.97 | 14.11 | 6 |
| intro | 1280x720 | 4,736 | 59.940 | 79.01 | 6 |
| singleplayer_end | 1280x720 | 2,584 | 59.940 | 43.11 | 6 |
| loading_flying | 1280x720 | 164 | 5000000/166833 = 29.970 | 5.47 | 0 |
| AO_short_1 .. 6 | 1280x720 | 1,124 / 1,203 / 1,066 / 1,079 / 1,070 / 920 | 29.97 | 37.50 / 40.14 / 35.57 / 36.00 / 35.70 / 30.70 | 5 |
| AO_short_7 | 1280x720 | 2,065 | 10000000/333667 = 29.970 | 68.90 | 1 |
| AO_Long_1, AO_long_2 .. 4, AO_Long_5, AO_long_6, 7 | 1280x720 | 6,977 / 5,678 / 4,061 / 3,527 / 3,586 / 3,022 / 2,777 | 29.97 | 232.80 / 189.46 / 135.50 / 117.68 / 119.65 / 100.83 / 92.66 | 6 / 5 / 5 / 6 / 5 / 5 / 5 |
| Fret_Flames, Golden_Guitar, Player1_wins, Player2_wins | 1280x720 | 45 / 126 / 72 / 72 | 29.97 | 1.50 / 4.20 / 2.40 / 2.40 | 0 (flags 0x100000) |
| z_artdeco, z_budokan, z_dive, z_hell, z_party, z_prison, z_video, z_wikker `_encore_audio` | 1280x720 | 3,597 each | 29.97 | 120.02 | 6 (flags 0x100000) |

The meaning of flag 0x100000 and of the audio track layout: `UNKNOWN`
(phase 2; the Bink 1 bit-stream itself is Bink's).

## 11. PNG files

`DATA/MEMCARD/gh.png` and `ICON0.png` are standard PNG. The executable never
names the `DATA/MEMCARD` folder in its strings; which code reads them is
`UNKNOWN` (their names match another console's save icons).

## 12. How to find a file

1. Paths in the scripts are relative to `DATA`, without `.xen` and without
   `COMPRESSED` (examples: `pak/qb.pak`, `zones/global/global.pak`,
   `fonts/text_a1.pak`, `streams/streamall`, `anims\standardkeyq.bin`).
2. Add `.xen`. If the lower-case, backslash form of the path is in the TOC
   (3.2), read `DATA/COMPRESSED/<path>.xen` and inflate it; else read
   `DATA/<path>.xen` as it is.
3. A pak with a pab next to it: read both (4).
4. Inside a pak, find an entry by the QB key of its full name or short name
   and by its type key.
5. Song audio: `DATA/MUSIC/<song>.fsb.xen` + `.dat.xen`; movies:
   `DATA/MOVIES/BIK/<name>.bik.xen`; loading screens:
   `DATA/COMPRESSED/IMAGES/LOADINGSCREENS/<name>.img.xen` (`_f`, `_g`, `_i`,
   `_s` suffix for the other languages, `_eu` variants; see boot.md).

Script paths and disc paths do not always match one-to-one: the boot script
asks for `zones/global/global.pak` and `pak/perm_anims/perm_anims.pak`, `pak/cutscene_infos/cutscene_infos.pak`,
and the TOC holds `zones\global.pak.xen`, `pak\perm_anims.pak.xen`,
`pak\cutscene_infos.pak.xen` (a folder named like the file is absent on the
disc). `pak/qb.pak`, `fonts/debug.pak` and `fonts/text_a1.pak` match as they
are. The executable's exact path-mapping rule, and what it does when a path is
in neither place, is `UNKNOWN` (phase 2, file loading). Loading screens exist
as `boot_legal`, `boot_legal_b`, `boot_legal_f/_g/_i/_s` and `boot_legal_eu`,
`boot_legal_eu_f/_g/_i/_s`; what selects `_b` is `UNKNOWN`.
