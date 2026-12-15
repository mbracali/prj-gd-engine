# gd07 play-and-list (Step 1) - ours vs original

Original only captured up to the instrument screen (no guitar/drum/mic device in Xenia); rows marked "ours only" could not be compared.

| Item | What the player sees | Capture original / ours | Visibility (3/2/1) | Cost (S/M/L) |
|---|---|---|---|---|
| #219 Career song pick -> static screen | After choosing a gig, an empty cork-board/poster (brick wall, red + blue pins) stays forever; no loading, no venue, no song. Audio keeps going. flow stays `uistate_gameplay` (91.6 s), no "venue preload"/"song request" log line, render 60 fps (not a hang) | orig: not capturable (no instrument) / ours_c2_86000..135000, career2.log | 3 | M |
| #207 Career softlock on logo screen before first song | Same career path: gig_posters -> loading_flipbook -> play_song -> gameplay shows the empty poster board; soft-lock, Start returns to menu | orig: not capturable / ours_c2_* | 3 | M (same cause as #219 career) |
| #219 Quickplay image freezes while audio continues | NOT reproduced on Vulkan+venue here: About a Girl loads z_Frathouse, venue+band+highway render, 59.7-60 fps, fail screen and restart work (qp.log) | orig: n/a / ours_qp_56000..105000 | 3 | S (needs reporter's GPU/log; ask for GD07_LOG) |
| Main menu bottom prompt | Extra "GAMEPADS" button (yellow) next to SELECT; original shows SELECT only | orig_t80 / ours_menu_33800 | 1 | S |
| Main menu item 4 | Ours "ONLINE", original "Xbox LIVE" | same | 1 | S |
| Main menu lighting | Original stage lights are blue/white/purple cycling, ours red; crowd/fire similar (probably time phase) | same | 1 | S |
| Band Career (Single/Band/Training > Band) — NOT A BUG (card 4 research: original also refuses 1 player; the 2.5 s loop was our bot pressing confirm). Left: 3 missing controller/mic natives pick the popup text (S) | Selecting BAND loops uistate_group_play <-> generic_alert_popup every 2.5 s, no way forward (fresh profile) | ours_qp.log (first attempt) / orig: not captured | 2 | M |
| Instrument screen | Original greys out unavailable instruments and warns for guitar/mic; ours selectable (keyboard) - behaviour w/o controller differs | orig_qpA2/qpB4 / ours: setlist reached with keyboard | 1 | S |
| Load times | Boot to main menu ~34 s (movies not skippable except by key); career "create rocker" 3-4 s screens with 26 fps dips (flow switches) | ours logs | 1 | M |
| Missing loading-screen images | log: `LOADINGSCREENS/*.img.xen not on the disc` for every state (mainmenu, play_song, gameplay, etc.) | ours logs | 2 (loading backdrops likely blank) | M |
| GD07-015 main menu background | Seen: stage, speakers, crowd, fire, band backs all draw in ours (matches original layout); only light colour/phase differs | orig_t80 / ours_menu_33800 | 1 (looks resolved) | S |
| GD07-010/011/012/014 | Not seen in screens driven this pass | - | - | - |
| Create-a-Rocker screens black (wave 13) | Gender/genre/customize: right half black, no rocker, no soundcheck room; brief black frame genre->customize | orig_career_select_rocker / tester2/shots/f_52000..60000 | 3 (every new player) | M |
| Hub band too dark (wave 13) | Character hub (VIP lounge): band drawn near-silhouette vs the lit original | orig_* / tester2/shots2/k_70000 | 2 | M |
| Controller natives follow-up (wave 13) | Card 8 overrides the disc scripts is_regular_controller / controller_has_headset / get_num_mics_plugged_in with natives (should run the scripts + their low-level natives); IsGuitarController still true for every slot incl. keyboard | card8/evidence.txt | 1 | S |
| --walktest keyboard fails at uistate_select_controller (pre-existing, before and after card 8) | keyboard-only player flow through Select Controller | card8 logs | 2 | S |
| Career gig board poster art missing (owner, 2026-12-15) | Gig posters on the wall (Phi Psi Kappa, Twisted Orchid, Bone Church...) draw as plain grey/white cards; original shows the printed poster art and frames | orig_career_gig_board / tester/shots_career_single/career_posters_again_uistate_gig_posters.png | 3 | M |
| Band arms twisted / inside out (owner, 2026-12-15) | During songs a band member's arm sometimes bends the wrong way or twists (seen in our test runs); see memory note on IK hand jitter (GD07_ARMLOG) | orig_qp_song_* / ours walk captures | 3 | M |
| Bloom check (owner, 2026-12-15) | Check that bloom/glow on stage matches the original (GD07-023 says weaker bloom/DOF) | orig_qp_song_easy, orig_career_song1-3 / ours same song | 2 | M |
| Frathouse stage lamp halos — Blocked (cards 16, 16c, 16e, 12-15) | Original halos half 56-59 / 10% 99-103 px; ours ~11-17 / 12-39 after the screen-space flares. All housing items are plain "Flare", alpha fade off, occlusion not the cause; spec math gives a small halo. Two rounds with no match: next check the reference first (light state/Star Power/song time of orig_qp_song_easy vs ours), then where the original sets the flare material colour. Card 16e patch kept in ~/gd-scratch/gd07/card16e/venue_view_card16e.cpp (not applied: dims flares 30%) | orig_qp_song_easy / card16e/frat_before_after.png | 2 | M |
| Menu rockers ~15-19% darker skin (12-15) | Room matches; only the character is darker; the character isn't drawn into our bloom/glow pass (card 22) | card22/card22_side_by_side.png | 1 | M |
| Drummer arms not moving (owner 12-15, song Dammit) | Drummer's arms stay still while drumming | ours: owner's run / orig: needs capture | 3 | M |
| Character self-shadows very low resolution (owner 12-15) | Self-shadows on the band look blocky / low quality | ours: owner's run | 3 | M |
| Select-rocker material glitches (owner 12-15) | Pandora's pants glitch, Lars's face paint missing, other small material errors | orig_career_select_rocker / ours | 2 | M |
| Gig poster close-up (owner 12-15) | Clicking a poster: the poster vanishes and the songs sit on a whitish rectangle | orig_career_gig_poster / ours | 3 | S |
| Main menu entry (owner 12-15) | From boot: background with nothing rendered for a few seconds; back from a song: the options are zoomed in | orig_t70/t80 / ours | 2 | M |
| Self-shadows low quality — Blocked after 2 rounds (cards 24, 24b) | Our filter already is the original's bilinear 2x2 PCF, cascade range matches the original; band gets 18-75 shadow texels/m (soft blobs on shirts in close-ups, ~/gd-scratch/gd07/card24b/before_close_crop.png). Next: original close-up of a band member at the same song time/camera to compare (reference check), outside-map sampler mode UNKNOWN | card24/, card24b/ | 3 | M |
