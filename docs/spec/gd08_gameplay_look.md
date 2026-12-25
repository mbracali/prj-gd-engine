# gd08 gameplay screen: what is where (Rock Band 2, 1 player, guitar Expert)

> **Time correction (12-23):** every song time in this note and in the capture labels (`xref/play/*_<ms>.png`, `INDEX.txt`) is **1.035 s too large** after the song's first tempo change (~5 s): the chart used to time them skipped the MIDI's tick-0 tempo (413793 us/beat) and assumed 120 BPM up to tick 5760. True song time = label - 1.035 s (e.g. the first Expert guitar gem is at 9.787 s, not 10.822; the track turns red at ~13.73 s, not 14.76).

Measured from the original running in Xenia, 2026-12-23. Song "We Got the Beat", Quickplay > Solo, Expert, played perfectly (autoplay, 482/482, 100 %, 5 stars, 68,877). All pixel values are in the 1280x720 guest framebuffer (x right, y down). Reference frames with their measured song times: `~/gd-scratch/gd08/xref/play/` (`INDEX.txt` explains the clock). Whole-song frame sets at 10 fps with song times: `~/gd-scratch/gd08/xn/run2/frames.txt` (guitar) and `run5fail/frames.txt` (failing). Song times are +-0.02 s for guitar.

- **Layout.** One track, centred on x = 640, rising from the bottom edge to a far end at y ~282. Crowd meter top-left. Score box and stars top-right. The Overdrive meter, the "now" disc and the multiplier badge sit on a rail across the bottom of the track. There is no other HUD: no song title, no streak counter, no progress bar.
- **Track shape.** The track is symmetric about x = 640. Its edges are straight lines in screen space. Left edge: x = 479 at y = 400, 458 at y = 450, 438 at y = 500, 417 at y = 550, 381 at y = 640, 370 at y = 660, 356 at y = 700. That is a slope of about 0.41 px in x per px in y. The right edge mirrors it (x = 1280 - left). Width: about 322 px at y = 400, 446 at y = 550, 568 at y = 700. The far end fades to transparent over about 20 px around y = 282, where the track is about 230 px wide (x ~527..753). The track surface is dark and translucent, so the venue shows through it. Thin bright bar lines cross it, and faint lane lines run along it.
- **Strikeline / fret buttons.** There are five button boxes. Their centres are at y ~595, and the boxes span y ~583..607. Box x ranges (centre): green 408..497 (452), red ~500..590 (545), yellow ~593..686 (640), blue ~690..780 (735), orange ~783..870 (827). A gem is visually centred on its button at its chart time: the frame at song 29.839 has the red gem of the 29.852 note centred on the button. At 1x..4x the gems near the strikeline move down the screen at about 500-550 px/s (measured from chord spacing: 0.2 s = ~110 px at y 520..630).
- **Hit feedback.** When a gem is hit, the button flares in the lane colour: a white-hot centre and coloured sparks that fly up and to the sides. The flare appears in the first game frame after the chart time and lasts about 0.1 s. Missed gems do not stop: they slide on through the buttons and off the bottom of the track. There is no flame and no "miss" mark.
- **Overdrive gems.** Gems in an Overdrive phrase (chart pitch 116) are silver-white with gold rims instead of their lane colour. Both their sustain lines and the normal sustain lines are drawn as thin bright lines in the gem colour.
- **Crowd meter.** A vertical glass tube, outer box x 84..106, y 209..510. Ticks at y 313 and y 410 split it into thirds. The fill rises from the bottom. Fill colour (median RGB): green (91,254,90) with the top above the upper tick, yellow (219,214,60) between the ticks, orange (219,106,49) just below the lower tick, and darker red (212,51,47) to (252,28,28) near the bottom. The instrument icon, a 32 px circle, starts at (124,212). It rides the fill top as a needle: white/black when healthy, red when in danger. When played perfectly the fill stays full (green to y ~213).
- **Danger / red track rule (measured).** In the fail run nothing was played from the first note at 10.822. The meter top fell steadily at about 35 px/s, about 11-12 % of the tube per second. That is about 2.2 % of the tube per missed gem (36 chords missed before failing). Timeline:
  - The meter starts at y 267, about 81 % full.
  - At ~12.4 s the fill top crosses the upper tick and the fill turns yellow.
  - At ~14.9 s the top crosses the lower tick (y 410). The fill turns orange-red and, in the same frames, the whole track turns red: a red tint over the track surface (track pixels go from about (0,47,47) over a cyan background to about (52,19,7)). The red fades in over 0.3 s (14.76 -> 15.06).
  - The track stays red while the meter is in the bottom third.
  - The meter is empty at ~17.9 s. The song then fails: the picture cuts to grey TV static, the track drops away, and the meter stays with its red needle at the bottom. After that comes the "SONG FAILED / We Got the Beat / 10% complete" menu.
  - Played perfectly, the track is never red.
