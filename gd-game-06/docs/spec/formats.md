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
  `.last` that follows a `.wav` (7 archives: `global_sfx`, `z_Fenway`,
  `z_JPPlay`, `z_MaxsKC`, `z_Nipmuc`, `z_hof`, `z_nine_lives`) starts at
  the first multiple of 32 at or after (end of the `.wav` + k), where k is
  between 9 and 12: every k from 9 to 12 gives all 7 observed offsets (the
  `.wav` ends at 0, 12, 20, 24, 28 modulo 32 and the `.last` starts 32, 20,
  12, 40, 36 bytes after it), and no file tells these four values apart.
  In the other 613 archives the `.last` follows the 32-byte rule above.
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
| 0x3C / 0x3D / 0x3E / 0x3F | switch / end switch / case / default | `case`: a short jump to the next label, the value, the body, a short jump past `endswitch`; `default`: a short jump to `endswitch`. A matched case with no body (its value, then at once the closing jump) runs the next label's body (grouped labels; seen in the original: boot.md 4.8) |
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
0xFFFF0000, then the six-word GPU texture fetch constant. Formats on the disc
(images inside every pak and loose): DXT1 3,919, DXN 1,968, DXT5 2,083 (+1
volume), 8_8_8_8 4 (+221 cube maps), DXT3 5, 16_16_FLOAT 1: 8,202 textures
in 1,385 files (7,420 inside 603 `.tex` dictionaries, 768 `.img` in paks, 14
loose `.img.xen`; the volume and the cube maps count once each), plus the 16
font textures (8.6), 8,218 images in all. A count of 8,203 is this list plus
one other image; which one depends on the counter (compare the lists).

**Fetch constant** (six big-endian u32, d0 to d5; every value below holds
for every texture and font on the disc):

| Word | Bits | Field | Values on the disc |
| --- | --- | --- | --- |
| d0 | 0-1 | constant type | 2 |
| d0 | 2-9 | sign of X, Y, Z, W (2 bits each) | 0; 0x55 (all four signed) for the one 16_16_FLOAT |
| d0 | 10-18 | clamp X, Y, Z | 0 |
| d0 | 19-21 | (reserved) | 0 |
| d0 | 22-30 | pitch / 32 (texels) | width rounded up to a multiple of 32 blocks, in texels |
| d0 | 31 | tiled | 1 for 8,195 textures and 1 font; 0 (linear) for 7 `.img` and 15 fonts |
| d1 | 0-5 | format | 0x06 8_8_8_8, 0x12 DXT1, 0x13 DXT3, 0x14 DXT5, 0x1F 16_16_FLOAT, 0x31 DXN |
| d1 | 6-7 | byte order | 1: bytes swapped in each 16-bit word (block formats); 2: in each 32-bit word (8_8_8_8, 16_16_FLOAT) |
| d1 | 8-11 | (reserved) | 0 |
| d1 | 12-31 | base address (4 KiB pages) | 0 (set at load) |
| d2 | 0-12, 13-25, 26-31 | width - 1, height - 1, depth - 1 (2D, cube) | cube: depth - 1 = 5; 2D: 0 |
| d2 | 0-10, 11-21, 22-31 | width - 1, height - 1, depth - 1 (3D) | the one volume |
| d3 | 0 | number format | 1 for 16_16_FLOAT, else 0 |
| d3 | 1-12 | swizzle X, Y, Z, W (3 bits each: 0-3 = source channel, 4 = zero, 5 = one) | (0,1,2,3) block formats; (2,1,0,3) 8_8_8_8; (0,1,5,5) 16_16_FLOAT |
| d3 | 13-31 | exponent adjust, filters | 0 |
| d4 | 0-1, 10-31 | LOD and filter fields | 0 |
| d4 | 2-5 | lowest mip level | 0 |
| d4 | 6-9 | highest mip level | mip level count - 1 |
| d5 | 0-8 | border colour, clamp policy, aniso bias | 0 |
| d5 | 9-10 | dimension | 1 2D, 2 3D, 3 cube |
| d5 | 11 | packed mips | 1 in every texture, single-level ones included |
| d5 | 12-31 | mip address (4 KiB pages) | 0, except 19 `.img` (mip data after the base) and 203 cube maps |

