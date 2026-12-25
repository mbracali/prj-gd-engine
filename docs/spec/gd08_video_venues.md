# gd08 music-video venues (world/video/video_01..04): how the band looks (Rock Band 2)

Measured from the original running in Xenia, 2026-12-24. Quickplay > Solo Quickplay, guitar Expert, autoplay. All pixel values are in the 1280x720 guest framebuffer. Captures: `~/gd-scratch/gd08/xref/round5/video_0N_run1/` (one frame every 0.5 s; `INDEX.txt` gives each frame's song time). The song times there use the full tempo map, so they need no 1.035 s correction.

**Xenia artifact.** Character skin (faces, arms, hands) renders as noisy rainbow stripes and speckle in every venue, including normal clubs. This is an emulator texture bug. Do not copy it. Clothes, hair and instruments render correctly.

## Which songs go to which video venue

- A Quickplay song whose songs.dta entry has `(video_venues (video_0N))` plays in that venue about half of the time. The rest of the time it plays in a normal 3D venue. config/modes.dta has `(use_video_venues_from_songs TRUE)` for Quickplay and FALSE for head-to-head. Retry results this session:
  - Today: 1 normal club, then video_02.
  - So What'cha Want: 2 normal venues, then video_01.
  - Hungry Like the Wolf: video_03 on the first try.
  - That's What You Get: video_04 on the first try.
- Songs among the 20 that a new save lists:
  - video_01: So What'cha Want
  - video_02: Today, Rebel Girl, We Got the Beat
  - video_03: E-Pro, Hungry Like the Wolf, Pretend We're Dead, Cool for Cats
  - video_04: Drain You, Hello There, That's What You Get
- The "poster" look in the earlier gameplay captures (`xref/play/`, We Got the Beat) is video_02.
- Tour forces these venues for its BWT video gigs (tour_world.dta):
  - Tour gigs: `tour_am_video1` = White Wedding @ video_01, `video2` = We Got the Beat @ video_02, `video3` = Spoonman @ video_03, `video4` = Everlong @ video_04.
  - Buzz required: video1 355, video2 80, video3 480, video4 970.
- Camera: the camera track is `MV VENUE`, not `VENUE` (midi_parsers.dta: `{if_else {in_video_venue} 'MV VENUE' VENUE}`). Hungry Like the Wolf's MV VENUE track has 120 cuts (note 60). The directed cuts start with `[do_directed_cut directed_guitar_cls]` at 3.31 s.
  - Cut times in the first 30 s: 4.25, 5.68, 7.56, 9.44, 11.32, 15.09, 19.33, 20.27, 21.21, 22.15, 24.50, 25.44, 26.38 s.
  - Notes 61..64 (one or two per cut) pick the member who is in focus.
- There is no crowd in any video venue. There is no club geometry either: the background is either a flat colour field, a white studio room (video_01), or black with drawn line art.

## Common to all four: the intro

- The loading screen is the usual one: a paisley background, a tip line, and "LOADING" with a running figure at the bottom left. It ends at about song -3 s.
- Next comes a **film-leader countdown** on a near-white screen:
  - It is pale blue-white, brightest at the centre.
  - Concentric pale-blue rings sit around the centre, with a black cross-hair (one horizontal and one vertical full-screen line).
  - A black sweep line rotates around the centre.
  - A large black digit sits in the middle, about 130 px tall, centred near (800, 90) in a quarter-scale montage, so about (640, 360) at full size.
  - A "4" was on screen at song -2.8 s in three runs. A "5" and a "3" were seen in the full-rate run, which stalled during loading.
  - The normal 3D venue intro (Today in the small club) has **no** countdown. It shows the "Player 1" card over the band at once.
- At about song -0.4 s the screen is black.
- From song 0, the track slides up with the "Player 1" guitar badge. The song title and artist show top left at (20..90, 205..215 at quarter scale), so about x 85, y 100 at full size, as in normal venues.
- The first band shot appears 0.5..1.5 s later.

## video_01: white studio room (So What'cha Want)

- **Background:** a seamless white/grey photo-studio cyclorama with a strong dark vignette toward the corners.
  - The floor is light grey with black cables lying on it.
  - Props: amp stacks and road cases (dark grey/black), a drum kit with black shells, white heads and brass cymbals, and mic stands.
  - Median colours outside the HUD are neutral greys only (R=G=B): (112)18%, (144)13%, (80)13%, (176)6%. Close-ups add near-black (16)12%.
- **Band:** fully lit 3D characters in normal colours, with the usual outfits, hair and instruments. Their shading is not changed. The look is high-key: the room around them is desaturated and neutral, so the characters' colour stands out.
- **Framing:** many close and medium shots: guitarist from behind and over the shoulder, singer with the mic, drummer from above.
  - The wide shot at song 2.2 s shows the whole band small in the white room. Members are about 90-140 px tall, spread across x 60..1000.
- **Post effects:** none strong. There is a soft bloom and a vignette, and no colour remap.

## video_02: two-tone poster (Today, We Got the Beat)

- **Look:** flat two-tone posterisation. Every frame is made of 2..4 flat colours with a paper/halftone grain.
  - The band is drawn as **dark green flat silhouettes** with lighter inner detail areas. These are real 3D characters reduced to two tones. They are not 2D cut-outs: they animate and the camera moves around them.
  - The background is one flat colour field per shot, often with large decorative swirl/spiral shapes in a second colour.
- **Palette measured** (median of the largest colour clusters, outside the track and HUD):
  - Navy shot (song 4.56): background (40,50,84) 43%; band khaki (143,144,103) 14% and (118,119,84) 11%.
  - Cyan shot (song 12.06): background cyan (0,203,205) 26%, (0,179,182) 23%, (0,148,148) 15%; band khaki/green (112,122,78) 7%.
  - Yellow shot (song 17.07): background (177,179,36) 20%, (147,150,28) 18%, (201,206,42) 15%; band dark green (0,102,42) 9%.
  - Other shots use dark teal (0,80,80)/(0,48,48) with green (0,112,48), and dusty rose (144,112,112) with dark green.
- **Two colour pairings alternate:**
  - Light band on a dark background: khaki on navy at song 4.6 and 24.6.
  - Dark-green band on a saturated background: cyan or yellow.
- At song 2.06 (the intro wide shot) the whole frame is cyan with the band as darker cyan silhouettes. Members are about 100-150 px tall across x 80..1000.
- **Framing:** big close-ups of heads and guitars that fill half the frame, mid shots of the drummer, and wide shots of the whole band.
- **Post effects:** the posterise/colour-map look and the paper grain. No glow.

## video_03: neon primaries with RGB echo (Hungry Like the Wolf)

- **Look:** hard posterisation to pure primaries over black.
  - The band is drawn in **saturated flat colours**: red (234,0,0), cyan (0,234,234), blue (0,0,234), yellow (254,254,0), magenta (254,0,254), green.
  - Characters carry **offset RGB ghost copies**: the same figure repeated 2..3 times to the side, each in a different primary. This is clearest in the three-member wide shots at song 21 and 59, where it reads as three coloured duplicates.
- **Backgrounds:**
  - Mostly black (0,0,0): 65..89% of the frame in dark shots.
  - Thin **neon line art** on the black: blue (0,0,~200) and red wavy outlines and grid lines, plus green perspective lines.
  - Some shots flood the whole frame with one colour:
    - pure red (254,0,0): 89% at song 25.06
    - pure green (0,248,0): 84% at song 33.06
    - blue gradient (0,0,112..208) at song 41.06
  - On a flooded shot the band is drawn in a contrasting primary, for example a magenta or yellow band on red.
- **The intro shot** (song 4..5 s) is a white-hot, blown-out RGB-split image ("video glitch") of the guitarist. It fills the screen in white with cyan/magenta/green fringes.
- **Framing:** extreme close-ups (sunglasses, faces, hands) alternate with wide shots of all members. Drums are shown as kit silhouettes in blue/orange/green.

## video_04: colour-banded trails (That's What You Get)

- **Look:** 3D characters with a high-contrast, ink-like "photocopy" treatment.
  - Faces and arms are white with black detail.
  - Clothes keep their colours, saturated: orange/red/pink hair, blue/green clothes.
  - Each character leaves **concentric colour-banded echo trails**: 4..8 stepped outlines spreading out from the silhouette, like a slit-scan or contour trail.
- **Background:** varies per shot:
  - black (0,0,0): 72..79%
  - salmon/peach gradient: (254,140,112) 25%, (254,116,77) 20%, (254,164,149) 11%
  - strong yellow/orange: (254,250,75) 23%, (254,237,55) 19%, (237,182,12) 14%
  - green and blue blobs
- On a black background the trails are red/blue/purple bands. On salmon they are pink/red. On yellow they are orange/yellow.
- **The intro wide shot** (song 2.2 s) shows the band small on black, with salmon-coloured duplicated silhouettes (echo copies) of the members lined up to the left and right. Members are about 110-150 px tall.

## What the port must show (summary)

- In every video venue **the band is visible in every shot**. The band is the only subject. There is no crowd and no stage geometry, except video_01's studio room and props.
- video_02, video_03 and video_04 replace the lighting with a full-screen colour treatment:
  - video_02: two-tone posterise with paper grain, one flat background colour per shot.
  - video_03: primary-colour posterise, RGB-offset duplicates, black with neon lines or a solid primary flood.
  - video_04: ink look with stepped colour echo trails.
- video_01 is a normally lit 3D band in a white studio.
- The background colour or treatment changes on the MV VENUE camera cuts: about every 1..4 s, 120 cuts in Hungry Like the Wolf.
- The track, HUD, score box and crowd meter draw over the venue exactly as in normal venues.
