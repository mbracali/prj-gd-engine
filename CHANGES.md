# Changes against Guitar Dream Engine

This is a modified version of Guitar Dream Engine,
https://github.com/mbracali/prj-gd-engine (forked from commit `3105e8b`,
"Merge pull request #75 from mbracali/develop"). Licence: PolyForm
Noncommercial 1.0.0 plus the project's additional terms, unchanged
(`LICENSE`, `LICENSE-ADDITIONAL-TERMS.md`).

Based on Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine

## 2026-12-18: career co-op online in GH2's original menus (protocol 9)

The Career in co-op over the network, in the original menus, mirrored on both machines, with the progress
counting and saved only on the host. Description and what was checked: `gd-game-02/docs/online.md`
("Career co-op"). Changes:
- `net/online.{h,cpp}`: protocol 9: `sendBlob` (chunked), `MenuStart` (seed, band), `MenuEvent` (the guest's presses, the host's ordered log) and a menu health check; `tests/onlinetest.cpp` checks them.
- `ui/ui_manager.{h,cpp}`: `interactive()`, a mirror flag (no auto-repeat), `reseed()`; `ui/natives.h`: `Session::careerCoop`, `mirrorGuest`; `ui/career.{h,cpp}`: `toText` / `fromText`; `ui/campaign.cpp`: venues and songs of the chosen band; `ui/natives_meta.cpp`: the host's career progress in `finish_coop_song`, the guest never saves or loads.
- `app.cpp`: the mirror (`mirrorBegin`, `mirrorPump`, `mirrorLocalInput`, `mirrorEnd`), the song's online hooks in `gameLoad` / `gameBegin`, `onlineSongPump` shared with the lobby, the co-op result waits for the band's simulation, the lobby's C key and band pick (`net/online_lobby.*`).
- Fix found on the way: back from the online lobby the menus started on the main menu without loading the save, so a later save would have replaced the player's career with an empty one; the career is now read when the boot splashes are skipped.

## 2026-11-01: online face-off for Guitar Hero II (gd02), by YOUR NAME

Two players on two machines play GH2's face-off over the network (for example
over RadminVPN). Full description, how to play and what was checked:
`gd-game-02/docs/online.md`.

New files:
- `gd-game-02/engine/src/net/net_socket.{h,cpp}`: a small TCP socket layer (Linux, macOS, Android, Windows).
- `gd-game-02/engine/src/net/online.{h,cpp}`: the session: handshake, clock estimate, song setup, ready / start, inputs, result.
- `gd-game-02/engine/src/net/online_lobby.{h,cpp}`: the lobby screens (in Portuguese): host or join, wait, song and settings pick (mode, difficulty, character, guitar, skin, hyperspeed, miss sound), result.
- `gd-game-02/engine/src/net/lobby_preview.{h,cpp}`: the lobby's 3D previews of each player's character and guitar (loads like the band, draws like the `--view` character viewer).
- `gd-game-02/engine/src/net/lobby_text.{h,cpp}`: accented letters on the ASCII-only debug font (a plain letter plus a few pixels).
- `gd-game-02/engine/src/tests/onlinetest.{h,cpp}`: `gd02 --onlinetest`, the protocol over loopback and the replay of inputs on a second player.
- `gd-game-02/docs/online.md`: the documentation.

Changed files (each is marked at its top):
- `gd-game-02/engine/src/app.cpp`, `app.h`: the online lobby and flow, the remote player in the song loop, command line options.
- `gd-game-02/engine/src/main.cpp`: `--online`, `--host`, `--join`, `--port`, `--onlinetest`; the crash log on Windows also lists the calls that led to the crash.
- `gd-game-02/engine/src/game/band.{h,cpp}`: filter_clips' "first guitarist's clip set" is a member of the band instead of a function-local static, which kept a dangling pointer from one song to the next and crashed the second song of a session when both guitarists shared a clip set.
- `gd-game-02/engine/src/game/player.h`: `setControllerMode`, so the remote player is judged like the sender's controller.
- `gd-game-02/engine/CMakeLists.txt`: the new sources, and Winsock on Windows.