**Texel order.** Texel data is stored as blocks: 4x4 texels for DXT1 (8
bytes), DXT3, DXT5 and DXN (16 bytes); single texels for 8_8_8_8 and
16_16_FLOAT (4 bytes). Let B = bytes per block, L = log2(B), P = the pitch
in blocks (pitch / block width), and (x, y) a block position counted from
the level's origin (ox, oy) in the allocation (below), so bx = x + ox, by =
y + oy.

- Linear (tiled bit 0): offset = (by x P + bx) x B.
- Tiled (tiled bit 1), in 32x32-block tiles laid out row by row:
  1. macro = (floor(bx / 32) + floor(by / 32) x P / 32) x 2^(L+7)
  2. micro = ((bx mod 8) + 4 x (by AND 6)) x 2^L
  3. t = macro + 2 x (micro AND NOT 15) + (micro AND 15)
     + (by AND 8) x 2^(L+3) + (by AND 1) x 16
  4. offset = 8 x (t AND NOT 511) + 4 x (t AND 448) + (t AND 63)
     + (by AND 16) x 128 + ((((by AND 8) / 4) + floor(bx / 8)) mod 4) x 64

Every allocation of a tiled level is P x (height in blocks rounded up to 32)
x B bytes, rounded up to 4,096.

**Packed mip tail.** Level i (i >= 1) is max(1, W' / 2^i) x max(1, H' /
2^i), W' and H' the base size rounded up to a power of two. Levels are
stored one allocation each, level 0 at the base and level 1 onward from the
mip address, until the first level whose short side is 16 texels or less
(level 0 included). That level and every smaller one share one allocation
(the tail): P = that level's width in blocks rounded up to 32, one tile
high. Placement inside the tail, in texels, with "wide" = base width >
base height:

- a mip level (i >= 1) w x h: wide: (0, h) when h >= 4, else (4w, 0); not
  wide: (w, 0) when w >= 4, else (0, 4h);
- a base level (level 0) whose short side is 16 or less: (0, 16) when wide,
  else (16, 0); that is the same rule applied to the base scaled up so its
  short side is 16. This holds for linear textures too, and for single-level
  textures (packed mips is 1 in all).

Test case: `fontstrip_numbers_mono_sk8` (global.pak, a font, 88x16 DXT5):
tiled bit 0, pitch 128 texels (P = 32), wide, so the base sits at (0, 16)
texels = block row 4: blocks (0..21, 4..7), linear offsets 128 to 245 x 16
bytes, the 88 non-zero blocks of its 16,384-byte texel area. Sizes on the
disc with a short side of 16 or less (all single-level): 16x16, 32x16,
64x16, 128x16, 256x16, 1024x16, 88x16, 16x32, 16x128, 16x256, 8x32, 8x128,
32x8, 4x4.

Cube maps (221, all 8_8_8_8): each level is the six faces stacked; in the
tail, each tail level's six faces are stacked down one column at x = w; the
2x2 faces sit at (16, 8 + 2 x face); the 1x1 faces are not stored (no
texel of the tail holds them): `UNKNOWN` what the GPU reads there.

Checked against every texture on the disc: every block of every level of
the 8,202 textures and 16 fonts lies inside its file, no block is used
twice, and every non-zero byte outside the headers is a texel block or an
allocation's padding.

Single-colour textures (all levels decode to one colour): 1,055, and in
every one of them every stored block of every level has the same bytes, so
they are single-coloured in the data (no decoding error): 784 DXT1 32x32,
249 DXN 32x32, 13 DXT1 64x64, 2 DXN 64x64, 1 DXN 128x64, 1 each DXT1
128x128, 256x256, 512x512, 16x16, and 2 DXT1 4x4 `.img`. 1,053 are in
`.tex` dictionaries (mostly character and instrument textures), 2 are
`.img`.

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
hash-table size in bits (at 0x14), u32 0x1C (at 0x18). Then a hash table (filled at load), then
`count` image headers (8.1, flags 0x02 or 0x12, class 0-5), then `count` GPU
headers, then the texel data. Class meaning: `UNKNOWN`.

