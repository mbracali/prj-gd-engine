# gd08 camera cuts in normal 3D venues: what the original does (Rock Band 2)

Research spec, 2026-12-27, revision 1.

Question: the port cuts on the song's VENUE track 1:1. For We Got the Beat that is 15 cuts in 20..60 s, with holds of up to 6..8.7 s. An earlier capture of the original, in another venue, looked like about 27 shots at about 3 s each. Does the original add cuts of its own?

**Answer: no.** In a normal venue the original cuts 1:1 on the VENUE track too. For We Got the Beat it made the same 15 cuts in 20..60 s, and the longest hold was 6.4 s. The "about 27 shots" capture fits a **music-video venue**, which cuts on the song's **MV VENUE** track instead (29 cut notes in 20..60 s for this song). The original was measured there too: 28 cuts. Keep the port's rule; it matches.

Confidence tags: **[C]** measured in the original's frames, or read from the disc's scripts. **[I]** inferred.

---

## 1. Capture

- Original Rock Band 2 in native Linux Xenia, Quickplay > Solo, We Got the Beat, guitar Expert, autoplay research patch on (turned off again afterwards). 1280x720 guest frames, scaled to 320x180, recorded continuously at 15 Hz from the difficulty screen (0..115 s).
  - The normal-venue run: `~/gd-scratch/gd08/cam/wgtb2.npz`, plus a full 1280x720 JPEG every 5 s in `wgtb2_full/`.
  - The video_02 run of the same song: `wgtb1.npz`.
  - Contact sheets: `sh0..sh3.png` (every 4th frame). Strips around each cut: `st_a/b/c.png`. Tools: `rec_cam.py`, `cuts.py`, `sheet.py`, `strip.py`.
- **Venue [I]: big_club_08.**
  - Seen in the frames: a club with brick walls and wooden rafters, large bright multi-pane windows behind the stage, a light-bulb letter sign, red curtains, and a bar with a beer bottle in the foreground of the guitarist close-ups.
  - Its venue-intro shot is an exterior of the building at night, with lit windows and patio umbrellas.
  - The name comes from the emulator's memory after the song. "big_club_08" appeared 44 times, against a background of 15..18 for every other venue name. It is not small_club_01 (Charles Pub; compared with the round-5 tour gig frames).
  - Check it against the port's big_club_08 before relying on the name.
- **Song clock [C]:**
  - The first guitar gem is at 9.787 s (chart, tempo map from tick 0). With autoplay, the score first changed between recording frames 22.198 and 22.264 s.
  - So song time = recording time - 12.44 s. Cuts show up one frame later than the score change, so cut times below use -12.49 s.
  - Accuracy: ±0.07 s (one 15 Hz frame).

## 2. Every cut, song 0..70 s (normal venue, big_club_08)

The VENUE column is the nearest VENUE-track note 60 (the cut note in coop play) or text event.

| song s (measured) | VENUE track | what |
|---|---|---|
| -0.04 | (intro) | venue-intro exterior ends. Song starts on a near-black stage: `[lighting (silhouettes_spot)]` at 0.00 |
| 2.16 | | stage lights come up. It is too dark before this to tell whether this is a cut |
| 3.36 | 3.31 | cut |
| 4.16 | 4.14 | cut |
| 4.97 | 4.97 | cut |
| 5.82 | 5.78 | cut |
| 6.62 | 6.59 | cut |
| 7.42 | 7.39 | cut |
| 8.23 | 8.19 | cut |
| 9.03 | 8.99 | cut |
| 9.79 | 9.79 | cut |
| 11.43 | 11.39 | cut |
| 11.62 | - | picture jumps again within the same pick [I: a hard keyframe change inside the shot (blend 0), not a new pick] |
| 12.98 | 12.98 | cut |
| 14.51 | 14.57 | cut |
| 16.17 | 16.16 | cut |
| 16.51 | 16.55 | cut |
| 17.78 | 17.74 | cut, to shot B |
| 18.11 | 18.15 | cut back to the previous shot A |
| 19.38 | 19.36 | cut, to the same shot B again |
| 19.84 | 19.76 | cut back to A |
| 20.97 | 20.97 | cut |
| 21.38 | 21.37 | cut |
| 22.84 | 22.78 | cut |
| 25.85 | 25.78 | cut |
| 26.24 | 26.18 | cut |
| 29.04 | 29.02 | cut |
| 32.11 | 32.06 | cut (32.26 `[lighting (strobe_fast)]` changes the look 0.2 s later, same shot) |
| 33.91 | 33.89 | cut |
| 35.31 | 35.30 | cut (35.51 `[chorus]` / `dischord` relights it, same shot) |
| 40.18 | 40.17 | cut (a lighting change at about 40.4, same shot) |
| 41.98 | 41.97 | cut |
| 48.38 | 48.37 | cut, after a **6.40 s** hold |
| 51.64 | 51.64 | cut |
| 55.71 | 55.70 | cut |
| 56.91 | `[do_directed_cut directed_vocals_cam]` at 58.13 | directed shot starts **1.22 s before** its event (its zero_time pre-roll). It runs on through 58.13 |
| 61.18 | 61.16 | cut (61.36 `[chorus]` relights it) |
| 63.44 | 63.36 | cut |
| 65.04 | 64.96 | cut |
| 66.04 | 65.96 | cut, shown for 1..2 frames, then replaced: |
| 66.11 | `[do_directed_cut directed_bass]` at 67.76 | directed shot starts **1.65 s before** its event |
| 67.84 | 67.76 | the directed shot ends, and a new shot is picked at once |
| 69.44 | 69.36 | cut |