Protocol version 4 (both players need the same build): the song setup carries the mode (Face-off or Pro Face-off) and a message carries each player's character, guitar and skin. The lobby offers every outfit and guitar (looks only) and previews both players' guitarists and guitars. A setlist of up to ten songs, built by both players and started by the host (the next song starts by itself after the result). Each player's settings are kept in `online_prefs.txt`.

Nothing in `gd-game-01` was changed.

- Online: each player hears the miss sound only for his own mistakes (the other player's misses no longer play it or mute the guitar track), and a lobby setting "Som de erro" turns off just that sound, keeping the crowd and Star Power sounds (`app.cpp` gameSounds, `net/online_lobby.*`).
- Online: the song pick plays the marked song's preview (`app.cpp` onlinePreviewMusic).
- Online co-op (protocol 5): a third mode in the lobby; `net/coop_sim.{h,cpp}` simulates both players on a fixed time grid, a host-chosen delay behind the song clock, so the shared band (score, streak, rock meter, Star Power) is the same on both machines; the setup message accepts mode 2, the start message carries the delay; `app.cpp` routes the local inputs to the simulation and shows the band result.
- Online co-op (protocol 6): each machine sends a song-clock watermark (message 14: "all my inputs up to here are sent"); the simulation advances only as far as the other's watermark, so a stall or hitch longer than the delay makes both machines wait instead of applying a late input at the wrong time (which could change the band's streak and score on one machine only). The song's end waits up to 4 s for the simulation; with a dead wire (no watermark for 2 s) it carries on and counts late inputs.
- Online co-op (protocol 7): each player picks his part in the lobby (Guitarra or Baixo / Ritmo), independent of the other's (both may pick the same one; the host starts on the guitar, the guest on the bass); the look message carries it. `Player::mirrorStarPower` gives the local highway's copy the band's Star Power, so the effect shows on both highways (it showed only on the other player's). A notice tells a player that his partner wants to activate Star Power (it needs both holding the button) or that he is waiting for the partner.
- Online co-op (protocol 8): a press of the Star Power button waits up to 5 s for the partner's (`Player::setStarPowerWindow`, set by `app.cpp` for the two simulated players), instead of both having to hold it at the same moment; the notice shows the seconds left. Both machines must run the same rule, hence the new protocol number.
- Online from the game's main menu (no new protocol): an ONLINE item on the main menu's help bar (the orange fret, which waits out the cheat codes like GAMEPADS does on the yellow one, or a click on the item). `UiManager::orangeButton` / `openOnline`, `UiHost::openOnline`; `App::enterOnlineFromMenu` takes the GH2 menus down and shows the lobby (the same screens as `--online`), `App::leaveOnlineToMenu` (the lobby's last row, "Voltar ao menu", or Esc) starts the menus again at the main screen. `--online` still works as before.
- Online lobby in GH2's look (no new protocol): every lobby screen is drawn with the game's menu font and colours (dark panels, gold focus bar, arrows around the value) instead of the debug canvas, which stays as the fallback if the font cannot start. `net/online_lobby.cpp` `OnlineLobby::drawGh2` (all screens; the pick screen with the settings, both players' 3D previews, the song list and the setlist) and the UTF-8 to Latin-1 conversion of its texts; `ui/port_draw.{h,cpp}`: a second constructor draws without a `UiManager`, over the app's canvas and a `ScreenText`; `app.cpp` `App::drawLobby` starts the font and calls it.
- Online test aid (no new protocol): with `--autoplay`, `GD02_AUTOPLAY=1` or Enhanced Options > Autoplay, a bot plays this machine's player in an online song (`app.cpp` `netBot_`, `feedNetBot`; `game/autoplay.h` `feedEach`): its presses go to the other machine like a controller's, so a whole song, the "waiting for the score" screen and the result can be tried with one person and two instances.
- `gd-game-02/engine/build_windows.sh`: a native MSYS2 build also ships `libiconv-2.dll` (MSYS2's `SDL3.dll` imports it and the game does not start without it); the cross-compiled build is unchanged.
- Online co-op: a local "feel" copy of the local player (judged at once, no band) draws and sounds the local highway, so the shared simulation's delay is not felt (`app.cpp` feel_, viewPlayer).