Hash table (all 603 dictionaries): it fills from 0x1C to the image-header
table, 28 + 12 x 2^bits bytes of `0xEF`, where bits (header word at 0x14)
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

Offsets inside the scene count from B. All values big-endian. Every rule
below holds in all 159 `.scn`, 11 `.mdl` and 432 `.skin` (602 files, 4,507
materials, 1,756 sectors, 4,934 meshes); each file is read to its last byte
by these rules.

**Material** (at 0x30, one after the other; size S each; the last one ends
exactly at 0x20 + the section size):

| Offset | Content |
| --- | --- |
| 0x00 | u32 material name key (QB key; the name text itself is not on the disc for most of them); a mesh refers to its material by this key; 0 in 602 materials, and those 602 also have shader key 0 |
| 0x04-0x9F | zero |
| 0xA0 | u32 shader key: the key of a template in `MaterialLibrary.bin.xen` (8.9); 0 in the 602 materials whose name key is 0 (no mesh uses them) |
| 0xA4 | u32 0 |
| 0xA8, 0xAC | u32 count nA, u32 offset of array A (0x100) |
| 0xB0, 0xB4 | u32 count nB, u32 offset of array B (0x100 + 16 nA) |
| 0xB8, 0xBC | u32 texture count nT, u32 offset of the texture keys (offset of B + 16 nB) |
| 0xC0, 0xC4 | u32 0, u32 S |
| 0xC8 | u32: 0 in 4,498; 1, 3, 5 in 3 each |
| 0xCC | u32, 31 values from 0 to 100 (decimal): 0-5, 7-13, 15, 32, 36, 64-72, 75-79, 100 |
| 0xD0 | u32 0 |
| 0xD4 | f32 whole numbers: 0 (3,726), 1-10, 12, 15, 20, 25, 30 |
| 0xD8 | u32 0, 1 or 3 |
| 0xDC | u32 0 or 1 |
| 0xE0 | u32 0 |
| 0xE4 | u32 S (again) |
| 0xE8 | u32 (0, 0x20000 and 9 other values; 1,134 larger values) |
| 0xEC | u32 (0 in 4,491) |
| 0xF0 | u32 0 |
| 0xF4-0xFF | zero |
| 0x100 | nA x 4 f32, then nB x 4 f32 (shader constants), then nT x u32 texture keys (QB keys), zero bytes up to S |

S = (texture-key offset + 4 nT) rounded up to 16. Meanings of 0xC8, 0xCC,
0xD4, 0xD8, 0xDC, 0xE8, 0xEC and of arrays A and B entry by entry:
`UNKNOWN`. Common (nA, nB, nT): (0, 12, 3) 1,985; (0, 0, 0) 604; (0, 1, 2)
401; (1, 13, 3) 361.

**Between materials and scene:** u32 0xBABEFACE, u32 n (8 in 366 files, 24
in 236; n is a multiple of 4 and at least 4), n - 4 zero bytes, u32 0xEA;
B follows (B is a multiple of 16 in every file).

**Scene header** (0x90 bytes at B; ns = sector count, nm = mesh count):

