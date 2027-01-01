# gd08 front-end motion and layout, measured frame by frame (Rock Band 2)

Measured from the original running in Xenia, 2026-12-24 (fresh session, guitar controller). The frames were grabbed from the window at 58-75 Hz; every 2nd grab was kept, which gives about 30-37 frames/s. All pixel values are in the 1280x720 guest framebuffer.

Captures: `~/gd-scratch/gd08/xref/round5/motion/<name>/`. Each frame is `f_<index>_<ms>.png`, and `INDEX.txt` lists every button press in ms from the first frame. Static stills are in `xref/` (round 1) and `xref/round5/tour/`.

**Input latency.** Times below are given "after the press". The press is the moment the button went down. The game's first visible reaction comes about 110 ms later, in every clip. Subtract that latency when you compare with the port's own input time.

## Global rules seen on every screen

- **The focus highlight jumps.** Moving the focus does not tween. The highlight bar and the text colour switch to the new row in a single frame, the first one after the input. This holds for the main menu and its submenus, the song list, the difficulty list and the pause list.
  - Measured on the main menu: QUICKPLAY at y 281 to TOUR at y 322 between two consecutive frames (1024 ms to 1048 ms, press at 936 ms).
- **Footer.** A black band runs at y 657..720 with a light grey rule at y ~655. Labels sit at y ~671: red bar + BACK at x 100..170 on the left, CONFIRM/SELECT/CONTINUE + green bar ending at x ~1172 on the right. When a screen appears, the labels fade in over ~250 ms, for example on the main menu arrival (2022 to 2260 ms).
- **Dialog panels.**
  - What they are: these are the full-width message boxes (song cache, A/V settings, controller help, calibration notice, "You must be signed in", "You will lose all unsaved progress", tour dialogs). Each has a gold ornamental top border, a dark-blue (or dark-red / dark-brown) patterned body, and the message text centred.
  - Leaving: the old panel **falls**. Its top border goes from its rest y down to y 650, behind the footer rule, in about 350..400 ms, accelerating (ease-in).
  - Gap: then the screen is black for about 350 ms.
  - Entering: the next panel **rises** from y 650 to its rest y in about 170..200 ms, decelerating fast (ease-out).
  - Clip: `howto_to_main`, press at 1375 ms. Old border at y 205 starts falling at ~1450 ms and reaches 650 at ~1850 ms. The new panel starts at y 650 at ~2240 ms and settles at y ~295 by ~2420 ms.
  - Rest positions: a confirm dialog's top border is at y ~295..305 and its body runs to the footer rule. A taller message panel, such as the controller help, has its border at y ~205..230.
  - Dialog options are centred at x 640 (YES/NO, SIGN IN/CANCEL), about 36 px apart, with the focused option in yellow (234,234,0).

## Title > main menu

- **Title screen.**
  - The ROCKBAND 2 logo (outline style) spans x 205..1080, y 255..420.
  - "PRESS START" is centred at x 640, y 640..675, in light grey. It is steady: it does not blink while idle.
  - The background is black with slowly drifting coloured tentacle art (blue/green/red/purple).
- **Start press** (`title_to_main`, press at ~2918 ms):
  - PRESS START turns yellow on the next frame (~3030 ms).
  - The logo fades out from ~3030 to ~3570 ms, roughly linearly: logo-region mean 32 > 27 > 21 > 15 > 7 > 2 every 100 ms.
  - PRESS START fades out from ~3200 to ~3570 ms.
  - The whole screen is black by ~3670 ms.
- **Boot dialogs.** On a fresh save, "Searching for Rock Band 2 Song Cache..." appears at ~4900 ms. Then come the song cache, A/V settings, controller help and calibration dialogs, each with the panel fall/rise motion above.
- **Main menu arrival** (`calib_to_main`, CONTINUE pressed at 1385 ms):
  - The last panel falls (1709 to 1900 ms), then black.
  - The main menu **appears complete in one frame** at ~2022 ms: tiger, logo, items, highlight and background. There is no slide and no fade.
  - Only the footer labels fade in, from 2022 to 2260 ms.

