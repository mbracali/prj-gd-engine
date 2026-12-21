# gd-game-15 (Guitar Hero: Van Halen) — milestones

Checked 2026-12-21 on the USA/Europe disc (title 4156083D), headless
(offscreen Vulkan, dummy audio), logs in `~/gd-scratch/gd15/`.

- [x] M1 boot: legal screen, the four boot movies (Bink, FFmpeg), press any button, sign-in, memcard, main menu (`uistate_mainmenu`)
- [x] M2 main menu -> Quickplay: Career -> Down -> Quickplay (`game_mode p1_quickplay`), instrument, setlist prompt, setlist (81 songs listed)
- [x] M3 song start: difficulty pick, loading screen, `uistate_gameplay`; venue z_s_stage with the band (Eddie, Alex, David Lee Roth, Wolfgang) and crowd
- [x] M4 song audio: XMA stems decode through FFmpeg (gd15 now builds with `GD15_VIDEO=ON`), audio clock in sync (+0.3..1.7 ms at the first gem), 59 sound effects played, 0 decode failures
- [x] M5 gameplay: notes hit/missed, score, multiplier, rock meter, Star Power awarded; ready_to_play set true
- [x] M6 results -> back: `uistate_song_breakdown` -> `uistate_cash_rewards_3` -> autosave -> back to the setlist (walktest quickplay passes)
- [ ] M7 selftest clean: 2 fails left. Band run (guitar + drums + bass, expert, autoplayed): the drummer misses exactly one gem in LossOfControl (948/949) and Pain (729/730); guitar and bass hit all. Not trivial: needs the two gems found (likely two drum gems closer than the judge's window, or a chord split) — `GD15_SELFTEST_SONG=<song>` checks one song. jamsession (no jamsession_song.pak on this disc) is now skipped.
- [ ] M8 venue fidelity: the stage video screens show colour bars (their movie/texture source not mapped yet); compressed cube maps keep only the levels above the packed mip tail (tail layout unmapped); verify on the real display (Vulkan + venue), not only headless
- [ ] M9 Van Halen's own content: Career, store, characters, options and other modes still run the copied Metallica flow unchecked; `axel_1.pak` and `text_a1.pak` fonts are not on this disc (logged, harmless so far); `tools/check.sh` does not know gd15 yet
- [ ] M10 release: launcher module recipe (`build_module_15`) added; Windows / macOS / Steam Deck / Android modules not built or tested; version stays 0.0.0 until the owner asks