| Offset | Content |
| --- | --- |
| 0x00 | f32 x 3 bounding box min, u32 0 |
| 0x10 | f32 x 3 bounding box max, u32 0 |
| 0x20 | f32 x 4 bounding sphere (centre, radius) |
| 0x30 | u32 0x000E0090 |
| 0x34, 0x38 | u32 0, 0 |
| 0x3C | u32, counted from the file start (not from B): file size - 0x20, or for `.skin` file size - 16 - 0x20 |
| 0x40, 0x44 | u32 0, -1 |
| 0x48 | offset of the mesh order table = T + 4 nm |
| 0x4C | nm |
| 0x50 | offset of the second mesh table = T + 8 nm |
| 0x54-0x63 | zero |
| 0x64, 0x68 | -1, 0 |
| 0x6C | ns |
| 0x70 | offset of the sectors (0x90) |
| 0x74 | offset of the geometries = 0x90 + 0x60 ns |
| 0x78 | -1 |
| 0x7C | offset of the per-sector records = 0x74 value + 0x60 ns |
| 0x80 | offset of the meshes = (0x7C value + 0x14 ns) rounded up to 16 |
| 0x84, 0x88 | 0, 0 |
| 0x8C | offset T of the mesh pointer table = 0x80 value + 0x80 nm |

**Sector** (0x60 bytes): 0x00 u32 0; 0x04 u32 name key (QB key); 0x08 u32 flags (18 values, e.g. 0x80042807 666 times, 0x80040827
221; meaning `UNKNOWN`); 0x0C u32 its own index k, or -1; 0x10 u32 -1;
0x14-0x3F zero; 0x40 f32 x 4 bounding sphere; 0x50-0x5F zero.

**Geometry** (0x60 bytes, one per sector, same order): 0x00 u32 0x60 x ns;
0x04, 0x08 u32 0; 0x0C u32 0x100; 0x10 f32 x 3 box min, u32 0; 0x20 f32 x 3
box max, u32 0; 0x30-0x47 zero; 0x48 u32 first mesh index, 0x4C u32 mesh
count (the geometries cover meshes 0 to nm - 1 in order, without gaps);
0x50-0x5B zero; 0x5C u32 (0 in 1,360; small values otherwise; meaning
`UNKNOWN`).

**Per-sector records:** ns x 0x14 zero bytes, zero up to 16.

**Mesh** (0x80 bytes):

| Offset | Content |
| --- | --- |
| 0x00 | f32 x 4 bounding sphere |
| 0x10 | u32: 0x20042, 0x20002, 0x42 or 0x2 (meaning `UNKNOWN`) |
| 0x14 | u32 material key (always the key of a material of the same file) |
| 0x18 | u32 (7 values: 0x1410, 0x2420, 0x2000, ...; meaning `UNKNOWN`) |
| 0x1C | u32 vertex flags (below) |
| 0x20 | u32 0xFF000000 |
| 0x24 | u16 index count, u16 vertex count |
| 0x28 | u32 6 |
| 0x2C-0x3F | zero |
| 0x40 | vertex block offset |
| 0x44, 0x48 | -1, -1 |
| 0x4C | vertex data bytes = stride x vertex count (stride of the stored stream, below) |
| 0x50, 0x54 | 0, 0 |
| 0x58 | u32 (0x10C00 to 0x13000, multiples of 0x400; meaning `UNKNOWN`) |
| 0x5C | index block offset = vertex block offset + 0x20 + vertex data bytes |
| 0x60 | skin block offset (`.skin`), else -1 |
| 0x64 | 0 |
| 0x68 | `.skin`: high 16 bits R, low 16 bits 0; else 0 |
| 0x6C-0x77 | zero |
| 0x78 | `.skin`: 0x05000000; else 0 |
| 0x7C | 0 |

Mesh pointer table: nm x 0xEAEAEAEA. Mesh order table: nm u32, a
permutation of 0 to nm - 1 (the identity in 357 files; meaning `UNKNOWN`).
Second mesh table: nm x -1.

**Vertex layout from the flags** (fl), elements in this order, offsets
packed:

1. ((fl >> 12) AND 3) + 1 positions: 4 x f32 if fl AND 1, else 3 x f32.
2. Normal if fl AND 8: one packed 32-bit normal (x 11 bits, y 11 bits, z
   10 bits, signed, normalised; x in the low bits) if fl AND 0x28 = 0x28,
   else 3 x f32.
3. (fl >> 10) AND 3 binormals, then (fl >> 8) AND 3 tangents, each a packed
   32-bit normal.
