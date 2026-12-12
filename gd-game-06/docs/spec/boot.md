# gd06 boot sequence and script system (Guitar Hero: Aerosmith, Xbox 360)

What the original does from power-on to the main menu, and how its script
system behaves. Sources: this disc's scripts (`DATA/COMPRESSED/PAK/qb.pak.xen`,
file `scripts\guitar\menu\bootup_menu_flow.qb`, `scripts\guitar\guitar_*.qb`
and others named below) and the executable, 2026-12-09. Names in
`code font` are names the disc's scripts use (disc data). Times are exact
unless marked `UNKNOWN`. No emulator capture was taken this session: every
timing below comes from data; on-screen confirmation is a phase 3 tape.

## 1. Engine start (before any script runs)

1. The executable reads its command line. A first argument `demo` turns on
   demo mode. An argument `50` or `60` after a refresh-rate switch selects
   50 or 60 frames per second for the frame clock; without it the clock's
   rate is 60. (Which switch text selects it: `UNKNOWN`.)
2. It brings up, in this order: memory, the symbol (QB key) tables, the
   system libraries, the file system rooted at `DATA` (it opens
   `DATA/COMPRESSED/compress.toc.xen` first), the system objects, the node
   array system, the engine start parameters, the game objects, the asset
   manager, then "all startup QB files": it loads `pak/qb.pak` (and
   `pak/dbgq.pak` in debug builds only), marked "localized". The disc also
   carries `qb_f`, `qb_g`, `qb_i`, `qb_s` archives (French, German, Italian,
   Spanish); which one is loaded, and when: `UNKNOWN`.
3. It runs the script `guitar_startup` (section 2) and enters the main
   loop (4.5). The point where the executable starts `guitar_startup`:
   `UNKNOWN` (phase 2).

## 2. `guitar_startup` (one script, runs to its end before the first menu)

In order:

