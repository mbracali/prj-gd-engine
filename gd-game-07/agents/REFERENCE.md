# gd07 reference captures (Step 1, 2026-12-14)

Captures in `~/gd-scratch/gd07/caps/` (`orig_*.png` Xenia, `ours_*.bmp/png` gd07). Logs `~/gd-scratch/gd07/*.log`.

## Saves / state
- Ours: fresh profile (no save found in ~/.config or ~/.local/share), boot flow run with GD07_KEYS confirm spam; band cash shows $100 / available $1000000 (Glitches seed).
- Original: Xenia canary under Xvfb :5 (1280x720), ISO from original_isos, fresh profile, scripts `~/gd-scratch/gd07/runw_wt.sh`, `xcap.sh`, `grab_wt.sh`.
- Xenia keys (xenia-canary.config.toml): A=H, B=J, Start=Return, Back=Z, D-pad=arrows. Return alone does NOT select.
- LIMIT: the original cannot be taken past the instrument screen in Xenia: Guitar/Bass/Drums are greyed and select gives "You must use a Guitar Controller"; Vocals gives "must connect a microphone". So original capture of quickplay setlist, song, results, career is NOT possible without a virtual instrument (needs an XInput guitar/drum device mapping). Only boot, main menu, quickplay/instrument screens captured.

## Captures
| Capture | Tool | Song / mode / diff / SP | Real fps |
|---|---|---|---|
| orig_t45 (Neversoft logo) | Xenia root grab (X import) | boot movie | n/a (video, not measured) |
| orig_t80, orig_menu_qp, orig_qp1-4 | same | main menu, animated lights, no song | not measured (stills; Xenia title ~30 fps nominal) |
| orig_qpA1/2, qpB* | same | Quickplay > Single > Instrument list, mic/guitar warnings | not measured |
| ours_boot*_*, ours_menu_* | GD07_SCREENSHOT_AT (wall-clock ms since start) | boot, main menu, career Single/Band/Training | 60.0 (GD07_STATS) |
| ours_c2_56000..135000 | same | Career > Create new rocker > hub > gig posters > "gameplay" | 60.0 (static scene) |
| ours_qp_56000..105000 | same | Quickplay, About a Girl (Unplugged), Expert, no SP used | 59.7-60.0 |

## Clocks
- GD07_SCREENSHOT_AT: wall-clock ms from process start (screenshots at N ms), `s`-prefix = song ms.
- GD07_KEYS: wall-clock ms since the MENUS started = log "at ms" minus ~6.4 s (boot loads first). Main menu appears at key-time ~27 s.
- Xenia: grab at wall-clock after our own sleeps; no frame counter. Real fps of Xenia not measured.
- Log "load: flow X at N ms" = wall-clock since process start.

## Our key script that reaches things (real Vulkan window, no offscreen)
- Boot to main menu: `confirm` every 2.5 s from 4 s to 24 s.
- Quickplay: then `29000:down,31000:confirm`, confirm x4, `40000:confirm`, `42000:start` (setlist needs START), confirm x N for difficulty (Expert by default list). Song plays at ~52 s log.
- Career: confirm spam from 4 s to ~56 s then every 3 s; goes Single > difficulty > rocker hub > Create New > ... > gig posters > uistate_gameplay at ~91.6 s.

## Virtual guitar for the original (Card 3, 2026-12-14)
The "You must use a Guitar Controller" block is gone: Guitar and Bass are selectable, the setlist and songs play.
- How it works: Xenia canary has no subtype option (the [HID] section only has hid/keyboard_mode/deadzones). With `hid = "xinput"` Xenia passes the XInput SubType through, and Wine's xinput always reports a gamepad. So `~/gd-scratch/gd07/vguitar/xinput1_4.dll` (mingw build of `vguitar.c`) acts as a fake XInput slot 0 that reports SubType 7 (GH guitar; `VG_SUBTYPE` overrides it). It loads only through `WINEDLLOVERRIDES=xinput1_4=n`.
- Run it with `~/gd-scratch/gd07/runw_wt_guitar.sh` (optional `TS=0.5` for time_scalar). The script copies the DLL next to xenia_canary.exe, backs up the config to `vguitar/xenia-canary.config.toml.bak` and sets `hid = "xinput"`. To stop, run `stop_wt_guitar.sh`: it stops Xenia, puts the owner's config back and removes the DLL. The `--hid=` command-line flag is ignored, so the config edit is needed.
- Input: `pad.sh green|red|yellow|blue|orange|up|down|start|back ...` writes `vguitar/pad.txt` (`hexbuttons rx ry`), and the DLL reads it on every poll. Keyboard input also works through GetAsyncKeyState: H green, J red, Y yellow, U blue, 1 orange, arrows strum/d-pad, Return start, Z back, W whammy, T tilt. Menus use green = select, red = back, strum = up/down. The setlist needs START after adding a song.
- Screenshots: `grab_wt_g.sh NAME` takes an F12 guest shot from screenshots/4156081A and saves it as caps/orig_NAME.png. Don't use grab_wt.sh: it takes the newest folder, which can be another title. `xfps.py :5 X Y W H SECONDS` counts distinct frames to get the real fps.
- Auto-play: `gembot.py` / `botrun.sh LEAD_MS` (`VS=0.5` when TS=0.5) finds the white gem caps above the strike line (y about 621) and plays fret+strum. Its hit rate is about 50-70%, and it can't pass Easy: About a Girl failed at 23-28% and Livin' on a Prayer at 49% (with TS=0.5). Blind strumming on Beginner failed at 66%.

| Capture (caps/) | Screen | Real fps |
|---|---|---|
| orig_mainmenu_guitar, orig_qp_mode, orig_instrument_guitar_enabled | main menu with the green-fret SELECT hint, QP Single/Band/Training, instrument list with Guitar+Bass enabled | menus, not measured |
| orig_setlist | Quickplay setlist (About a Girl at the top) | still |
| orig_qp_loading | song loading screen (tip card) | still |
| orig_qp_song_easy, orig_qp_song_intro_root | About a Girl, Easy, playing | 9-10 fps (xfps, TS=1) |
| orig_qp_song_beginner_1/2 | same song on Beginner (open-strum bars) | 12.6-17 fps |
| orig_qp_failed_easy/_beginner, orig_qp_change_difficulty, orig_qp_difficulty_warning | FAILED menu, difficulty list, warning popup | still |
| orig_career_single, _instrument, _intro_movie, _difficulty, _select_rocker, _vip_lounge, _new_career_popup, _gig_board, _gig_poster, _loading | Career: Single > Guitar > intro movie > Easy > premade rocker > VIP Lounge/Play Show > tutorial prompt > gig board (tier 1 Phi Psi Kappa) > "Play entire gig" > loading | stills, TS=0.5 |
| orig_career_song1-3 | Livin' on a Prayer, Easy, career gig 1 | 14.7 fps real at TS=0.5 (about 29 game fps) |
| orig_career_failed_easy | career FAILED menu (Retry / Change difficulty / Practice / New gig / Main menu) | still |
- NOT captured: the quickplay results screen and the career win/after-win screens (the reference for the black-screen bug). Both need a passed song, so the bot needs better timing, or the owner plays one song by hand through `pad.sh` or the keys.