- Cuts 20..60 s: 20.97, 21.38, 22.84, 25.85, 26.24, 29.04, 32.11, 33.91, 35.31, 40.18, 41.98, 48.38, 51.64, 55.71, 56.91. That is **15**, the same as the port.
- Holds 20..60 s (s): 0.41, 1.46, 3.01, 0.39, 2.80, 3.07, 1.80, 1.40, 4.87, 1.80, **6.40**, 3.26, 4.07, 1.20, then 4.27 to 61.18. Median about 1.8 s.
- 70..100 s: every cut again sits on a VENUE note 60 (77.2, 80.4, 83.5, 86.7, 88.3, 89.9, 91.5, 93.3, 96.4, 98.0, 99.6), with no extras.
- Cuts land within 0..0.1 s of the note. The script reads the track 1/8 beat early (start_offset -0.125 beat). That is inside the measurement accuracy.

## 3. Music-video venue, same song (video_02)

- Cuts measured 20..60 s: **28** (from the 15 Hz run, first-score sync: song = recording - 10.23 s): 20.97, 21.37, 22.57, 23.64, 25.78, 29.03, 32.25, 32.77, 33.17, 33.57, 33.90, 34.43, 34.83, 35.70, 37.37, 38.10, 38.43, 40.57, 42.37, ...
- The MV VENUE track's note 60 in 20..60 s: **29**. They include the 0.4 s run 32.26..35.51 and 58.13..60.56, and `[do_directed_cut directed_guitar]` at 35.51.
- After about 33 s the measured times drift late against the chart, because GPU traces were taken during that part of the run and stalled the emulator. The count is not affected.
- So a music-video venue really does cut about twice as often as a normal one for this song. That fits the earlier "about 27 shots, about 3 s holds" observation.

## 4. The rule (disc scripts, confirmed by the cut list) [C]

- **Which track:** in coop play (Solo Quickplay is coop), the camera parser reads note **60** on the track named `VENUE`, or on `MV VENUE` when the venue is a music-video venue.
  - In head-to-head modes it reads note 12 on the instrument track instead.
  - Each note 60 asks the world for a new shot (pick_new_shot). Focus notes 61..64 and 70..73 on the same track only set the flags that the pick uses. They never cut.
- **The pick is refused while a hold is active:** it only happens when the current beat is past a "next camera beat" mark and picking is not disabled.
  - A directed cut sets the mark to now + (shot min_time + shot zero_time) / 30 s.
  - A non-directed shot reaching its end sets the mark to now + 2 beats. The shot's last frame holds, and a note 60 within those 2 beats is skipped.
  - A directed shot reaching its end picks a new shot at once. That is the 67.84 cut above.
- **Directed cuts:** a VENUE (or MV VENUE) text `[do_directed_cut <category>]` (or `do_optional_cut`) finds that category's shot.
  - It is started **zero_time frames (30 a second) before the event**, plus 1/8 beat.
  - If the category has no shot, it is a plain pick instead.
  - There is a per-song limit on directed cuts (MAX_DIRCUTS); the categories in FREE_DIRCUTS do not count toward it.
  - Measured pre-rolls: 1.22 s (directed_vocals_cam) and 1.65 s (directed_bass). Check them against those shots' zero_time in big_club_08.
- **No other cut source:**
  - There is no auto-cut after a maximum time. A 6.4 s hold on one shot was observed.
  - There is no cut on `[verse]` / `[chorus]` / `[lighting ...]`. Those relight the current shot, and that can look like a cut in a quick count (32.26, 35.51, 40.4, 61.36 above).
- **Repeats:** a pick can return to the shot that was showing before the last one (A, B, A, B, A at 17.78..19.84 s). Within a category, only the "not used yet" bag and the flags stop a repeat. Do not add a "never the previous shot" rule.

## 5. What the port should do

- Nothing new for the cut cadence in normal venues: VENUE note 60, directed cuts with their zero_time pre-roll, the min_time hold, and the 2-beat hold after a non-directed shot ends. That is what the original does, and the 20..60 s cut list matches the port's 15 cuts.
- Make sure that music-video venues use the MV VENUE track (the port's code says it does) and that the directed cuts there come from MV VENUE's own texts. For this song those are `directed_guitar` at 35.51 and `directed_guitar_cls` at 74.04, not VENUE's `directed_vocals_cam` / `directed_bass`.
- If a port capture still shows fewer shots than the original, compare per venue type first: normal venues, VENUE track; video venues, MV VENUE track.