1. Shows the loading screen `boot_legal` (loose image
   `IMAGES/LOADINGSCREENS/boot_legal<lang>.img.xen`, the language suffix
   picked by the engine), with the spinner `load_wheel` at screen position
   (400, 500) (1280x720 layout). On Xbox 360 the `_eu` variants are never
   chosen (only another console's European territory selects them).
2. Remembers the "true" start time (not slowed by slow motion) and sets
   `legal_timer = 0`. Stops normal rendering (the loading screen stays).
3. Creates the memory heaps (Xbox 360 sizes, bytes): global pak 74 MiB;
   audio 11,540 KiB; five musician heaps 9,001 KiB each; animation heaps
   10 MiB (musicians 1 and 2), 2 MiB (3), 2 MiB (4), 10 MiB (5); five
   instrument heaps 1,950 KiB each; zones 35 MiB; downloads 1 MiB; song
   4,500 KiB. The audio heap is made only when the sound system is on.
4. Object memory (COIM) with the disc's `Generic_COIM_*` values; memory
   card system; the two animation key tables (`anims\standardkeyq.bin`,
   `anims\standardkeyt.bin`); the animation system (heap 7,335,936 bytes,
   cache block 3,072, buffer 2 MiB, full-resolution cache, 2 stages,
   4 subsets, 3 degenerate anims).
5. Light manager: 128 lights, 350 model lights, 30 groups, 4,096 render
   vertices per geometry. Light show with the disc's note mapping.
6. Node flags; a replay buffer of 5 KiB; `pak/cutscene_infos/cutscene_infos.pak`;
   particle level of detail 0; sound busses; the optional script `startup`
   if it exists (it does not exist on this disc: `UNKNOWN` whether another
   archive adds it).
7. Archives and fonts: `zones/global/global.pak` (+ its node array),
   `pak/perm_anims/perm_anims.pak`, `fonts/debug.pak`, `fonts/text_a1.pak`;
   font properties for `debug`, `text_A1`, `ButtonsXenon`, `text_a3`..`text_a11`,
   `text_a11_Large`, `num_a7`, `num_a9`, `fontgrid_title_gh3`.
8. Audio: bank `streams/streamall` with 4 streams, then
   `zones/global/global_sfx.pak`. Then the permanent scene
   `zones/global/global_gfx.scn`, the models, the zone map (`zones/`), the
   current zone set to `z_soundcheck`.
9. Atoms; maximum progression difficulty 3; global tags; sprites; shadows
   on for skinned objects (shadow map far 16.0); the background viewport and
   camera; for players 1 and 2 the guitar event scripts (spawned "later",
   section 4).
10. Starts the menu flow: with `skip_boot_menu = 1` (it is 0 on the disc)
    straight to the main menu; else the flow state `bootup_sequence_fs`.
    (`autolaunch_startnow` = 0 on the disc: the auto-launch branch is not
    taken.)
11. Creates the guitarist and the bassist, the 2D particle container.
12. Waits, without yielding, until 6,000 ms of true time have passed since
    step 2, then sets `legal_timer = 1` and hides the loading screen.

So the legal screen is shown for **at least 6.000 s** from step 2, longer
when steps 3-11 take more time. How long steps 3-11 take on the console:
`UNKNOWN` (phase 3 capture).

## 3. Screens after the legal screen

| # | Screen (flow state) | What happens | Leaves when |
| --- | --- | --- | --- |
| 1 | `bootup_sequence_fs` | Waits for `legal_timer = 1` (one check per game frame), starts rendering, turns user music off, plays 4 movies in this order, then turns user music back on | after the 4th movie: action `skip_bootup_sequence` |
| 1a | movie `atvi` | 10.38 s (622 frames at 59.94 fps) | end, or skip |
| 1b | movie `ro_logo` | 10.40 s (260 frames at 25 fps) | end, or skip |
| 1c | movie `ns_logo` | 14.11 s (423 frames at 29.97 fps) | end, or skip |
| 1d | movie `intro` | 79.01 s (4,736 frames at 59.94 fps) | end, or skip |
| 2 | `bootup_press_any_button_fs` | Re-acquires the controllers, forgets the primary controller and sign-in info; plays the guitar-lick sound and, 3 s later, starts the menu music (the music event again every 4 s: 3 s wait, a check, 1 s wait); when a console soundtrack is playing, no lick and no 3 s wait; shows the backdrop `boot_copyright_bg` (1280x720, centred) and the text `JUST PUSH ANY BUTTON TO PLAY...` (a text block, font `text_a5`, box 500x200, position (665, 425) = the box's top-left corner (justification left, top), the text inside the box centred horizontally and top-aligned (internal justification centre, top), the box may grow to fit (expansion allowed), colour (160, 160, 195, 255), scale 0.7; whether the scale also applies to the box size: it does: on a capture of the original (Xenia, guest frame 1280x720) the text's centre x is 840.5 and its top 423, which fits the box scaled by 0.7 (350x140 from (665, 425), on-screen rect (665, 425)-(1015, 565), centre x 840) and not the unscaled box (centre x 915). The two text lines cover (703, 423)-(978, 483). The text's solid colour on that capture is (149, 149, 187) (1,687 pixels), not the script colour's (160, 160, 195): the drawn colour is (149, 149, 187). The colour multiplies the font's texels, which are pure white (255, 255, 255) wherever they are opaque, with alpha 0 to 255 at the glyph edges; so (160, 160, 195) is the on-screen colour only where the filtered texel alpha is 255; elsewhere the pixel is that colour blended over the backdrop by the filtered alpha (a lower measured value such as (147, 147, 187) on thin strokes is that blend)); 0.3 s pause first when coming back from attract mode | any button press (after all buttons were released once): action `continue`, with that controller as the primary one; or 110 s with no press: action `enter_attract_mode` |
| 3 | `bootup_attract_mode_fs` | See 3.2 | any input: back to screen 2 |
| 4 | sign-in check | If the chosen controller has no signed-in profile, the console's sign-in screen opens; without a profile: `bootup_signin_warning_fs` (continue without saving / choose a storage device / continue without signing in) | profile read |
| 5 | `bootup_do_memcard_sequence_fs` | storage device chooser forced, load or create the save | load ok: screen 7; load failed or saved: screen 6 |
| 6 | `bootup_using_guitar_controller_fs` | backdrop `boot_usingGuitar_BG`, a Les Paul picture at (660, 510), the illustration at (640, 270), text lines for start, back, continue, up/down, tilt for star power | START or the enter button (A, or circle when the console swaps them) on the primary controller |
| 7 | `bootup_download_scan_fs` | Text "Checking for downloadable content. Please don't turn off your Xbox 360 console.", enumerates downloadable content (skipped when downloads are off) | done: `main_menu_fs` |

### 3.1 Movie playback rule (every boot movie)

Before: a black layer is set at once (alpha 1.0, draw priority -10, under
the movie); hardware letterbox on when the display is not widescreen. Plays
in texture slot 0, priority 1000, no looping, no hold; subtitles start. Then
2 game frames are waited; the black layer is removed at that point only when
the caller asked for no black (no boot movie does), so during the boot
movies the black layer stays under the movie. Each game frame: when the
movie has ended, stop; when START or A is pressed **and** a frame with no
such press was seen since the movie began, the movie is killed. After: 2
game frames are waited, the black layer is removed, letterbox off.

Black between two boot movies: the four boot movies are played one after
the other by the same script with nothing between them, so from the game
frame on which the end of one movie is seen, the game waits exactly 2 game
frames, removes the black layer and sets it again in the same frame (no
frame shows without it), and starts the next movie. The frames on which no
movie picture is drawn are therefore: the 2 waited frames, plus the frame on
which the end is seen if the ended movie draws nothing on it, plus the
frames until the next movie delivers its first picture. The last two depend
on the movie player, not on a script rule: the exact on-screen count is
`UNKNOWN` (the lab runs without a GPU; to measure on a capture). The 4 to 6
frames measured by the clean room are consistent with 2 + those. Measured on a capture of the original (Xenia, display and sound recorded
together, 60 pictures per second of wall time; the capture drops pictures
now and then, gaps up to 217 ms, and the emulator's pace is not exact, so
lengths below are wall time with a resolution of +-0.05 s for starts and
about +-0.3 s for a whole movie):

- The pictures are not shown one per game frame: the 260 pictures of
  `ro_logo` would last 4.3 s at 60 per second; it lasts about 10.4 s.
- Start of one movie's sound to the start of the next: `ro_logo` 10.45 s,
  `ns_logo` 14.15 s (nominal 10.40 and 14.11 + the gap between movies).
- `intro`: pictures from 46.600 s to the last picture at 125.850 s (79.27
  s of wall time against its nominal 79.01 s); the 0.26 s difference is
  within the emulator's pace error, so the length in game frames on the
  console is taken as the nominal length (79.01 s, 4,741 frames at 60 per
  second): the measured value does not resolve it further. Exact frame
  counts on the console: `UNKNOWN` at this resolution.
- Picture and sound of each movie start within one capture frame of each
  other. Whether the pictures follow the movie's sound or its own frame
  rate (they give the same length): `UNKNOWN`.

After `intro`: its last picture is followed directly (no fade) by pure
black, for 72 capture frames (1.20 s, 125.867 s to 127.067 s; resolution
+-1 frame plus the capture's drops); the intro's sound fades out during
the first 0.39 s of it and the rest is silent. Then the title screen
appears complete in one frame (no fade-in) at 127.083 s, and a sound
starts at 127.11 s and continues without a break for the next 15 s.
Whether that first sound is the guitar lick played when the press-start
screen is created or the menu music, and what the game does during the
black (a script wait, loading): `UNKNOWN` (the capture shows only black
and silence).
On a disc build with `show_movies = 0` (it is 1 on the disc) no movie plays.

### 3.2 Attract mode

Picks one of 10 entries at random, never the same as the previous one:

| # | Venue | Song |
| --- | --- | --- |
| 1 | Hall of Fame | catscratchfever |
| 2 | The Orpheum Theatre of Boston | sweetemotion |
| 3 | The Orpheum Theatre of Boston | walkthiswayrundmc |
| 4 | Half-time show | sextypething |
| 5 | Maxs Kansas City | CompleteControl |
| 6 | Moscow | alldayandallofthenight |
| 7 | The Orpheum Theatre of Boston | dreamon |
| 8 | Hall of Fame | shesellssanctuary |
| 9 | The Orpheum Theatre of Boston | ihatemyselfforlovingyou |
| 10 | Half-time show | ragdoll |

All in mode `p1_quickplay`, both players played by the bot, outfit and
style 1, guitar and band volume buses at -100 dB during loading then default
-1.5 dB, master at -11 dB; the song starts at time 0 with the loading
screen shown while the venue loads. Random draw: integer in [0, 9] the first
time; afterwards in [0, 8], plus 1 when it is not below the previous index.
Whether the integer range of the random native is inclusive of its upper
end: `UNKNOWN` (the scripts rely on it being inclusive).

### 3.3 Unsupported guitar

While an unsupported guitar peripheral is plugged in on screen 2, a box
says (English) "An unsupported guitar peripheral has been detected." /
"Connect either a Guitar Hero guitar or" / "Xbox 360 controller and press
START to continue." over a black layer at alpha 0.7; input waits until it is
unplugged. The box has French, Italian, German and Spanish texts too.

## 4. Scripts (behaviour)

### 4.1 Where scripts come from

Scripts are values of type "script" inside QB files (formats.md 5). A QB
file is loaded from an archive; every root section becomes a global named by
its key (later loads replace a global of the same key: `UNKNOWN`, phase 2).
Root globals of any type are visible to every script as `$name`.

### 4.2 Values

Integer (32-bit signed), float (32-bit), string, wide string (UTF-16),
pair (2 floats), vector (3 floats), key (a QB key), struct (named and
unnamed items, in order), array (items of one type), script, and references
(a key or string that names another global, resolved when used).
Arithmetic seen on the disc: `+ - * /` on integers and floats, integer
division truncates (`score / 10` digit splits), comparison `= < <= > >= !=`,
`and or not`, member access (`$player1_status . score`), indexing
(`$song [ index ]`). Mixed integer/float rules, integer overflow and
division by zero: `UNKNOWN` (phase 3).

### 4.3 Calls and parameters

A line is a call: a name followed by parameters (`name = value` pairs, bare
keys as flags, or one struct `{ ... }`). Inside a script, `<name>` reads the
script's own parameter set and `<...>` passes all of it. `return x = v`
adds `x` to the caller's parameters. A native call can (a) answer true or
false, used by `if` / `not`, and (b) add result parameters to the caller
(table below). Default parameters: a script's first line may be a struct
(`{ player = 1 training_mode = 0 }`) that is merged under the caller's.

### 4.4 Spawned scripts and waiting

`SpawnScriptNow`, `SpawnScriptLater`, `SpawnScript` start a script that runs
on its own; `KillSpawnedScript name = X` stops every running copy of X;
`SetSpawnInstanceLimits max = 1 management = ignore_spawn_request` makes a
second start of the same script do nothing. `Wait n unit` suspends the
script: units used on the disc are `gameframe`/`gameframes`/`frame`/`frames`
(game frames) and `second`/`seconds`; the flag `ignoreslomo` makes the wait
use unscaled time. A loop without a `Wait` runs to its end within one frame
(the legal-screen wait in section 2 relies on this). `begin ... repeat n`
repeats n times; without n it repeats until `break`.

### 4.5 One frame (tick) of the main loop

The engine runs one pass per displayed frame; there is no fixed simulation
rate. In one frame, in this order:

1. System task list (engine tasks; includes controller reading: `UNKNOWN`
   which task).
2. Engine updates (six steps, content `UNKNOWN`).
3. Game logic task list (game tasks; the spawned scripts run here). Lab
   trace (session 2): during a song the song timer has already advanced by
   this frame's delta (the delta computed at the end of the previous frame,
   step 8) when the per-frame guitar input logic runs, and the guitar input
   logic and note judging run before the physics step begins. Which of
   steps 1-3 advances the song timer: `UNKNOWN`.
4. Physics step begins (skipped while physics is paused).
5. Render submission for this frame.
6. Physics step ends.
7. End of frame: the frame time is measured.
8. Frame delta computed (4.6).
9. Timer callback scripts run.
10. Zone (venue) streaming update.

### 4.6 Frame time

Measured with the console's high-resolution clock in seconds. Nominal frame
= 1/60 s. If the measured time is negative or more than 100 nominal frames,
it is replaced by 1/60 s; then it is capped at 4/60 s (0.0667 s). Delta
time = that value x the slow-motion factor (1.0 unless a script calls
`SetSlomo`). Scripts read it as `delta_time` (`GetDeltaTime`; with
`ignore_slomo`, the value before the slow-motion factor). The global
`current_deltatime` starts at 0.0167.

### 4.7 Natives the boot path needs

The boot scripts of sections 2-3 call these native functions. What each must
do, as the scripts use it ("result" = parameters it adds to the caller;
"answers" = its true/false):

| Native | Must do / return |
| --- | --- |
| `IsPS3`, `IsXenon`, `GetPlatform` | answer false / true; `GetPlatform` result `platform = Xenon` |
| `GetTerritory` | result `territory` (only read on the other console) |
| `CD`, `NotCD` | answer whether the game runs from its disc (retail: CD true) |
| `English`, `French`, `German`, `Italian`, `Spanish` | answer whether that is the current language |
| `DisplayLoadingScreen`, `HideLoadingScreen` | show / hide a loose loading-screen image (name, `spin_texture`, `spin_x`, `spin_y`, flag `localized`) |
| `GetTrueStartTime` | result `starttime` (ms, not slowed) |
| `GetTrueElapsedTime` | given `starttime`, result `elapsedtime` in ms |
| `MemInitHeap`, `MemPushContext`, `MemPopContext`, `PushMemProfile`, `PopMemProfile`, `GotExtraMemory` | memory heaps (answer `GotExtraMemory`: false on retail: `UNKNOWN`) |
| `InitCOIM`, `MemCardSystemInitialize`, `InitAnimCompressTable`, `InitAnimSystem`, `InitLightManager`, `LightShow_Init`, `LightShow_SetProcessors`, `AllocateDataBuffer`, `EngineConfig`, `InitAtoms`, `SetProgressionMaxDifficulty` | engine set-up with the values of section 2 |
| `LoadPak` | load an archive (path, optional `heap`, flags `splitfile`, `no_vram`) and its QB files |
| `ParseNodeArray` | build a zone's node array (`zone_name`, `array_name`, flag `queue`) |
| `SetScenePermanent`, `CreatePakManMap`, `AddEditableList` | scene / zone map set-up |
| `SetFontProperties`, `SetFontNonProportionalNumbers` | font set-up |
| `IsFmodEnabled` | answer true (sound on) |
| `LoadFSB` | open an audio bank (`filename`, `numstreams`, flag `nowait`); result `fsb_index` |
| `EnableRemoveSoundEntry`, `SetSoundBussParams`, `SoundBussLock`, `SoundBussUnlock` | audio bus control (volumes in dB, `time` in s) |
| `EnableUserMusic`, `IsUserMusicPlaying` | console soundtrack on / off; answer whether one plays |
| `SetShadowRenderingFlags`, `SetShadowMapParams`, `SetShadowProjectionTexture`, `SetScreen`, `GetDisplaySettings` | render set-up; `GetDisplaySettings` result `widescreen` (`true`/`false`) |
| `PlayMovie`, `IsMoviePlaying`, `KillMovie` | Bink playback in a texture slot; answer whether slot N still plays |
| `GetButtonsPressed` | result `makes` (0 = no new press this frame) and `device_num`; optional button-set argument (`startanda`) |
| `GuitarControllerMake` | answer whether the named button was newly pressed on the given controller |
| `IsStandardGuitarControllerPluggedIn` | answer whether an unsupported guitar is attached (name as on disc) |
| `ReAcquireControllers`, `GetEnterButtonAssignment` | controller set-up; result `assignment` (`x` or `circle`) |
| `CheckForSignin`, `RefreshSigninStatus`, `RefreshXUserSigninInfo`, `ClearXUserSigninInfo`, `NetSessionFunc`, `StartGameProfileSettingsRead`, `GameProfileSettingsFinished` | profile sign-in; offline answers are a design choice for the clean room |
| `CreateScreenElement`, `DestroyScreenElement`, `LaunchEvent` | UI elements and focus events |
| `GetRandomValue` | `name`, `integer`, `a`, `b`: result named `name`. With `integer`: a and b are swapped when a > b, then the result is a + floor(u x (b - a + 1) / 65536), where u is a 16-bit value (0 to 65535) from the engine's random generator: both a and b can come out, each of the b - a + 1 values for floor or ceil of 65536 / (b - a + 1) of the u values (no half weight at the ends). Without `integer`: a parameter for the resolution (default 1000, R) is read, k = floor(u x R / 65536), result a + (b - a) x k / (R - 1) as a 32-bit float (so a and b themselves are reachable). The generator's own sequence: `UNKNOWN` here |
| `GetArraySize`, `SetArrayElement`, `StructureContains`, `GotParam`, `AddParams`, `FormatText`, `ScriptExists`, `Change`, `Printf`, `ScriptAssert` | script utilities (`GetArraySize` result `array_size`) |
| `SpawnScriptNow`, `SpawnScriptLater`, `KillSpawnedScript`, `SetSpawnInstanceLimits`, `Wait` | 4.4. `Wait` in seconds: the duration is first truncated to whole milliseconds (seconds x 1000, toward zero), then stored as that many ms x 0.001 s. The wait adds each frame's delta to its elapsed time as a 32-bit float, counting the frame it was started on. Exception seen once: the song-end wait, started on a frame while the game was paused for the song set-up, does not count its start frame. Whether that is because of the pause or because of when in the frame it was started: `UNKNOWN`. What a wait adds on paused frames in general (pause-menu waits do run while paused) is being measured. It ends, and the script goes on, on the first frame where the elapsed time is at least the length. At 1/60 s per frame (delta 0.0166666675) that is 121 deltas for 2 s (120 sum to just under 2.0), 14,867 for 247.757 s and 18,604 for 310.019 s. Measured on two waits, both started after the frame's song-timer step (`gameplay-guitar.md` 8): the song-end wait, started on a paused frame, and the 2 s song-win delay. For a wait started before the step (a script running in the frame's first script pass), whether its start frame counts: `UNKNOWN`. Whether `>=` or `>`: `UNKNOWN` (no sum lands on a length). `Wait 1 gameframe` goes on on the next frame. `GetTime` / `TimeGreaterThan`: `UNKNOWN` (not measured). The song-won transition's 8,000 ms is the transition's own timer, not a script `Wait`; its rule is in `gameplay-guitar.md` 8 |
| `UnPauseGame`, `ToggleMetrics`, `LaunchViewer`, `StartKeyboardHandler`, `Init2DParticles` | engine state / debug (debug ones may do nothing) |

Exact results for the error paths (no disc, no storage, sign-in refused):
`UNKNOWN` (phase 2).

### 4.8 Overwriting a save on this console

When the save already exists and the overwrite was confirmed (every
autosave: Top Rockers' Start in Quick Play, the career's song end or NEW
SONG), the save script resets its timer, removes the current warning popup
and calls `create_overwrite_menu`. Its `case Xenon` has no body of its own,
so it runs the next label's body (`default`): the **SAVING...** popup
("Saving Content. / Please don't turn off your console.") over the screen
that started the save. An empty case running the next case's body is the
switch rule everywhere (`case p2_faceoff case p2_battle case p2_pro_faceoff
<body>`; formats.md, QScript). The popup stays until the timer passes 3 s
(`memcard_wait_for_timer`), then **SUCCESSFUL** ("Overwrite successful.")
for `Wait 1 seconds`, then the next screen: 4 s from the press.

Measured in the original (Xenia, 2026-12-12, GD06-210; frames and times in
refcaps/gd06/fixes/210/original): Quick Play Top Rockers Start -> SAVING...
at +0.22 s, SUCCESSFUL at +3.22 s, setlist at +4.17 s; career fail menu NEW
SONG -> SAVING... at +0.53 s, SUCCESSFUL at +3.61 s, setlist at +4.55 s
(the offsets before the popup include the emulator's input delay).

## 5. Open items for this file

- Time from power-on to the first legal frame, and the real length of
  section 2's steps 3-11: `UNKNOWN` (capture).
- Song timer (lab, dreampolice quickplay): when the song is loaded the timer
  is set to -8.000 s and holds there while the venue loads (the frame delta
  is 1/1000 of the measured frame time in those frames); it then advances
  by exactly the frame delta each frame (1/60 s steps under a fixed 1/60 s
  frame time). Where the -8 s comes from: `UNKNOWN`.
- Script interpreter details: order in which spawned scripts run inside a
  frame, how many instructions a script may run before it must wait, event
  delivery order: `UNKNOWN`.
- Language selection rule: `UNKNOWN`.