4. If fl AND 0x80 is 0: blend weights (fl AND 2: one 32-bit word, three
   unsigned normalised fields 11/11/10 bits) and blend indices (fl AND 4: 4
   bytes). If fl AND 0x80 is set: what follows is a second stream starting
   at offset 0.
5. Colour if fl AND 0x10: 4 bytes A, R, G, B (A in the high byte).
6. Extra blend indices if fl AND 0x4000: 4 bytes.
7. Texture coordinates: for i = 0, 1, ... the 2-bit field (fl >> (16 + 2i))
   AND 3, c: when c > 0, coordinate set i is present: with fl AND 0x40,
   2 x f16 (c = 1 or 2) or 4 x f16 (c = 3); else c x f32.

Stride = the end of the last element of the stream. Non-skinned meshes have
fl AND 0x80 = 0 and one stream in the vertex block. Skinned meshes (every
`.skin` mesh, and only those) have fl AND 0x80 set, a first stream of 24
bytes that is not in the vertex block (it is the skin block's vertices,
below), and the vertex block holds the second stream.

**Vertex block:** 0x20-byte input descriptor, then the vertex data. The
descriptor is 16 bytes of usage codes and 16 bytes of usage indices (zero
filled): 0 position, 1 blend weight, 2 blend indices, 3 normal, 5 texture
coordinate, 6 tangent, 7 binormal, 10 colour. It is not derived from the
flags: in every one of the 4,934 meshes it equals bytes 0x1C-0x3B of the
first pass record of its material's shader template (8.9), i.e. the inputs
the shader reads (a subset of the stored elements in 4,830 meshes).

**Index block:** 0x20-byte descriptor whose first 16 bytes are the vertex
descriptor's last 16 bytes in reverse order; its last 16 bytes are, for a
non-skinned mesh, the vertex descriptor's first 16 bytes in reverse order
(all 1,984), and for a skinned mesh the skin block's four group counts
(below) as u32 in reverse order, c3 first (all 2,950). Then index count x
u16 triangle strips: 0x7FFF ends a strip (restart); every other index is
below the vertex count. Strip winding and the handling of repeated indices:
`UNKNOWN` (not checked against the game).

**Skin block** (`.skin`): 4 x 0xCAFEBAB4; u32 x 4 group counts c0 to c3
(c0 = 0); then the groups of 1 bone (c1 of them), of 2 bones (c2), of 3
bones (c3): u32 vertex count g, 4 bytes bone indices (the first 1, 2 or 3
used, the rest 0), u32 0xFACEF000, u32 0xFACEF001, then g vertices of 32
bytes: 3 x f32 position; u32 weights (low 16 bits w0 / 65535, high 16 bits
w1 / 65535; with 3 bones the third weight is 1 - w0 - w1; with 1 bone the
weight is 1); the first stream's other elements at their stream offset + 4;
0xBAADF00D at +28. The groups cover the vertex count exactly, in vertex
order.

**Placement and padding:**

- After the second mesh table: 0xAA bytes up to the next multiple of 32
  from B; the first vertex block starts there. A scene with no mesh (144
  `.scn`, 1 `.mdl`) is 0xAA bytes up to that point and ends there.
- Blocks come in mesh order; in a `.skin` each mesh's vertex block (with
  its index block) is followed by its skin block: v0, s0, v1, s1, ...
- A vertex block starts at the previous block's end rounded up to 16, zero
  bytes between.
- Before a skin block: 2 x R zero bytes (R = mesh 0x68 high half), then
  0xEE bytes up to the next multiple of 0x1000 from B.
- After the last block: zero bytes up to a multiple of 16; the scene ends
  there (then the `.skin` trailer).

Byte 0x00 of the file and the `.skin` trailer: see the table above.

### 8.6 `.fnt` (font)