## Main menu

- **Static layout** (see `xref/round5/tour/00_main_menu.png`):
  - Tiger art fills the left side, x 0..430, y 0..650.
  - The ROCKBAND 2 winged logo is at the top right, x 640..1100, y 0..215, tilted about -20 degrees.
  - Item texts are left-aligned at x ~392, in a condensed sans with white/grey fill at about 50% opacity when not focused. The focused item's text is yellow (about (230,220,60)).
  - Item text centres: QUICKPLAY y 281, TOUR 322, TRAINING 362, OPTIONS 403, EXTRAS 444, MUSIC STORE 485. That is a pitch of 40.8 px, with text about 33 px tall (y 263..296 for QUICKPLAY).
  - **Highlight bar:** a dark-yellow brushed bar behind the focused row, running from a small bracket block at x ~358..380 to x ~805, y = row centre ±18. The text is drawn over it.
- **Idle:** the background is a **looping video of a live concert**: a blurred stage with lights and crowd, tinted teal/blue (dark teal around (20,60,70)), with occasional brighter stage-light swells (see 7.4-12.4 s in `calib_to_main`). Tiger, logo and items do not move. No idle animation was seen on them in 13 s.
- **Entering a submenu** (OPTIONS, QUICKPLAY, TOUR all do the same; clip `main_options_back`, a pressed at 3900 ms):

  | after press | what happens |
  |---|---|
  | +113 ms (4013) | The chosen item's highlight turns from yellow to **white/grey**: the bar becomes light grey and the text white. The other items stay as they are. |
  | +113..+250 ms | The whole item column **moves up and left and grows**, like a camera push-in: OPTIONS goes from (392..590, y 403) toward the upper left. The tiger slides out to the left, its eye at x ~17 at 4179. The logo leaves at the top. |
  | +310 ms (4212) | The tiger and logo are gone. The column is about 1.3x larger and blurred (depth of field). The chosen item's text is at about x 310..570, y ~294 (from y 403), with its grey bar from x 0 to ~780, and still moving up and left. |
  | +310..+460 ms | The chosen item becomes the **submenu header**: it lands with its text at about x 260..440, y ~240 (OPTIONS), with a long grey brushed bar running from x 0 to ~730 behind it. The old neighbouring items fade out under it. |
  | +460 ms (4362..4462) | The **gryphon art slides in from the right**: it is at x ~900+ at 4362 and at rest at about x 830..1280, y 170..430 by ~4460. |
  | +490 ms (4394) | The 1st submenu item ("GAMEPLAY SETTINGS") appears under the header, already focused (yellow text on a dark-yellow bar). |
  | +660, +700, +800 ms | The 2nd, 3rd and 4th items **unfold** one after another, each sliding down from under the previous row. The rows are orange/brown bars, slightly rotated (about -3 degrees, rising to the right). The cascade is fully settled by ~5000 ms, about 1.1 s after the press. |

- **Submenu layout** (OPTIONS / QUICKPLAY / TOUR):
  - Header word at x ~262..440, y ~225..260, in large white/grey letters with a grey bar from x 0 to ~730.
  - Items under it at x ~285, about 25 px pitch: GAMEPLAY SETTINGS y ~270, AUDIO/VIDEO SETTINGS ~297, MANAGE DATA ~322, CALIBRATION SETTINGS ~347. QUICKPLAY has SOLO QUICKPLAY / BAND QUICKPLAY / TUG OF WAR / SCORE DUEL; TOUR has LOCAL TOUR / XBOX LIVE TOUR.
  - Each item is a dark orange bar with light text; the focused one is a yellow bar.
  - Background: the same concert video, darker.
- **Back from a submenu** (b at 9547 ms in `main_options_back`): the reverse push. At ~9997 ms the main-menu column is shown large and blurred, with OPTIONS (yellow) on a long yellow bar at about y 390 and x 0..780. The main menu is complete again by ~10490 ms: tiger and logo back, OPTIONS focused. That is about 0.9 s.

