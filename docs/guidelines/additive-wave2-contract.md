# Additive Music — Wave 2 contract (gd03, gd04, gd05)

Extends the GH1↔GH2 additive-songs feature (play another installed game's songs
inside a host) to three more games, each as a **full member**: a **source** (its
songs playable in every other member) and a **host** (it can play the others'
songs). Pool after this wave: GH1 (gd01), GH2 (gd02), Rocks the 80s (gd03),
GH3 (gd04), Rock Band 1 (gd05).

This doc is the single source of truth. Follow it exactly so the five games stay
consistent. Reference implementation on this branch: `gd-engine-core/gh1`,
`gd-engine-core/gh2`, `gd-game-02/engine/src/game/foreign_songs.{h,cpp}`,
`gd-game-01/engine/src/game/foreign_songs.{h,cpp}`, `*/ui/custom_songs_panel.*`.
Memory: `additive-songs-mod` (full design), `additive-band-anim-todo` (the band
limitation we deliberately match, not fix).

## Scope decided by the owner
- **Full mutual cross-play** among all five.
- **Band/venue matched to GH1/GH2 as they ship today**: foreign song gets a real
  venue + the band present/animating from the shared MIDI; the exact guitarist
  fretting/strum stays the known deferred limitation. Do NOT attempt the anim-track
  remap — out of scope.
- **Cross-game discs only** (the actual GH/RB discs the player owns). External
  Clone Hero/YARG file formats remain a later wave — out of scope.
- **No launcher version bump.** Authorship: commit as the owner, **no Claude
  co-author/footer**. Everything in English.

## 1. Each new game provides a core reader: `gd-engine-core/<area>/`
Areas: gd03 → `gh1enc` (ns `gd::core::gh1enc`), gd04 → `gh3` (ns `gd::core::gh3`),
gd05 → `rb1` (ns `gd::core::rb1`). Public header `include/gd/core/<area>/reader.h`
is the ONLY thing a host includes and must be **C++17-clean**. Mirror gh1/gh2 byte
for byte in shape:

```cpp
namespace gd::core::<area> {
struct SongMeta { std::string id, name, artist, venue, character, guitar;
    int animTempo=1; std::vector<float> pans, vols; std::vector<int> cores;
    std::map<std::string,std::vector<int>> tracks;  // instrument->channels (if known)
    float previewStartMs=0, previewEndMs=0; };
struct NeutralGem {...};  struct NeutralPhrase {...};
struct NeutralDifficulty {...};  struct NeutralBeat {...};
struct NeutralChart { std::vector<NeutralDifficulty> difficulties/*size 4*/;
    std::vector<NeutralBeat> beats; float endMs=0; bool ok=false; };
class AudioStream { virtual int channels()/sampleRate()=0;
    virtual uint64_t lengthFrames()=0; virtual void decode(float*const* out,int frames)=0;
    virtual void seek(uint64_t frame)=0; };
class Disc { static std::unique_ptr<Disc> open(const std::string& discPath); // nullptr if not this game's disc
    const std::vector<SongMeta>& songs() const;
    std::vector<uint8_t> rawMidi(int index) const;
    NeutralChart loadChart(int index) const;
    std::unique_ptr<AudioStream> openAudio(int index) const; };
}
```
- `open()` MUST return nullptr (not crash/throw) when handed another game's disc —
  the host tries readers by game id, so a wrong disc must fail cleanly.
- Promote the readers from the game's OWN `engine/src` (it already parses its disc
  to play it), COPY into `gd-engine-core/<area>/src`, wrap in the namespace so the
  host's identically named types don't clash. Keep `vols` in the game's native unit
  and document it (GH1 linear, GH2/GH3/RB dB) — the host converts.
- `vols` unit note per game REQUIRED in the header comment.
- Audio decoded to float in `AudioStream`. gd05 mogg = Ogg Vorbis (stb_vorbis, like
  gh2, NO FFmpeg). gd04 FSB/XMA: decode via the game's existing audio path; keep the
  core area self-contained (no dependency back into gd-game-04).
- Register the area in `gd-engine-core/CMakeLists.txt` with its own
  `add_subdirectory(<area>)` line (append only — do not reorder existing lines).

## 2. Each new game becomes a host (its own folder only)
Add `game/foreign_songs.{h,cpp}` modeled on the matching reference:
- gd03 host → **gd01** reference (VGS-only mixer → transcode foreign float →
  44.1kHz → PS-ADPCM VGS bytes → VgsStream; see gd01 `foreign_songs`).
- gd04, gd05 hosts → **gd02** reference (mixer takes any AudioSource → wrap the
  reader's AudioStream directly).
Structure `openForeignSongs(extra, lib)` as a **dispatch on game id** so adding a
source is one case:
```cpp
for (auto& [gameId, path] : extra) {
    if (gameId == "gd-game-01") tryOpen<gd::core::gh1::Disc>(...);
    else if (gameId == "gd-game-02") tryOpen<gd::core::gh2::Disc>(...);
    // integration (supervisor) adds gd03/gd04/gd05 cases here
}
```
For THIS wave, each new host only needs to open the sources that exist on the
branch now: **gd-game-01 (gh1) and gd-game-02 (gh2)**. The supervisor adds the
other new sources at integration. Make the dispatch trivially extensible (one
case per source; `ForeignLibrary` holds a tagged entry per disc with the source
kind, so loadForeignChart/Audio/Midi switch on the kind).
- Wire into the game's `loadData`/`loadSong` exactly as the reference does
  (append foreign SongInfo; branch loadSong on `foreign()`).
- Assign each foreign song a real native venue + character/band/animTempo
  (round-robin a native song's), per the reference — NO "battle"/empty venue.
- Provide `loadForeignMidi` so the band animates from the shared MIDI.

## 3. Custom Songs overlay in the new host
Port the game's existing overlay pattern: gd02 uses PanelObj+PortDraw
(`custom_songs_panel`); gd01 uses NativePanel+SelectHost. Open it with the yellow
fret on the quick-play song-select screen; list shared games as collapsible
folders; selecting a song sets it and goes to the difficulty screen → normal flow.
Match whichever UI stack the host game already uses.

## 4. Build + verify (RAM-bounded — STRICT)
- Build ONLY your game's devv module target, at **`-j2`**. Do NOT build the
  launcher, other games, or any AppImage — the supervisor does the bundle.
  Siblings may be compiling; -j2 keeps total load safe (the repo has died from
  unbounded parallel builds before).
- Headless verify your host plays a foreign song end to end, e.g.:
  `SDL_VIDEO_DRIVER=offscreen ./<game> <own.iso> --extra-disc gd-game-02=<gh2.iso> --song gh2_<id> --difficulty 3 --autoplay --no-fail`
  and a mid-song screenshot if the game supports it. Prove: song lists, chart
  loads, audio plays, band+venue present.
- Report back: files added/changed, the exact verify command + its result, the
  reader's `vols` unit, and anything you could NOT verify. Do not claim done for
  anything you did not actually run.