0x00: s32 vertical shift, s32 bearing, s32 tracking, f32 line height, u32
glyph table offset (0x200A4); 0x14: 65,536 x u16 character-to-glyph map;
0x20014: 32 x u16 button map; 0x20054: u32 0x0001DEAD, u32 0xFFFFFFFF, f32
space width; 0x20060-0x2009F zero; 0x200A0: u32 texture offset (multiple of
0x1000); 0x200A4: glyphs, 0x24 bytes each (7 f32: the first 4 in 0..1,
then 2 s32; field meanings `UNKNOWN`). The texture: the 0x28-byte image header of 8.1 with, in all 16 fonts:
version 0x0A28, flags (0x02) 0x11, class (0x03) 2, name key (0x04) 0 in 11
fonts and other values in 5 (meaning `UNKNOWN`), width and height (0x08,
0x0A, repeated at 0x0E), depth 1, mip level count (0x14) 1, bits per texel
(0x15) 8, compression code (0x16) 5, 0x17 0, mip data offset (0x18) 0, GPU
header offset (0x1C) 0x28, texel data size (0x20) = the bytes from the texel
start to the end of the file, base data offset (0x24) 0. Then the GPU header
(fetch constant format DXT5 in all 16; tiled bit 0 in 15, 1 in `text_a5`),
texels from the next 4,096-byte boundary to the end. 16 files.

Glyph count = 1 + the largest value in the character map and the button
map. Zero bytes follow the last glyph up to the next multiple of 4,096: the
texture offset. The texture header (0x28) and its GPU header (0x34) are
followed by zero bytes up to the next multiple of 4,096 after them; the
texels (DXT5, one byte per texel, all 16 fonts; placed by the 8.1 rules,
linear or tiled per the fetch constant, the base in the packed tail when its
short side is 16 or less) run from there to the end of the file,
roundup(width, 128) x roundup(height, 128) bytes.

### 8.7 `.hkc`, `.rag` (Havok 4.6.0-r1 packfiles)

0x40-byte header, one 0x30-byte record per section (`__classnames__`,
`__data__`, `__types__`), then the sections. Section record (0x30 bytes, all 147
records): 0x00 the section name, NUL-padded to 19 bytes; 0x13 u8 0xFF; 0x14
u32 the section's start (from the file start; 208 for the first section,
i.e. 0x40 + 3 x 0x30); then six u32 offsets from the section start, in
non-decreasing order: 0x18 local fix-up table (= end of the data part),
0x1C global fix-up table, 0x20 virtual fix-up table, 0x24 exports, 0x28
imports, 0x2C end of the section. Exports and imports are empty in every
file (0x24 = 0x28 = 0x2C). Each next section starts at the previous start +
its end offset, and the file ends at the last section's end. Each section's data is followed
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
then the file ends: the last checksum line's CRLF followed by one empty
line, so the last 4 bytes are CR LF CR LF in all 1,267 files. In 79,309 of 115,540
checksum lines the number is the QB key of the text; in the others the text
is another spelling of the keyed name (a build path such as
an absolute `c:/` build path ending in `.qb.ps3`, mixed case, other slashes).

### 8.9 `MaterialLibrary.bin.xen`

0x00: `MATL`, u32 2, u32 template count, u32 0, u32 offset of the first
shader (counted from R below: 0x1BD4D0 + 0x6A8 = 0x1BDB78), u32 0, u32
offsets[count]; template records of 0x28 bytes (u32 0, u32 name offset, u32
QB key of the name, rest `UNKNOWN`); then compiled console GPU shaders, one
vertex (magic 0x102A1101) and one pixel (magic 0x102A1100) shader per
technique, 4,804 shaders. Shader header: 0x00 magic, 0x04 region offset, 0x08
region size, 0x0C 0x24, 0x10 constant-table size word, 0x14 literal ranges
or 0, 0x18 shader info, 0x24 hash, path length, path. Shader microcode
semantics: the console GPU's; field list beyond this `UNKNOWN`.

Measured (the one file, 420 templates). All offsets below count from the
end of the offsets table (R = 0x18 + 4 x 420 = 0x6A8); every rule holds for
all 420 templates, 550 pass records and 2,750 technique slots. The offsets
table holds 0x28 x (i + 1) for 419 of the 420 entries; the template records
start right after it.