- **Score box.** A dark rounded bar (fill RGB about (23,23,23), light rim) at x 1006..1213, y 32..69. The score is right-aligned in white (244,244,244) digits about 28 px tall, with a comma thousands separator ("33,393").
- **Stars.** Five 30 px circles centred on y = 90, at x = 1025, 1067, 1108, 1150, 1193. An earned star is a white star on a black disc with a white ring. The next star is a dark grey disc that fills a yellow progress arc around its rim. Scores seen in the perfect run: 3 stars by ~20 s, 4 by ~60 s, 5 at the end.
- **Overdrive meter.** The fill runs inside the bottom rail, from x ~383 to ~902 (about 519 px; the centre disc covers x ~603..677). Fill colour (251,210,70). Each completed Overdrive phrase adds 25 %: the right edge was at x 508 after phrase 1, 25 % (song 20 and 30 s), and passed under the disc after phrase 2 (40 s). The meter is ready to deploy at 50 %. Select was pressed at song ~41.30 with 50 %. The white deploy flash is in frames 41.28-41.38. Overdrive was active 41.38 -> 51.07 (9.7 s): 50 % plus 25 % gained during it = 75 % lasted 9.7 s at ~150 BPM, so a full meter is about 32 beats. During Overdrive the track surface turns bright yellow with a gold ornamental pattern and yellow light streaks along the lanes. The multiplier doubles (4x -> 8x).
- **Multiplier and "now" disc.**
  - The disc is a white/silver hub, about 75 px across, centred on (640,655).
  - Streak progress is shown inside the disc as a white pie wedge growing clockwise. The disc is fully white at 4x.
  - Badge to the right of the disc: x ~670..750, y ~656..687, with white digits and a small "x".
  - 1x: no badge.
  - 2x and 3x: dark grey/black badge.
  - 4x: blue badge (9,34,118).
  - 8x (Overdrive): silver/white badge (171,171,181) with blue digits.
  - Perfect play reached 2x at ~12.8 s (10 notes), 3x by ~15 s and 4x at ~16.7 s (30 notes), so the multiplier steps up every 10 notes.
- **Camera.** The venue look is random per Quickplay play.
  - The guitar and fail runs got the stylised "poster" look: flat two-tone silhouettes of the band over solid colours (yellow, cyan, magenta, green). The drums run got a normal 3D club.
  - Cuts are hard cuts on bar lines. In the dense burst (`guitar_burst_*`, 24.98..28.98 s) there are cuts between 25.18 and 25.28 and between 26.78 and 26.88. Those are the bar lines at 25.21 and 26.81, 1.6 s = 4 beats apart.
  - Frame-difference peaks over the whole song give a median cut interval of 2.5 s in the 3D venue (drums run) and 1.4 s in the poster venue. The poster venue's lighting and strobe changes also count as peaks, so 1.4 s is an upper bound on the cut rate.
  - The chart's VENUE track asks for directed cuts at 59.17 (vocals), 68.79 (bass) and 111.77 (duo guitar).
- **Song timeline (chart, s).** Music start 6.0, first Expert guitar gem 10.822, sections every ~12.9 s (verse_1 23.61, chorus_1 36.54, ...), last gem 155.28, music_end 156.09, end 160.14. The perfect run's last gameplay frame was at ~163.4. Then the screen goes black (~164.2) and shows the results: song title, score with 5 stars, "Player 1 / EXPERT 100% / 482 NOTE STREAK".
- **UNKNOWN.**
  - Exact gem sizes and per-lane colours along the track.
  - Bass/drums HUD differences (frames are in `xref/play/bass_*`, `drums_*`; the drums track has 4 pad lanes plus a full-width orange kick bar).
  - Vocals (no microphone in Xenia).
  - The exact crowd-meter gain on hits and loss per miss for each difficulty. Next step: a partly-played run, with a bot that skips every Nth note.
