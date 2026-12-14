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