## Quickplay > song list

- **Into the song list** (`main_to_quickplay_to_list`, a on SOLO QUICKPLAY at 6737 ms). This is a **red flash** transition. Means are over the whole frame:
  - 6899 ms (+160): red enters from the right half (right-half mean 25 vs left 18).
  - 6964 ms: R 118, G 19, B 15.
  - 7050..7085 ms: peak, R 236..240, G 42..49, B 14 (almost solid red).
  - 7118..7193 ms: R 218 > 194 > 95; the red clears from the right first (right 75 vs left 122 at 7118).
  - 7216..7550 ms: black, about 330 ms (R ≤ 25), with a faint red edge on the right.
  - 7620..7820 ms: a second, pale **white-pink flash from the right**: R/G/B 85/63/55 > 189/170/170 at 7754, right half up to 199.
  - 7886..7921 ms: it clears and reveals the song list. Total from press to a settled list: ~1.2 s.
- **Song list layout** (`xref/songlist/`, `gd08_song_list.md`):
  - Header "SELECT SONG" at x 280..500, y 88..118.
  - Sort line "SORTING: (o) BY DIFFICULTY : <category>" at x 280..712, y 128..150, on a light bar.
  - Rows x 478..1048. Row pitch **39.0 px**, row centres y = 168.8 + 39.0 x k (k = 0..11). Highlight bar y = centre ±15 (154..184 for row 0).
  - Album-art panel x 243..476, y 152..385; info panel under it x 243..476, y 386..620.
  - Scroll bar at x ~1052..1060.
  - Footer: CHANGE SORTING centred at x ~650, y 647; NEXT CATEGORY (yellow bar) right at y 647; CHOOSE SONG (green) right at y 675; BACK left at y 675.
- **Moving down** (`songlist_down10_up10`):
  - The highlight jumps one row per press (+39 px) with no tween, at press +100..+110 ms.
  - From the 7th slot (centre y 402.9) on, the highlight stays put and the **list scrolls**. The scroll is animated but very short: the rows move 0 px > ~14 px > 39 px over two kept frames (about 67 ms, 4 game frames). The highlight bar shows on the arriving row during that move, where cy reads 404.1 / 401.9 for one frame.
  - Going up mirrors this: the list scrolls while the highlight stays in slot 2 (y 207.9) until the top is reached, then the highlight moves on to slot 1 (y 168.8).
  - The side panel's art and info change on the same frame as the highlight.
  - A small white arrowhead marker sits on the focused row's bottom edge at x ~765 (the "^v" scroll hint).
- **Choosing a song** (`song_part_diff_loading`, a at 876 ms):
  - The focused row's text flashes white for about 2 frames at ~1298 ms.
  - The CHOOSE DIFFICULTY screen is there by ~1694 ms.

## Part / difficulty select

- **Layout:**
  - Header block "CHOOSE DIFFICULTY" at x 375..912, y 45..100, in large grey-white letters on a dark bar spanning x 240..1280, y 30..165.
  - Song title (caps) at x 372, y ~130 (white, with the last word in italic grey); artist at x 374, y ~157.
  - Fiery tiger art top left (x 0..270, y 0..330); demon mask top right (x 1100..1280, y 0..195).
  - The centre panel is an ornate silver frame at x 553..765, y 178..625 (Quickplay). In Tour the panel sits at x 213..410, y 178..625 and the header shows the character name.
  - In the panel: "Player 1" at y 203; instrument icon disc (r ~58) centred at (659, 290).
  - Choices are centred at x 659: EASY y 393, MEDIUM 432, HARD 470, EXPERT 508 (pitch 38.5). The focused choice is yellow (220,210,40), the others grey-white.
  - The part step shows GUITAR (y ~380, icon above at ~300) and BASS (y ~530, icon at ~455).