Template record (0x28 bytes):

| Offset | Content |
| --- | --- |
| 0x00 | 0 |
| 0x04 | name offset (string table) |
| 0x08 | QB key of the name (the key a scene material's shader key names, 8.5) |
| 0x0C | flag word (values 0, 1, 2, 512, 1024, 2048, 9216, 32768, 49153, 66048; meaning `UNKNOWN`) |
| 0x10 | word with 240 distinct values, high byte 2, 5 or 6 (meaning `UNKNOWN`) |
| 0x14 | 0 |
| 0x18 | pass count P (1 to 47; 550 in all) |
| 0x1C | offset of the template's P pass records |
| 0x20 | parameter count (0 to 3; 446 in all) |
| 0x24 | offset of the parameter list; 0xFFFFFFFF when the count is 0 |

Pass records (0x1B8 = 440 bytes each) follow the template records with no
gap, the templates' blocks in template order and back to back (each
template's block is P x 440 bytes). Pass record:

| Offset | Content |
| --- | --- |
| 0x00 | name offset (`Default` in 386 of 550) |
| 0x04 | QB key of the name |
| 0x08 | flag word (5 values: 0x801, 0x4801, 0x14801, ...; meaning `UNKNOWN`) |
| 0x0C | 1 |
| 0x10 | offset of the pass's 0xA8-byte state record (below) |
| 0x14, 0x18 | 0 and 0xFFFFFFFF (501 passes), or 1 and an offset (49; what it points to: `UNKNOWN`) |
| 0x1C | 16 bytes: vertex input usage codes (0 position, 1 blend weight, 2 blend indices, 3 normal, 5 texture coordinate, 6 tangent, 7 binormal, 10 colour), zero after the count |
| 0x2C | 16 bytes: the inputs' usage indices, zero after the count |
| 0x3C | 16 bytes, one per input, zero after the count (meaning `UNKNOWN`) |
| 0x4C | u8 input count, then 3 bytes 0xCD |
| 0x50 | 5 technique slots of 0x48 bytes |

Technique slot (18 u32): 0x00 vertex shader length (the shader's full
length); 0x04 `UNKNOWN`; 0x08 vertex shader offset, counted from the start
of the first shader; 0x0C `UNKNOWN`; 0x10 pixel shader length (0 with no
pixel shader); 0x14 `UNKNOWN`; 0x18 pixel shader offset, from the first
shader, or 0xFFFFFFFF (slot 1 never has one; slots 0, 2, 3, 4 lack it in
the same 4 passes); 0x1C `UNKNOWN`; then five lists, each u32 count + u32
offset of 12-byte entries (a non-zero count always has an offset; a zero count has 0xFFFFFFFF or an offset) (three
u32; meaning `UNKNOWN`): 0x20, 0x28, 0x30, 0x38, 0x40. Lists at 0x38 have
second words 4, 0x10, 0x14 or 0x18 (16,711 entries); lists at 0x40 occur 8
times, all (0x10, 0x10000, 0x10). Every shader offset lands on a shader
start; the vertex shader offset always names a vertex shader and the pixel
shader offset a pixel shader. Which slot the game uses for which render
pass: `UNKNOWN`.

State records (0xA8 bytes, 550): right after the last pass record, back to
back in pass order. Word 0x00: name offset (`P0` in 549, `Pass0` in 1);
the rest: `UNKNOWN`.

Parameter list entry (0x14 bytes): u32 name offset, u32 QB key of the name
(all 446), u32 type (4 in all), two u32 `UNKNOWN`.

Order of the parts after the template records: pass records, state
records, an area of `UNKNOWN` layout, the technique lists, the parameter
lists, the string table, the shaders. String table: NUL-terminated ASCII
names back to back (the names of templates, passes, state records and
parameters, plus names no record points to),
then `0xCD` bytes up to the first shader. Shaders: 4,804, back to back with
no gap (each is region offset + region size bytes long); the file ends with
8 bytes `0xCD` after the last shader.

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
