# Online face-off (gd02)

Two players, two machines, one song: the face-off of `multiplayer.md` played
over the network. Added by the online face-off mod; it is not part of the
original project and has no counterpart in the original game.

## Playing with a friend

You both need the same disc image of Guitar Hero II (Xbox 360) and the same
build of `gd02`. Over a VPN such as **RadminVPN** nothing else is needed: the
VPN gives each of you an address (RadminVPN's start with `26.`) and the two
machines reach each other as on a LAN. Without a VPN, the host has to forward
the TCP port in the router.

1. Both join the same RadminVPN network.
1b. **From the game's menus (no command line):** on the main menu press the orange fret (the help bar shows ONLINE; a click on it works too). The lobby opens; its last row, "Voltar ao menu" (or Esc), goes back to the menus. `gd02 --online` still opens the lobby straight away.
2. **Host:** `gd02 --online`, then *Criar uma partida*. The screen shows the
   host's addresses; give your friend the one from your VPN.
3. **Guest:** `gd02 --online`, then *Entrar em uma partida*, type the host's
   address (`26.x.x.x`, or `address:port`) and press Enter. The address is
   remembered.
4. In the lobby (the screens are in Portuguese) each player has settings, moved
   with Tab or a guitar's red button and changed with Left / Right:
   - **Modo** (host): *Face-off* (each player plays his own sections, in turns,
     as in the game's face-off) or *Pro Face-off* (both play every note).
   - **Dificuldade** (host): the same for both.
   - **Personagem** (each): the guitarist you appear as on stage. The list has
     **every outfit** of `gh2.dta`, the bonus ones and the ones the store sells
     too (this is only how you look on stage, not a prize), plus *Padrão da
     música*, the song's own look. The host starts as `punk1` and the guest as
     `rockabill1`, so the two do not look the same.
   - **Guitarra** and **Skin da guitarra** (each): every guitar of `guitars.dta`
     (type `guitar`) with its skins, or *Padrão*, the song's own. The grim plays
     the scythe only, as in the game's own picker. Looks only: the judging does
     not change.
   - Beside the settings, **previews** show each player's guitarist (standing in
     his bind pose, since the lobby has no animation) and, below it, his guitar
     alone, large and turning: yours and the other player's. They follow every
     change on both screens. `GD02_NOPREVIEW=1` turns the previews off (the
     lobby then shows names only).

   - **Som de erro** (each, local only): on by default. Off removes only the miss sound
     (`miss_gtr`/`miss_bass`) of your own mistakes; the crowd and Star Power sounds stay.
     Online you never hear the other player's miss sound, and the other player's misses no
     longer mute your guitar track. Nothing is sent: the protocol stays at 4.
   - **Hyperspeed** (each): the track 1.5 times faster, as the game's Hyper
     Speed cheat. It only changes how fast the notes are drawn on **your**
     screen; the judging and the score are the same, so one player can have it
     on and the other off.

   **Co-op.** The mode row also offers Co-op: both players play together, the host the lead guitar and the
   guest the bass (or the rhythm, whichever the song's co-op block has), with the game's co-op rules: one band
   score, streak and multiplier, one rock meter that ends the song, and one Star Power meter that both players
   must engage. The band depends on the order of both players' events, so the two machines simulate both
   players on the same fixed grid of song time (4 ms), a delay behind the song clock that the host chooses
   (half the ping plus three times the jitter plus 90 ms, between 150 and 500 ms; it travels in the start message),
   from the two input queues merged by time (`net/coop_sim.*`). The result is the same band on both machines
   whatever their frame rates (`tests/onlinetest.cpp` plays three machines against each other). What you see and hear of your OWN playing
   (your highway, the flames, the miss sound, the guitar track) does not wait for that delay: a "feel" copy of
   your player is judged at once with no band, and only drawn and heard locally; the band, the HUD, the Star
   Power and the other player come from the shared simulation, that delay behind. (The feel copy never
   engages Star Power, so the Star Power effect on the highway of your own track is not shown.)
   The result screen shows the band's score, stars and each player's notes (the host's count is the official one if a late input made the two differ by a few points). Protocol 8: the Star Power of the co-op waits up to 5 s for the second player's press (the notice counts the seconds); both machines apply the same rule. Protocol 7: the lobby has a "Parte (co-op)" setting, Guitarra or Baixo / Ritmo, for each player on his own (the same part for both is allowed); the Star Power effect shows on both highways, and a notice says when the partner is waiting for you to hold the Star Power button (co-op needs both) or you are waiting for him. Protocol 6: each machine also sends its song-clock watermark ("all my inputs up to here are sent") and the simulation never goes past the other's, so both machines judge the same inputs in the same order; if the wire stalls the band's numbers wait (and catch up) instead of diverging.

   **Song preview.** On the song pick, the marked song's preview (songs.dta `(preview a b)`, the
   same loop as the game's song list) plays about 0.35 s after the cursor stops, and stops when
   a song starts or the pick screen is left. It is local; nothing is sent.

   **Setlist.** Both players browse the song list (Up / Down) and build a list of
   up to ten songs together: **A** (or the guitar's yellow) puts the marked song
   on the setlist, **D** (or the blue) takes off the last one *you* added. The
   host keeps the list and sends it, so both see the same one, each entry marked
   *(você)* or *(adv.)*; a song already on it is refused. Only the host starts:
   **Enter** plays the first song of the setlist (which leaves it), or the marked
   song when the list is empty. After a song the result screen shows what comes
   next, and the host's machine starts it by itself after 12 seconds (or at once
   with Enter); the guest's machine loads it when it arrives. With the list empty
   the lobby comes back as before.

   The host picks the song (Up / Down) and presses Enter. Both machines load it,
   check that their charts match, and start together after a short countdown.
   Back leaves the song. The mode, the hyperspeed, the character, the guitar and the skin are kept in
   `online_prefs.txt` next to the program's other settings.

Shortcuts: `--host` hosts at once, `--join <ip[:port]>` joins at once,
`--port <n>` changes the port (default 28772, TCP), `--song <id>` is the
lobby's first choice. `gd02 --onlinetest` runs the protocol checks and needs no
disc.

There is no pause online (the other player cannot wait), and no failing: the
rock meter still moves, the song always plays to its end. The winner is the
higher score. The host plays the left track, the guest the right.

Both players need the same build: the protocol is version 4 (the setup carries
the mode, a message carries each player's character, guitar and skin, and two
messages carry the setlist), and an older build refuses to connect with a clear message.

**Look of the screens.** The lobby is drawn in GH2's own look: the menu font
(`helveticablack`) and colours, dark panels with the red-orange bar, the gold bar
of focus with its marker, and gold arrows around the value of the focused
setting. It uses the same drawing as the GAMEPADS and Enhanced Options screens
(`ui/port_draw.*`, which also works without the menu manager: the menus are down
while the lobby is up). Every screen has it: the menu, the address, the wait,
the song and settings pick (settings, the two players' 3D previews with the name
of each guitar, the song list and the setlist), the countdown and the result.
Texts longer than their box are cut with
"..." and the error message of the pick screen takes the place of the
connection line.

**Accents.** The menu font is indexed by byte (Latin-1), so `net/online_lobby.cpp`
converts the UTF-8 texts to Latin-1 once before drawing (a lone Latin-1 byte, as in
the game's own song names, is kept). If the GH2 font cannot be started, the screens
fall back to the engine's debug font, which holds ASCII only: `net/lobby_text.*`
draws an accented letter as its plain letter plus a few pixels for the accent
(UTF-8 or the game's one-byte Latin-1).

## Career co-op (GH2's own menus, protocol 9)

The Career played as if solo, but in co-op with a friend, in GH2's **original menus** (the
controller screen, character and guitar select for Player 1 and 2, the venue poster, the Setlist,
"The Daily Dose" result), and with the progress counting. **Only the host saves.**

How to start: both connect as usual (Create / Join). On the song pick screen the **host presses C**,
picks the band of its own career and presses Enter. GH2's main menu comes up on both machines; both
walk MULTIPLAYER > co-op as in a local two-player game (the host's pad is player 1, the guest's pad is
player 2; both press green on the controller screen, as two pads would). Back on the main menu leaves.

What is shared:
- **The menus are mirrored, the host is the referee.** Each machine runs the real menu scripts. A press
  on the guest goes to the host, which puts every press (its own and the guest's) in one order, applies it and
  sends that log back; the guest applies the log only. Each logged press carries the host's screen name:
  the guest applies it only when it is on that screen and the screen is not changing (the menus run on
  each machine's own clock, so the order of presses, tied to the screen, is what is shared, not time). There
  is no auto-repeat, mouse or touch in these menus (a held direction repeats on each machine's own clock). A
  press the guest's screen never reaches in 8 s is dropped with a warning; the host also sends a health check
  every 2 s (screen and a hash of venue, song, difficulties, band) and the guest warns on a difference.
- **No store, so no locked looks:** every character, outfit and guitar finish the store sells is unlocked in this
  mode (`campaign::isUnlocked`; not the store's songs, nor the co-op bass rewards, which the co-op awards). The cash
  is still earned and kept in the band's career, to be spent in the solo Career.
- **Autoplay saves here:** the career co-op saves an autoplayed song too (Enhanced Options > Autoplay or `--autoplay`),\n  unlike the rest of the game (GD02-168), so it can be tried alone with two instances; a song not at 100 % Song Speed\n  still saves nothing.\n- **After a song the host sends its changed career again** (checked four times a second outside the song), so the
  guest's lists (records, unlocked songs and venues) follow.
- **The scripts' random seed** is the host's, set before the first screen.
- **The career is the host's.** The host's `career.json` crosses the wire as a blob (protocol 9, chunked) and
  the guest holds it in memory only: its `career.json` is never read for this nor written (`Session::mirrorGuest`
  blocks the save, the load and the finish natives). The lists of venues and songs follow the chosen band at the
  difficulty it last played (`Session::careerCoop`, `campaign::isUnlocked` / `venueOpen` / `difficulty`). The
  co-op Setlist is the band's career list, not Quick Play's (`SongProviderObj::eff()` in `ui/natives_meta.cpp`: with
  the career co-op, mode "quick play" on a `multi_coop` screen lists and shows the career): only the songs the band
  has unlocked, with its career scores, stars and checks; finishing a venue's songs unlocks the next venue and
  songs. The difficulty the list follows is the one the band last played; each finished song sets it to the
  easier of the two players' difficulties.
- **The song** is the online co-op of the lobby (both machines simulate both players on one grid, see below),
  started from the menus' own `gameLoad`: the loading screen of each machine tells the other it is ready
  (`Ready`, with the chart hash); the host sets the start (`Start`, 3 s ahead); `gameBegin` waits for it.
  No pause, and Start / Back do nothing in the song. The result screens read the synchronised simulation, so
  both show the same band score; they wait up to 4 s for its end.
- **Progress, host only**: `finish_coop_song` on the host also runs the Career's own rules (`finishSong`) with
  the band's score and stars, the weaker player's accuracy and the easier player's difficulty (record, stars,
  cash, venue completed, next venue and songs unlocked, guitars), plus co-op's own record and awards
  (`finishCoopSong`), and writes `career.json` at once (the song counts even if the connection drops later).
  On the guest the same script runs and nothing is saved ("not saved" in its log).

Both machines need the same build and the same disc. If one leaves (or the connection drops) the other returns
to the main menu with a message, its own career again.

Development aids: `GD02_COOP_CAREER=<slot>` on the host starts the career co-op with that band as soon as the
lobby is up; with `GD02_KEYS` (kReturn, kUp, kDown, with the guest's own list) and `--autoplay` /
`GD02_AUTOPLAY=1` on both, the whole walk runs alone (`GD02_END_AT=<song ms>` ends the song early). Use a
separate `GD02_SAVE_DIR` for each instance: with the same one the guest would see the host's file.

Checked (two instances on the same PC, Windows): the walk MULTIPLAYER > co-op > venue > setlist > parts >
difficulties > characters > guitars > loading > the song played by the autoplay of both > "You Rock" > The Daily
Dose (the same stats on both) > the co-op bass award > New Song / Replay / Exit, with the screens identical on
both; the host's `career.json` kept its data and gained the co-op record and award; the guest wrote nothing.
Not checked: two real machines, a drop in the middle of the walk, guitars as controllers on the controller
screen (only keyboard pads were used), the cash and unlock of a song that raises a record (the test song was
already at 3 stars), a whole song (the test ended it at 25 s).

## How it works

Nothing about the game's state crosses the wire. Each machine judges its own
player's input at once, with no delay, and sends the input itself (fret down /
up, strum, Star Power, whammy), stamped with its song clock. The other machine
replays those inputs on a second `Player` over the same chart, `delayMs()`
behind its own clock (the round trip plus the jitter, between 120 and 600 ms),
so an input has arrived by the time it is judged. The rules are deterministic,
so both machines reach the same score, streak and rock meter. About ten small
messages a second cross the wire.

- **Transport:** one TCP connection (`net/net_socket.*`), `TCP_NODELAY`, framed
  messages, a handshake with a magic number and a protocol version
  (`online::kProtocol`), a ping every second for the round trip and the clock
  offset (`net/online.*`).
- **Start:** both machines load the song, hash their charts and compare. A
  mismatch (different game versions) cancels the start with a message. The host
  then sends a start time in its own clock; the guest converts it with the
  measured offset.
- **Judging settings** that change how inputs are judged travel with the ready
  message: controller type, forgiving hammer-ons and the calibration, so the
  replay judges like the sender's machine did.
- **Result:** at the end each machine sends its own final score; each machine's
  own judging is the official one. The replay of the other player is only what
  the screen shows during the song; a difference with the final score is logged.
- **Lobby:** `net/online_lobby.*` (drawing only); the flow is in `app.cpp`
  (`onlineFrame`, `onlinePump`, `onlineLoad`, `onlineCheckReady`).

## What was checked, and what was not

Checked (`gd02 --onlinetest`, also in the standalone build used while writing
it): the handshake and the clock estimate over loopback; the song / ready /
start / abort messages; 2000 ordered inputs; the final result; a goodbye; an
oversized frame; another program on the port; a closed port. And, with a
synthetic song and the real `Player` and `Rules`, that a second player replaying
the inputs later, in other frame steps, with calibrations and with a joypad's
rules, ends with the same score, streak, hits, penalties, stars and rock meter
(11 cases). For the lobby: the mode travelling with the setup, the character
message (and that a name that is not an outfit's is ignored), the accent
layout (UTF-8 and Latin-1, cedilla, tilde, a cut-off sequence), and the
settings logic (which settings each role has, the focus, the limits, the
wrap-around of the characters, the labels).

A full song between two real machines over RadminVPN was played once with
version 1 of the mode (Face-off, Expert): it connected, ran smoothly and both
sides received the final result. Version 2's additions (Pro Face-off, Portuguese texts and accents, the
character pick, the hyperspeed) were played between two machines and worked.
Version 3's additions (all outfits, guitar and skin, the previews) were played
and worked. Version 4's setlist was not played yet.

A co-op song was also played between two machines over RadminVPN, on a build
before the one that made the host's count official: both reached the result screen
with 5 stars, but the two machines showed the band's score 3 points apart (260076
and 260079 of about 260000). The host's count is now the one shown on both, and the
difference is logged (`online co-op: the band's score is ...`). Where the 3 points
come from is not known; it was not played again with the current build.

Known, measured and shown only on the other player's side of the screen:

- The Star Power meter of the replayed player can differ from the original's: by
  up to about 0.0006 while Star Power drains (the drain is counted from the last
  frame, so it depends on when frames happen) and up to about 0.003 with the
  whammy bar (the "bar moved within 500 ms" test is sampled per frame). Without
  Star Power activation and whammy the two agree exactly. The score is not
  affected in any of the cases tested.
- An input that arrives after its moment was already judged is applied late and
  counted (`some late inputs` on the screen). That happens when the connection
  stalls for longer than the delay.

The lobby screens in GH2's look were seen on a real screen (two instances over
RadminVPN, ping 7 ms: menu, address, wait, and the pick screen with a full
setlist of 10 songs); the accents and the layout were as intended.

Not checked (the disc, a window and a GPU are not available where this was
written): the character list read from a real disc's
`gh2.dtb` and `store.dtb` (it is read like `ui/char_select.cpp` reads them, but
the names were not seen), the two characters appearing on stage with the
chosen looks, and a Pro Face-off song played through. Please try these between
two machines and report what you see. Things to look at: the song names with
accents, that each side sees the other's character change in the lobby, that
the two guitarists on stage are the ones picked on **both** screens (the grim
plays the scythe only), that in Pro Face-off both tracks show every note, that
the hyperspeed of one player does not change the other's track, and that the
result screen shows the same two scores on both machines.

**Trying a whole song alone (autoplay).** To see a song through to the result with
two instances and one person, start each instance with `--autoplay` (or
`GD02_AUTOPLAY=1`, or turn Enhanced Options > Autoplay on in the menus). In an
online song a bot then plays that machine's player and its presses go to the other
machine like a controller's, so the waiting screens ("Aguardando a pontuação do
outro jogador...") and the result appear at the end. The bot plays every note
(in Face-off only the player's own sections); it does not use Star Power. Not
checked against a real disc: this was built and the protocol test still passes.

## Not done

- Co-op with the Star Power effect shown on your own highway (the "feel" copy of your player never engages Star Power).
- More than two players, spectators, a server list or matchmaking.
- Joining without knowing an address (no relay server).
- Encryption: the connection carries only inputs and scores, but it is plain.
- GH1 (`gd-game-01` is frozen) and the other games.