- **Motion:**
  - The panel **unrolls downward** from under the header like a scroll: at +820 ms only its top is visible under the header, and it reaches full height by ~+1600 ms (2094..2494 in the clip).
  - On choosing the part, the panel content switches to the difficulty list in place. There is no slide.
  - **White doves** fly across from the left edge to the upper right, over the panel and header. Seen 3.7..6.1 s into `song_part_diff_loading`, and again on the Tour difficulty screen. This is a decorative loop.
  - Background: the blurred concert video in blue.
- **Loading** (`diff_to_loading`): EXPERT is pressed, then the loading screen appears at about +0.4 s: paisley art on dark teal, a tip text at x 230..760, y 330..360, and "LOADING" with a running-guitarist icon at x 270..420, y 640..665. There is a gold ornamental band at the bottom.

## Pause menu

- **Layout** (rest):
  - Blue octopus art fills both sides.
  - Instrument icon disc centred at (450, 120) with "Player 1" at x 497..657, y 98..140.
  - "PAUSED" logo at x 458..795, y 190..255.
  - Items left-aligned at x 457: RESUME y 298, RESTART 345, LEFTY MODE 391 (checkbox x 410..445 before it), NEW SONG 437, QUIT 484. The pitch is about 46.5 px. Focused: yellow (230,230,30); others: white/grey.
  - Footer: RETURN TO GAME (red) on the left, SELECT (green) on the right.
- **Opening** (`pause_open_close`, start at 913 ms):
  - The pause screen **cuts in** at ~1096 ms (+183) with the art, Player 1 and PAUSED already in place. The song HUD shows faintly through at the top right.
  - The items start bunched at the bottom (all at y ~630, overlapping), then **spring up** to their rows with an elastic overshoot. RESUME's centre y: ~630 at 1142 > 315 at 1355 > 301 > 296 > **286 at 1423..1499** (overshoot about 11 px above rest) > then settles back down slowly: 290 at 1645, 293 at 1765, 296 at 1864, rest 298 by ~1900.
  - The lower items arrive later and further apart at first: at 1378 the gaps are larger than at rest, QUIT at y ~520. They compress to the 46.5 px pitch by ~1700 ms.
  - Total: about 0.8 s from the cut to fully settled.
- **Resume:** a on RESUME (4737 ms). The game is back at ~5480 ms; the pause art is gone in one frame. There is **no countdown**: the song continues at once.
- **NEW SONG / QUIT** open the "You will lose all unsaved progress if you continue. Are you sure you want to continue?" dialog (YES / NO, NO focused first). It rises over the dimmed pause screen. Its top border is at y ~295, the text is at y ~380..410, and YES/NO are at y ~540/575.

## Static element table (bounding boxes, 1280x720)

| screen | element | box (x0..x1, y0..y1) |
|---|---|---|
| title | logo | 205..1080, 255..420 |
| title | PRESS START | 535..750, 640..675 |
| main | tiger art | 0..430, 0..650 |
| main | logo | 640..1100, 0..215 |
| main | item text column | 392..670, 263..500 |
| main | highlight bar (QUICKPLAY) | 358..805, 263..300 |
| main | footer BACK / CONFIRM | 100..170 / 1075..1172, 660..684 |
| submenu | header word + bar | 0..730 (bar), 225..262 |
| submenu | gryphon art | 830..1280, 170..430 |
| song list | SELECT SONG | 280..500, 88..118 |
| song list | sort line | 280..712, 128..150 |
| song list | rows | 478..1048, 150..620 (12 rows x 39 px) |
| song list | art / info panel | 243..476, 152..385 / 386..620 |
| difficulty | header | 375..912, 45..100 |
| difficulty | choice panel (Quickplay) | 553..765, 178..625 |
| difficulty | EASY / MEDIUM / HARD / EXPERT | centred x 659; y 393 / 432 / 470 / 508 |
| pause | PAUSED | 458..795, 190..255 |
| pause | items | x 457; y 298 / 345 / 391 / 437 / 484 |
| dialog | top border (confirm) | 0..1280, ~293..305 |
| all | footer band | 0..1280, 657..720 (rule at 655) |
