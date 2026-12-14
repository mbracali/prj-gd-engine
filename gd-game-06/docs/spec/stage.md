# gd06 stage: venues, band, cameras, lights (Guitar Hero: Aerosmith, Xbox 360)

Phase 7 (Stage). What the original does on stage during a song, from this
disc's data and this executable. Names in `code font` are keys of the
disc's own data (QB globals, profile names, flow states, script names that
the clean room reads from the disc), never names from the executable.
Evidence for every line: `research/STAGE_EVIDENCE.md` (research room only).

Sections: 1 venues and band per song, 2 one frame of stage work and the
camera system, 3 lights and band animation, 4 stage tapes, 5 coverage of
the known gaps.

## 1. Venues and the band on stage

### 1.1 Venue list

The zone list (`LevelZoneArray`, in this order) holds 9 entries. Index is
the position in that list; it is the order used by every "venue index"
below.

| Index | Entry key | Zone archive | Title shown | Poster | Selectable |
| --- | --- | --- | --- | --- | --- |
| 0 | `load_z_hof` | `z_hof` | Hall of Fame | `Venue_Poster_HallFame` | yes |
| 1 | `load_z_nine_lives` | `z_nine_lives` | Moscow | `Venue_Poster_Moscow` | yes |
| 2 | `load_z_JPPlay` | `z_JPPlay` | Half-time show | `Venue_Poster_HalfTime` | yes |
| 3 | `load_z_Nipmuc` | `z_Nipmuc` | Nipmuc High | `venue_poster_HighSchool` | yes |
| 4 | `load_z_MaxsKC` | `z_MaxsKC` | Maxs Kansas City | `Venue_Poster_Max` | yes |
| 5 | `load_z_Fenway` | `z_Fenway` | The Orpheum Theatre of Boston | `Venue_Poster_Fenway` | yes |
| 6 | `viewer` | `z_viewer` | viewer | - | debug only |
| 7 | `load_z_credits` | `z_credits` | credits | - | debug only |
| 8 | `load_z_soundcheck` | `z_soundcheck` | soundcheck (menus) | - | debug only |

A "debug only" entry is never offered to the player, but it is still in
the list: the random quickplay venue (1.3) can reach it only if its
`venue_<name>` tag has `unlocked = 1`; on a new save no debug entry is
unlocked (`UNKNOWN` whether any path unlocks one).

The disc also holds `z_testlevel_peds` (not in the list, never loaded by a
menu). The downloaded-venue list is empty on the disc.

### 1.2 Career: venue of each tier

Career (`p1_career`) and the general (quickplay, co-op) list share the same
six tiers; each tier has one venue. The venue of a career song is its
tier's venue.

| Tier | Title | Venue | Songs (career order) | Movie after the tier |
| --- | --- | --- | --- | --- |
| 1 | 1. Getting the band together | Nipmuc High | dreampolice, alltheyoungdudes, makeit, unclesalty, DrawTheLine | AO_short_2 |
| 2 | 2. First taste of success | Maxs Kansas City | ihatemyselfforlovingyou, alldayandallofthenight, NoSurprize, Movinout, sweetemotion | AO_short_3 |
| 3 | 3. The triumphant return | The Orpheum Theatre of Boston | CompleteControl, PersonalityCrisis, livinontheedge, ragdoll, loveinanelevator | AO_short_4 |
| 4 | 4. International Superstars | Moscow | shesellssanctuary, kingofrock, NobodysFault, brightlightfright, walkthiswayrundmc | AO_short_5 |
| 5 | 5. The Great American Band | Half-time show | HardToHandle, alwaysontherun, backinthesaddle, beyondbeautiful, dreamon | AO_short_6 |
| 6 | 6. Rock 'N Roll Legends | Hall of Fame | catscratchfever, sextypething, bossjoe (career only), mamakin, ToysInTheAttic, trainkeptarollin | singleplayer_end |

Movie `AO_short_1` plays before tier 1. Bonus songs (11) use Nipmuc High
as their tier venue; the downloaded-songs tier also names Nipmuc High.

When a tier is unlocked (career start, and each tier completion) the
current venue becomes that tier's venue, and the tags `venue_<zone name>`
and `<band checksum><zone name>` get `unlocked = 1`. In co-op progression, the
next tier's venue is unlocked when the 5th song of the current tier has
more than 2 stars (tiers 1-5).

### 1.3 Venue in the other modes

| Mode / flow | Venue rule |
| --- | --- |
| Career (`career_select_venue_fs`), face-off (`mp_faceoff_select_venue_fs`) | the player picks one on the venue screen; leaving it with Back restores the venue that was current when the screen opened |
| Quickplay, 1 player (`quickplay_setlist_fs` -> start) | **random**: n = number of venues in the zone list whose `venue_<name>` tag has `unlocked = 1`; draw an integer k in [0, n - 1] with the script random draw (`boot.md` 4.7, `GetRandomValue`); the venue is the (k+1)-th unlocked entry in zone-list order (1.1) |
| Co-op quickplay (`p2_quickplay`) | no venue change at song start: the current venue stays (`UNKNOWN` which venue that is after the co-op menus) |
| Attract mode | the entry's venue (`boot.md` 3.2) |
| Credits song | `z_credits` |
| Menus | `z_soundcheck` |

Quickplay 1 player also draws, in this order, before the venue:

1. the guitarist: the list of guitarist profiles that player 1 can select
   (unlocked), in character-select order; one drawn with an integer in
   [0, count - 1];
2. outfit and style: for Joe Perry, Brad Whitford and Tom Hamilton, outfit
   1 styles 1-6; for every other guitarist, outfits 1-2 styles 5-7; a
   candidate is kept if its `Guitarist_<name>_Outfit<o>_Style<s>` tag says
   unlocked, or if that tag does not exist; one candidate drawn in
   [0, count - 1] (outfit-major, style-minor order); a character with no
   outfits gets outfit 1 style 1;
3. the guitar: one of the guitars player 1 can select, drawn in
   [0, count - 1];
4. the venue (above).

Draw order: guitarist, outfit, guitar, venue: 4 integer draws from the
script generator before the song loads.

### 1.4 Bands

A song names a band (`band` field of its song entry); a song without one
uses `default_band`. A band names a profile for each slot. Slots: Guitarist,
Bassist, Rhythm, vocalist_male, vocalist_female, vocalist2, Drummer, plus
optional `<slot>_instrument` overrides (`guitarist_instrument`,
`bassist_instrument`, `rhythm_instrument`).

| Band | Guitarist | Bassist | Rhythm | Vocalist (male) | vocalist2 | Drummer | Player keeps own guitarist |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `default_band` | Axel | bassist | Rhythm | singer | - | drummer | yes |
| `dmc_band` | Axel | bassist | Rhythm | Singer_DMC | - | drummer | yes |
| `aerosmith_band` (TimRappTest only) | JoeP | Aero_TomH | Aero_BradW | aero_singer | - | aero_drummer | no |
| `aerosmith_band_<song>` (26 bands, one per Aerosmith song) | JoeP (or a JoeP variant, below) | Aero_TomH | Aero_BradW | aero_singer (or a variant, below) | - | aero_drummer | no |
| `aerosmith_band_walkthiswayDMC` | JoeP | (none) | (none) | Singer_DMC | Aero_Singer_walk | aero_drummer | no |
| `JoePerryProject_Band_shakinmycage` | JoePshakinmycage | Aero_TomH | Aero_BradW | aero_singer | - | aero_drummer | no |

The female vocalist profile is `singer_female` in every band.

Variants inside the Aerosmith bands: Guitarist `JoePRagdoll` (ragdoll),
`JoePSweetEmotion` (sweetemotion), `JoePProject` (talktalking, Mercy),
`JoePshakinmycage` (shakinmycage); vocalist `Aero_Singer_Miracas`
(sweetemotion), `Aero_Singer_Harmonica` (ratsinthecellar, pink),
`Aero_Singer_Alt` (dreamon). The instrument of each slot per song is the
band's `<slot>_instrument` field (disc data, `guitar_band_profile_data`
section); `random_tom_guitar` as the bassist instrument means: one entry of
`TomH_Guitars` drawn with an integer in [0, count - 1] when the bassist is
created.

Song -> band (from the song list; the song's `singer` field in brackets:
male unless noted; "none" = no vocalist):

- `default_band`: alldayandallofthenight, alltheyoungdudes, alwaysontherun,
  catscratchfever, CompleteControl, dreampolice, HardToHandle,
  ihatemyselfforlovingyou (female), PersonalityCrisis, sextypething,
  shesellssanctuary, and the 4 placeholders.
- `dmc_band`: kingofrock (vocal animation archive
  `Singer_DMC_Anims_kingofrock`).
- Aerosmith bands: backinthesaddle, beyondbeautiful, brightlightfright,
  combination, DrawTheLine, dreamon, joeperryguitarbattle (none),
  kingsandqueens, kingsandqueenscredits, letthemusicdothetalking,
  livinontheedge, loveinanelevator, makeit, mamakin, Mercy (none),
  Movinout, NobodysFault, NoSurprize, PandorasBox, pink, ragdoll,
  ratsinthecellar, shakinmycage (none), sweetemotion, talktalking (none),
  ToysInTheAttic, trainkeptarollin, unclesalty, walkthisway,
  walkthiswayrundmc. Each uses `aerosmith_band_<song>` (sweetemotion uses
  `aerosmith_band_miracas`, joeperryguitarbattle
  `aerosmith_band_joeperrybossbattle`, shakinmycage
  `JoePerryProject_Band_shakinmycage`).
- No band field: bossjoe, credits, tutorials, sync tests (they use
  `default_band`).

The attract-mode entries also carry a `band` value (`default_band`,
`aerosmith_band`, and `aerosmith_band_dmc`, a name that no band on the disc
has); the band on stage in attract mode comes from the song entry (as
above), not from that value: `UNKNOWN` whether the attract value is read at
all.

### 1.5 Who is on stage (rule)

At song load, with the venue already loaded:

One player (`current_num_players = 1`):

1. Guitarist slot: the player's own character, outfit, style and guitar,
   **except** when the song's band is not `default_band` or `dmc_band` and
   has no `allow_player_selected_guitarist` (every Aerosmith band). Then
   the band's Guitarist profile replaces the player's character for that
   song, with outfit and style from 1.6, and the guitar is the band's
   `guitarist_instrument` if it names one, else the profile's own guitar.
   The player's own choice is saved and restored after the song (not in
   `training` or `practice` mode, where nothing is replaced).
2. Drummer: the band's Drummer profile.
3. Bassist: the band's Bassist profile, if the band has one; else no
   bassist. Guitar: `bassist_instrument` if the band has one, else the
   bass the player chose in the store (`current_bass_model`) when set,
   else the profile's own.
4. Vocalist: by the song's `singer` field: `none` -> no vocalist (and no
   second vocalist); `female` -> the band's vocalist_female; any other
   value or no field -> the band's vocalist_male. If the song names a
   `singer_anim_pak`, that archive is loaded for the vocalist.
5. If the band has vocalist2: the Rhythm slot is emptied and a second
   vocalist is created from vocalist2. Else the Rhythm slot gets the
   band's Rhythm profile (created like a bassist, with
   `rhythm_instrument` when given), or is emptied if the band has none.

Two players (`current_num_players = 2`): no vocalist; the Guitarist slot
holds the lead player's character and the Bassist slot the other player's
(player 2 is lead in `p2_coop` / `p2_quickplay` when player 1's part is not
guitar); the Drummer is the song band's Drummer. No band replaces a
player's character in 2-player songs, except the boss slot in a boss song
(the Bassist slot then shows the boss's character). Boss: `bossjoe`'s boss
is profile `JoeP` ("Joe Perry").

If `disable_band = 1` nothing is created (debug).

Profiles named in the bands (all on the disc, type and body):

| Profile | Type | Body | Stance | Animation set |
| --- | --- | --- | --- | --- |
| Axel (default guitarist; replaced by the player's choice) | Guitarist | per outfit/style | Stance_A | axel_animations |
| bassist | Bassist | Bassist | Stance_A | bassist_animations |
| Rhythm | Bassist | Rhythm | Stance_A | Rhythm_animations |
| drummer | Drummer | Drummer | Stance_A | drummer_animations |
| singer | vocalist | Singer_Male | Stance_A | singer_male_animations |
| singer_female | vocalist | Singer_Female | Stance_A | singer_female_animations |
| Singer_DMC | vocalist | Singer_DMC | Stance_A | singer_DMC_animations |
| JoeP, JoePRagdoll, JoePsweetemotion, JoePProject | Guitarist | Guitarist_JoeP_Outfit1_Style1 (replaced, 1.6) | Stance_A | JoeP_animations (JoePRagdoll: JoeP_SlideGuit_animations) |
| JoePShakinMyCage | Guitarist | Guitarist_JoeP_Outfit2_Style1 | Stance_A | JoeP_animations |
| Aero_TomH | Bassist | Aero_Bassist (replaced, 1.6) | Stance_A | TomH_animations |
| Aero_BradW | Bassist | Aero_Guitar (replaced, 1.6) | Stance_A | BradW_animations |
| aero_drummer | Drummer | Aero_Drummer (replaced, 1.6) | Stance_A | drummer_animations_JoeyK |
| aero_singer, Aero_Singer_Alt, Aero_Singer_Miracas, Aero_Singer_Harmonica | vocalist | Aero_Singer (replaced, 1.6) | Stance_A | singer_StevenT_animations |
| Aero_Singer_walk | vocalist | Aero_Singer_Walk | Stance_A | singer_StevenT_animations |

Profiles on the disc that no band and no select screen uses during a song:
`Singer_Bret`, `Singer_Bret_Alt`, `Singer_Alt`, `Singer_Female_Alt`,
`BoneMan_Axel` (debug only, plus the `satan` "Lou" debug profile).

### 1.6 Aerosmith bodies per venue

The Aerosmith members wear a different outfit in each venue. The body is
chosen from the venue loaded at the moment the member is created:

| Venue | Joe Perry (JoeP, JoePRagdoll, JoePsweetemotion) | Tom Hamilton (Aero_TomH) | Brad Whitford (Aero_BradW) | Steven Tyler (Aero_Singer*) | Joey Kramer (aero_drummer) |
| --- | --- | --- | --- | --- | --- |
| Nipmuc High | outfit 1 style 2 | Guitarist_TomH_Outfit1_Style2 | Guitarist_BradW_Outfit1_Style2 | Aero_Singer_Nipmuc | Aero_Drummer_Nipmuc |
| Maxs Kansas City | outfit 1 style 3 | ..._Style3 | ..._Style3 | Aero_Singer_MaxKC | Aero_Drummer_MaxKC |
| Orpheum (Fenway) | outfit 1 style 4 | ..._Style4 | ..._Style4 | Aero_Singer_Orpheum | Aero_Drummer_Orpheum |
| Moscow (nine_lives) | outfit 1 style 5 | ..._Style5 | ..._Style5 | Aero_Singer_Nine_Lives | Aero_Drummer_Nine_Lives |
| Half-time (JPPlay) | outfit 1 style 6 | ..._Style6 | ..._Style6 | Aero_Singer_JPPlay | Aero_Drummer_JPPlay |
| Hall of Fame / any other | outfit 1 style 1 | profile body (Aero_Bassist) | profile body (Aero_Guitar) | profile body (Aero_Singer) | profile body (Aero_Drummer) |

JoePShakinMyCage always wears outfit 2 style 1; JoePProject and any other
non-JoeP guitarist forced by a band wears outfit 1 style 1.
`Aero_Singer_walk` (walkthiswayrundmc) keeps its own body in every venue.

### 1.7 Open items for section 1

- No global `use_player_selected_guitarist` exists on the disc; the scripts
  test it before replacing the guitarist. A missing global must compare as
  not equal to true for the replacement to happen: expected, but
  `UNKNOWN` until measured (lab request L-S1 below).
- Boss song (`bossjoe`): number of players on stage during the battle,
  and whether the vocalist is present: `UNKNOWN`.
- Co-op quickplay venue: `UNKNOWN`.

## 2. One frame of stage work, and the camera system

### 2.1 Where stage work sits in a frame

The stage systems that the disc scripts drive run as spawned scripts in
step 3 of the frame (`boot.md` 4.5, game logic task list). Started at song
start by the gem scroller, in this order, after the gem, fretbar and input
iterators of each player: the light-show iterator (2.6 / 3.1), then the
camera-note iterator (2.3), then one event iterator per entry of the song
event table. Each of them checks its next chart note once per frame and
then waits 1 game frame; when a note is due, it handles that note and
checks the next one in the same frame, so several notes due in one frame
are all handled in that frame, in chart order.

A chart note is due when (song time in seconds x 1000, as a 32-bit float)
+ the iterator's offset >= the note's time in ms. Offsets:

| Iterator | Offset (ms) | Effect |
| --- | --- | --- |
| camera notes | the gem scroller's local `gem_offset`: -66 on Xbox 360 (`time_gem_offset` = `xenon_gem_offset`, gameplay-notes-r2 Round 23; the songs' own `gem_offset` is 0) | note handled on the first frame whose song time reaches note time + 66 ms |
| light-show notes | `gem_offset` + `lightshow_offset_ms` (-66 + 100 = 34) | note handled 34 ms before its chart time |

Both iterators are spawned by `gem_scroller` (player 1) with its local
`gem_offset`, after the lag calibration is applied (Round 23). The song's
`gem_offset` field is not this value (round 2, R2-1).

What runs in steps 1, 2, 4-6 for the stage (camera morph update, bone
evaluation, light blending, crowd, physics of hair and accessories) and in
which order: `UNKNOWN` (lab request L-S2).

### 2.2 Random numbers used by the stage

The stage draws from the engine's script generator ("generator A"); every
`GetRandomValue` with `integer`, every `random_range` (QScript op 0x30) and
the camera filter in 2.4 use it. A second generator ("generator B") is used
only by the op `random_range2` (0x38) and a few other script ops.

Generator A keeps three 32-bit words (x, a, c). Seeding with s sets x = s,
a = 314,159,265, c = 178,453,311. One draw for a range of n values:

1. x <- a x x + c (modulo 2^32);
2. a <- (a XOR x) + (x shifted right by 4 with sign);
3. c <- c + (x shifted right by 3 with sign) - 269,488,144 (modulo 2^32);
4. result = ((x AND 65,535) x n) shifted right by 16 (signed 32-bit
   product), a value in [0, n - 1].

`GetRandomValue a b integer` is a + one draw with n = b - a + 1
(`boot.md` 4.7). `random_range (lo, hi)` with two whole numbers (both
within 0.00001 of an integer) is an integer in [lo, hi] drawn the same way
(n = hi - lo + 1); with other values it is a float lo + draw(32,761) x (hi -
lo) x 0.000030525. So the camera script's `random_range (3.0, 8.0)` gives a
whole number of seconds, 3 to 8, each with weight floor or ceil of 65,536 /
6 of the 16-bit values.

Generator B: same three steps on its own three words (seeded with the same
s, the same a and c).

Seed: the engine seeds both with s = 107,482,099 at start-up. It reseeds
both with the millisecond clock only when it has to create the console's
16-character machine id. That happens only when the website item of the
online menu is selected (`online_menu_select_website` ->
`create_link_text`, which asks for the link code with `NetSessionFunc
func = get_agora_token`) and no machine id is saved yet; with a saved id
there is no reseed. No disc script calls
`Randomize` (which would also reseed both from the clock). The six words
are stored in the replay buffer when a song starts in record mode
(`GetRandomSeeds`) and restored by the replay (`SetRandomSeeds`). The
generator is shared by everything that draws (menus, attract mode, quickplay
character and venue, cameras, crowd), so the stage sequence of a song
depends on every draw since start-up: a stage tape records the six words on
its first line (section 4).

### 2.3 Camera notes

A song's camera notes are the disc array `<song>_cameras_notes` (entries
[time ms, note, length ms]). A note number is mapped through
`CameraCuts_NoteMapping` (disc data, `guitar_cameras` section). In summary:

| Notes | Action |
| --- | --- |
| 0 | allow cuts and cut now |
| 1 | forbid cuts (the current shot is held until note 0 or a forced cut) |
| 3-8 rhythm, 10-15 bassist, 17-22 drummer, 24-29 singer, 31-36 guitarist | shot set `cameras_<member>` with a forced type (`<MEMBER>_Vert_Down`, `_Vert_Up`, `_Orbit_CCW`, `_Orbit_CW`, `_CloseUp`, `_Medium` in that note order) and cut now |
| 38-40 | `cameras_guitar`: GUITAR_CloseUp, GUITAR_Solo_Neck, GUITAR_Solo_Body |
| 42-47 | `cameras_stage`: STAGE_Vert_Down, Vert_Up, Orbit_CCW, Orbit_CW, Low, High |
| 49-54 | `cameras_mid`: MID_Vert_Down, Vert_Up, Orbit_CCW, Orbit_CW, Low, High |
| 56-57 | `cameras_longshot`: LONGSHOT_Low, LONGSHOT_High |
| 59-62 | `cameras_zoom`: ZOOM_In_Fast, In_Slow, Out_Fast, Out_Slow |
| 64-65 | `cameras_pan`: PAN_Singer_Guitarist, PAN_Guitarist_Singer |
| 67-70 | `cameras_dolly`: DOLLY_Front_R, Front_L, Rear_R, Rear_L |
| 72-75 | `cameras_special`: SPECIAL_A-D |
| 77-80 | `cameras_mocap`: the shot named MOCAP01-04 |
| 82 | `cameras_audience`: AUDIENCE |
| 84-85 | `cameras_boss_battle`: PLAYER_CloseUp, BOSS_CloseUp |
| 87-89 | `cameras_singer`: the shot named SINGER_CloseUp01-03 |
| 91 | `cameras_stagediver` |

Other note numbers do nothing. Notes are ignored (not mapped) while
note scripts are off: in `training`, during the walk camera (7 s) and the
star power camera (7 s). A shot-set note ("cut now") with length > 200 ms
makes the next shot last exactly length ms; with length <= 200 ms the
next shot's length is drawn (2.5).

Setting a shot set (by a note, a transition or the scripts) also resets the
forced type to the note's type (or to none), sets the forced name to the
note's name (or none), and resolves the three shot tables (2.4).

### 2.4 Shot tables and shot choice

For the current prefix p (start `cameras`) and venue zone z, each of the
three performance tables (good, normal, poor) is the first that exists of:
`<z>_<p>_<perf>_2p` (2 players), `<z>_<p>_2p` (2 players), `<z>_<p>_<perf>`,
`<z>_<p>`, `default_<p>_<perf>`, `default_<p>`. The performance used for
shots is always **good** on this disc (nothing changes it). So for p =
`cameras`: Nipmuc and Fenway use their own `_cameras_good` table (1 shot:
`good_from_stage`), the other four venues use `default_cameras_good` (1
shot). For any other prefix the three tables are the same array.

Shot counts per venue, one player (`.` = falls back to the `default_`
table; 2-player tables `_2p` exist for most and are listed in the
evidence file):

| Table | default | Nipmuc | MaxsKC | Fenway | nine_lives | JPPlay | hof |
| --- | --- | --- | --- | --- | --- | --- | --- |
| cameras_good | 1 | 1 | . | 1 | . | . | . |
| cameras_longshot | 2 | 6 | 6 | 6 | 5 | 9 | 7 |
| cameras_mid | 7 | 12 | 13 | 8 | 8 | 12 | 12 |
| cameras_stage | 6 | 11 | 14 | 12 | 13 | 15 | 10 |
| cameras_guitar | 3 | 4 | 3 | 3 | 3 | 3 | 3 |
| cameras_guitarist | 6 | 16 | 19 | 16 | 18 | 18 | 15 |
| cameras_singer | 6 | 16 | 19 | 16 | 15 | 19 | 15 |
| cameras_drummer | 6 | 8 | 11 | 8 | 8 | 8 | 8 |
| cameras_bassist | 6 | 10 | 8 | 8 | 9 | 8 | 8 |
| cameras_rhythm | 6 | 10 | 10 | 8 | 8 | 10 | 8 |
| cameras_dolly | 4 | 4 | 4 | 4 | 6 | 5 | 4 |
| cameras_pan | 2 | 2 | 2 | 2 | 2 | 2 | 2 |
| cameras_zoom | 4 | 11 | 6 | 12 | 11 | 6 | 12 |
| cameras_special | 4 | 7 | 6 | 6 | 6 | 6 | 6 |
| cameras_mocap | 4 | 4 | 4 | 4 | 4 | 4 | 4 |
| cameras_audience | 1 | 1 | 2 | 1 | 1 | 1 | 1 |
| cameras_starpower | 1 | 1 | 1 | 1 | 1 | 1 | 1 |
| cameras_intro | 1 | 1 | 1 | 1 | 1 | 1 | 1 |
| cameras_fastintro | 1 | 3 | 3 | 3 | 3 | 3 | 3 |
| cameras_win | 1 | 1 | 3 | 1 | 3 | 3 | 3 |
| cameras_lose | 1 | 2 | 3 | 2 | 3 | 3 | 2 |
| cameras_walk, _encore, _aerosmith_entrance, _stagedive | 1 each | 1 | 1 | 1 | 1 | 1 | 1 |
| cameras_preboss / _preencore / _stagediver | 1 / 1 / 1 | 1/1/1 | ./././ | 1/1/1 | ./././ | ./././ | 1/1/1 |
| cameras_boss | 1 | . | . | . | . | . | 1 |
| cameras_dmcintro | - | - | - | - | 1 | - | - |
| cameras_preaerosmith | 1 | . | . | . | . | . | . |

Choosing a shot (every cut):

1. Candidate filter over the table, in table order. A shot is kept unless
   one of these removes it (each field is read from the shot, or from its
   `params` when the shot itself lacks it):
   - a forced name is set and the shot's `name` differs (or is missing);
   - else a forced type is set and the shot's `Type` differs (or is
     missing);
   - else (no forced name or type) the shot's `Type` equals the previous
     shot's type (a shot without `Type` is kept);
   - `includenodes` given and the guitarist's start node is not in it;
     `excludenodes` given and it is;
   - `includeobjects` given and none of the listed objects exists;
     `excludeobjects` given and one of them exists (shots made in two
     copies, "with singer" and "without singer", use this: songs with no
     vocalist get the copy without);
   - 2 players only: a "leader" exists and the shot's `winplayer` is given
     and differs from it. Leader: in `p2_faceoff` / `p2_pro_faceoff` the
     player whose score x 0.0002 is higher, in `p2_battle` / `p1_career`
     the player whose rock meter is higher; equal values: no leader; other
     modes: no leader;
   - only when the forced type is `closeup`: the shot's `player` is given
     and differs from the dominant player (leader ahead by more than 0.5 in
     the measure above); one extra draw in [0, 99] is made in that case
     and, if it is above `winning_player_camera_percentage` (100), no
     dominant player is used.
2. If no shot is left: shot 0 of the table, no draw. Else one draw k in
   [0, count - 1] (`GetRandomValue`), the shot is the k-th kept shot.
3. The shot's type becomes the "previous type" (none if it has none).
4. Depth of field: the shot's `dof` (or `params.dof`) first screen effect,
   else the "DOF off" effect, set on the background view.
5. Crowd models hidden if the shot has `CrowdOff`, shown otherwise.
6. The shot starts (its control script, 2.5) with the song time of this
   moment as its start time.

### 2.5 Shot length and cut timing

When a shot starts, its length L (seconds) is:

1. if a fixed time is set (none on the disc): that time;
2. else if a "next length" is set (a shot-set note with length > 200 ms,
   or the star power camera's 7,000 ms): that length / 1000, used once;
3. else: d = `random_range (3, 8)` (whole seconds, 2.2); end = now + d x
   1000 ms; end moves to the time of the first light-show note 58
   (the "downbeat" snapshot note) after end, searching forward from the
   last such note found in this song (none left: end stays); L = (end -
   now) / 1000.

The shot is replaced (a cut) on the first frame on which cuts are allowed
and either the song time >= start + L x 1000, or "cut now" is set, or a
forced change time is set and is less than (song time - start). The next
shot is chosen when the previous control script ends (same frame or next:
`UNKNOWN`, lab request L-S3).

Control scripts (disc scripts) and what they need from the engine:

| Control | Movement |
| --- | --- |
| static (no control script) | one camera setting, held |
| TwoCam | cut to `cam1`, then move to `cam2` over L |
| HandCam / HandCamSmooth | one camera setting with hand-held shake; types `longshot` and `mid` draw r in [0, 100]: longshot r < 25 -> FOV to 62 over L, r > 95 -> FOV 78; mid r < 5 -> FOV 64, r > 85 -> FOV 82; shake amplitudes position / rotation 0.24 / -0.384 (HandCam) or 0.05 / -0.08 (Smooth), 0.01 / -0.01 while zooming |
| Orbit | orbit about the vertical axis by `orbitangle` degrees over L (pi taken as 3.141) |
| Pan, QuickZoom, ThreePos, SpecialStepMove, OrbitAndMorphTwoCam, FastIntroHold, Encore | disc scripts, same building blocks |

MOCAP shots (`cameras_mocap`) lock to a camera rig: `LockTo`
`<zone>_TRG_Geo_Camera_*` + `locktobone` `bone_camera` (skeleton
`GH3_Camera`: `control_root`, `bone_camera`). The rig is animated by the
song's `<song>_performance` events `SpecialCamera_PlayAnim {obj anim}`
(object `<zone>_<obj>`, played once, held on its last frame): e.g. Make It
plays `GH3_Camera_Steven_MakeIt_1..3` on `TRG_Geo_Camera_Performance`
together with the singer's `GH3_Singer_Steven_MakeIt_*` and
`gh3_camera_joep_mocapb_01/02` on `TRG_Geo_Camera_JoeP`. The camera is the
bone's frame (forward +z, up +y; bind pose: identity). Clips: the
singer's song pak and JoeP's anims pak. A rig with no animation in a song
(MaxsKC `MOCAP02` names `z_Nine_Lives_TRG_Geo_Camera_Performance02`):
what the original shows is `UNKNOWN`; gd06 replaces that entry with a
singer / guitarist close-up.

Camera settings: `LockTo` (world or a band member), `pos`, `Quat` (3
components), `FOV` (degrees), optional `lookat` + `lookatbone` +
`screenoffset`, `time` (morph duration, s), `motion` (`smooth` seen).
Moving between two settings over a time (from code, L-S4 in part):
progress t = elapsed / duration, where duration = trunc(`time` x 1000)
ms. The curve depends on `motion`:

- `smooth`: 3t^2 - 2t^3
- `ease_in`: t^2
- `ease_out`: 2t - t^2
- `linear`: t

Camera morphs and the other camera movers start as `smooth`, so a camera
setting without a recognised `motion` (none, or `gentle`) moves on the
smooth curve. Screen-element morphs differ (`screens.md` 1.3).

`Quat`'s fourth component w = sqrt(1 - clamp(x^2 + y^2 + z^2, 0, 1)),
always >= 0.

`screenoffset` (with a look-at; from code, research 2, and lab-measured):
the camera is first turned to look straight at the target (the
`lookatbone` of the `lookat` member, or `lookatpos`), then turned by two
angles, float32 radians, with h = FOV x pi / 360 (half the horizontal
FOV, the FOV in use, `hfov` if given) and the render aspect 16:9:

- Y = h x `screenoffset.x`; P = (h / (16/9)) x `screenoffset.y`.
- With the camera's three axis rows r0, r1, r2 (r2 = forward) before the
  turn, the rows after it are:
  - r0' = cos Y r0 + sin Y sin P r1 - sin Y cos P r2
  - r1' = cos P r1 + sin P r2
  - r2' = sin Y r0 - cos Y sin P r1 + cos Y cos P r2

  So x = -1 turns the forward axis h toward -r0, and y = +1 turns it
  h / aspect toward -r1. Axes (issue #196, checked against the authored
  Quat of z_MaxsKC `SINGER_Vert_Up01`): in these rows the camera looks
  down **-r2**; r0 = -right, r1 = up. So in camera terms x = +1 turns the
  view right and y = +1 turns it **up**: the disc's usual y = -0.75 tilts
  the view down and puts the look-at bone in the upper part of the frame. It is an angle, not a screen projection: no tan
  and no clamp (|offset| > 1 turns the camera more than half the FOV).
  Without a look-at the offset is ignored.
- Lab (dreampolice bot, all shots with an offset in z_hof, z_JPPlay and
  z_MaxsKC, 110 shots): every camera evaluation fits these rows within
  5e-7. The three V1 shots: z_hof `STAGE_High01` (FOV 37, offset -1.311,
  0.275, from line 873, 7.07 s), z_JPPlay `SINGER_CloseUp04` (FOV 68,
  -0.382, -0.462, from line 7728, 118.82 s), z_MaxsKC `SINGER_Vert_Up01`
  (FOV 72, 0.000, -0.922, from line 4263, 61.07 s). Recovering the offsets
  from the logged rows with aspect 16/9 gives the disc values to 3
  decimals, so the aspect is 16:9.
- Captures: `~/.local/share/gd-engine/tapes/gd06/stage/cam/<venue>_dreampolice_bot.jsonl`,
  one line per camera evaluation that applied an offset (several per
  frame): `tick` (the gameplay tape line of the same frame), `song_time`,
  `fov` (full horizontal, degrees), `pre` and `post` (the 4 x 4 matrix
  rows before and after the turn, 16 floats, row 3 is 0, 0, 0, 1: the
  position is not in this matrix). One recording per venue (not a pair).
  Whether a later step (shake, blend) changes the camera before drawing:
  `UNKNOWN`. Whether the original frames the guitarist in `STAGE_High01`:
  by these angles the chest is 24.3 degrees off the centre with a half
  FOV of 18.5, so outside the frame.

The hand-held shake and the look-at drift are given in Stage notes round 2
(R2-5, R2-6). Camera morphs time on the raw millisecond timer, not the
game clock (R2-5).

### 2.6 Transitions (song start, encore, end)

At song start the transition `current_transition` (FASTINTRO when none is
set) runs; its length is `<zone>_<type>_Transition.time`, else
`default_<type>_Transition.time`. Each transition cuts to its own shot set
(with "cut now" and that length as the next shot length):

| Transition | Default length (ms) | Shot set | Venue lengths (ms) |
| --- | --- | --- | --- |
| Immediate | 0 | cameras | - |
| FASTINTRO | 3000 | cameras_fastintro | - |
| intro | 8000 | cameras_intro | Nipmuc 8000, MaxsKC 10000, Fenway 8000, nine_lives 10000, JPPlay 10000, hof 7500 |
| practice | 5000 | cameras_fastintro | - |
| preencore | 8000 | cameras_preencore | - |
| PREAEROSMITH | 8000 | cameras_preaerosmith | - |
| ENCORE | 5000 | cameras_encore | Nipmuc 11000, MaxsKC 12000, Fenway 11000, nine_lives 15050, JPPlay 12000, hof 17400 |
| aerosmith_entrance | 13000 | cameras_aerosmith_entrance | 13000 in all six |
| restartencore, restartboss | 3000 | cameras_fastintro | - |
| preboss | 8000 | cameras_preboss | - |
| boss | 9000 | cameras_boss | hof 9266 |
| songwon, songlost | 8000 | cameras_win, cameras_lose | - |
| dmcintro | 8000 | cameras_intro, then (Moscow only) the venue's own table switches to cameras_dmcintro | nine_lives 15430 |

Two script tables run for a transition, both started at its start: the
venue's (or default) table and the common one (`Common_<type>_Transition`);
each entry runs at its `time` (ms after the start). The venue tables play
the band, prop and effect animations of intros, encores and the Aerosmith
entrance (disc data).

At the end of a transition (song time >= its start + its length), for the
transitions marked `EndWithDefaultCamera` (every one except Immediate),
the cameras go back to `cameras` with "cut now". Those also marked
`SyncWithNoteCameras` (all except preencore, PREAEROSMITH, preboss,
songwon and songlost) instead forbid cuts when the next camera note is less
than 2000 ms away (that note allows them again). In `training` cuts stay
forbidden.

### 2.7 Walk and star power cameras

- Walk camera (a band member walks): shot set `cameras_walk` with a forced
  change after 1000 ms (`max_walk_camera_cut_delay`), note scripts off for
  7 s, then back to `cameras`. Not in `training`, not while the star power
  camera runs.
- Star power camera: one frame after it starts, note scripts off, shot set
  `cameras_starpower`, forced change after 2500 ms, next shot length
  7000 ms; after 7 s back to `cameras`. Skipped in a 1-player song whose
  band is not `default_band`. Started by the engine: the `StarPowerOn`
  native (called by `GuitarEvent_StarPowerOn`, i.e. on each star power
  deploy) starts `do_starpower_camera` only when `current_num_players` = 1,
  and runs it at once up to its first wait (so `using_starpower_camera`
  is set on the deploy frame and the shot set changes one frame later).
  With 2 players there is no star power camera. A deploy while it runs
  does nothing (the script returns while `using_starpower_camera` or
  `using_walk_camera` is true).

### 2.8 Open items for section 2

- Engine-side order of camera, animation, light and physics evaluation in
  a frame (L-S2).
- Shake signal: resolved (round 2, R2-5). Drift slerp details: partly
  open (R2-6).
- Same-frame or next-frame start of the next shot after a cut (L-S3).
- Machine-id reseed: resolved (2.2: website item of the online menu, first
  time only). Star power camera trigger: resolved (2.7).

## 3. Lights and band animation

### 3.1 Light show: notes

A song's light notes are the disc array `<song>_lightshow_notes` ([time
ms, note, length ms]); they are handled 34 ms before their chart time
(2.1: -66 + 100). Every frame in which the light-show iterator checks a note, the
light show is updated once before the check. Mapping
(`LightShow_NoteMapping`, disc data):

| Note | Action |
| --- | --- |
| 76, 75, 74, 73, 72, 71, 70 | mood = intro, verse, chorus, solo, blackout, flare, strobe |
| 69, 68, 67, 66, 65, 64, 62, 61 | colour override = green, red, blue, yellow, white, magenta, orange, purple |
| 63 | colour override off |
| 60 | event `strobetoggle` |
| 58 | event `snapshotchange`, use snapshot positions = yes |
| 57 | event `snapshotchange`, use snapshot positions = no |
| 56 | pyro: the venue's `pyro_script` with the current performance |
| 53 ... 40 | blend time = 1.0, 0.9, 0.8, 0.7, 0.6, 0.5, 0.4, 0.3, 0.25, 0.2, 0.15, 0.1, 0.05, 0.0 s (note 53 -> 1.0, each lower note the next value) |
| 39 | blend time = default (`lightshow_defaultblendtime` = 0.15 s) |

Other notes do nothing. Colour override values (r, g, b, 0-255):
red (255, 0, 0), blue (20, 132, 247), yellow (252, 227, 61), white (255,
255, 255), magenta (240, 79, 255), green (66, 228, 97), purple (162, 80,
232), orange (248, 142, 56). The override is not a time: it changes the
target colour of each light when the next snapshot plays, with
`lightshow_coloroverrideblend` = 0.4 as a mix weight, then the light
blends to that target over the normal blend time (round 2, R2-3). Lights
in `LightShow_ColorOverrideExcludeLights` (52 venue lights, disc data)
are not recoloured, and nothing is recoloured while the performance is
poor.

### 3.2 Light show: start, moods, performance, snapshots

At song start (if `lightshow_enabled` = 1 and the song has light notes):
colour override off, blend time default and enabled, guitarist spotlight
flag on, bassist spotlight flag on only with 2 players; the venue tables
`<zone>_lightshow_mapping`, `<zone>_snapshots`, `<zone>_lightshow_processors`
(all six venues have an empty processor list) are installed; the light show
becomes active with performance = medium and mood = intro. If the mapping
or snapshot table is missing the light show does not run for that song.

State: mood (intro, verse, chorus, solo, blackout, flare, strobe, fail,
win) and performance (poor, medium, good). For each pair the venue mapping
gives a processor and a snapshot list; e.g. Nipmuc High:

| Mood | poor | medium | good |
| --- | --- | --- | --- |
| intro | Poor_Generic, [poor01] | Intro_Generic, [Verse01, Verse02] | Intro_Generic, [Chorus01, Chorus02] |
| verse | Poor_Generic, [poor01] | Verse_Generic, [Verse01, Verse02] | same as medium |
| chorus | Poor_Generic, [poor01] | Chorus_Generic, [Chorus01, Chorus02] | same |
| solo | Poor_Generic, [poor01] | Solo_Generic, [solo01, Solo02] | same |
| fail / win | Fail_Generic [poor01] / Win_Generic [Chorus01, Chorus02] (any performance) | | |

(The other venues: same structure, their own lists; medium/good intro
lists per venue: MaxsKC [Verse_Medium01, 02] / [Chorus_Medium01-03],
Fenway [Verse01-03] / [Chorus01, 02], Moscow [Verse01-03] /
[Chorus01-03], Half-time [Verse01-03] / [Chorus01, 02], Hall of Fame
[Verse01-03] / [Chorus01-03]; poor [poor01] everywhere.)

When the mood or the performance changes: the venue's transition scripts
for that change run (Nipmuc High: `z_Nipmuc_Performance_Changed` on a
performance change), the current processor's exit script runs, the
light-state node flags are recomputed (all off, then the flags listed for
the new performance in `lightshow_statenodeflagmapping`, then, unless the
performance is poor, the flags for the new mood), and the new processor's
enter script runs. The disc processors:

| Processor | Enter | On events |
| --- | --- | --- |
| Poor_Generic | next snapshot (positions yes, remembered) | nothing (waits for `snapshotchange`, does not change) |
| Intro/Verse/Chorus/Solo/Fail/Win_Generic | next snapshot (positions yes, remembered) | each `snapshotchange`: next snapshot (positions from the note: 58 yes, 57 no; remembered) |
| Blackout_Generic, Flare_Generic | next snapshot (positions yes, not remembered); in the viewer zone only, intensity and specular first scaled by 0.25 (cleared on exit) | nothing |
| Strobe_Generic | blend time disabled | alternates on each `strobetoggle`: next snapshot (positions no, not remembered), then back to the snapshot that was showing when the strobe started at intensity 1.0 |

"Next snapshot" (list of n names): a counter k (one for the whole light
show) is taken modulo n. When positions = yes: if n > 1 and entry k is the
last remembered snapshot, k advances by 1 (mod n); then if n > 2 and entry
k is the last played snapshot, k advances again. Entry k is played with
the current blend time; it becomes the last played snapshot, and (positions
= yes) the remembered one; then k increases by 1. No random draw.
k is set to 0 only by `LightShow_Init`, which runs once, in
`guitar_startup` at boot (boot.md 2). k does not reset at song start: it
carries over from song to song (and from the attract mode) for the whole
power-on session.

A snapshot (venue data, `<zone>_snapshots.<name>`) is a list of light
settings: light id, r, g, b (0-255), intensity, specular intensity,
attenuation start and end, and for some lights position / direction.
Playing a snapshot moves every listed light from its current values to the
snapshot's over the blend time, on the smooth curve 3t^2 - 2t^3 with t =
whole elapsed ms / whole duration ms (round 2, R2-2). With the blend time
disabled (strobe), each light takes the entry's own `time` (default 0:
at once) and `motion`. What "positions" changes: `UNKNOWN`.

The performance follows the player's health on every rock meter change
(hit, miss, bad strum, sustain release), and the processor is re-entered
only when the new mood/performance pair maps to a different processor
(round 2, R2-4). The camera performance is not affected (2.4).

Pyro (note 56): the venue's pyro script draws particles from the engine's
other random source (`tapes.md`, "Random draws": 6 frames x 24 draws).

### 3.3 Band animation: what starts each animation

Iterators started at song start (step 3, spawned after the player's gem
iterators; not in training mode). Lead times are added to the song time
when testing whether a note is due, so the animation starts that many ms
before the note:

| Iterator | Member | Reads | Lead (ms) | Effect |
| --- | --- | --- | --- | --- |
| strum | each guitar-type member | the expert chart of its part (`<song>_song_<part>expert`) | 250 (`strum_anim_lead_time`) | each note with length > 0: a strum event with the note length (only while the member is "playing") |
| fret fingers | same | same | 250 | finger poses (engine) |
| fret position | same | `<song>_anim_notes`, notes 118-127 (guitar), 84-93 (rhythm), 101-110 (bass) | 250 | a fret-hand position event per note |
| drums | drummer | `<song>_drums_notes` | 567 (`drum_anim_lead_time`) | drum hits (engine) |
| cymbals | drummer | `<song>_drums_notes` notes 41-45 and 53-57 | 100 (`cymbal_anim_lead_time`) | cymbal wobble animations: 44/56 -> cymbal 1, 45/57 -> 2, 43/55 -> 3, 41/42/53/54 -> 4, from the drummer's `cymbal_anims` |
| count-off | drummer | stick taps | 640 (`stick_tap_lead_time`) | stick taps |
| face-off | both players (p2_faceoff) | `<song>_faceoff<p1/p2>` | 250 | |
| event iterators | any | `<song>_scripts`, `_anim`, `_triggers`, `_cameras`, `_lightshow`, `_crowd`, `_drums`, `_performance` text events (lead 0, except lightshow 100) | | each event's script started with its params |
| note-map iterators | crowd, drummer | `<song>_crowd_notes` (`Crowd_AutoNoteMapping`: 72 applause, 73 surge fast, ...), `<song>_drums_notes` note 70 = count-off | 0 | |

Which part each member reads, one player: the player's member reads the
player's part; Bassist reads `rhythm_` (bass) chart and bass fret notes;
Rhythm reads `aux_` and rhythm fret notes; when the song has
`rhythm_track = 1` the bassist reads `aux_` and the rhythm player
`rhythm_` (or `rhythmcoop_` with `use_coop_notetracks`).

`<song>_performance_notes` is on the disc but nothing reads it.

Body animation loop: each member runs a loop that plays its current
animation for its anim set and stance (blend 0.2 s by default), choosing
the clip by the song tempo (engine), and changes stance when a new stance
is pending. The per-song and per-section choices (idle, play, special,
win, lose, intro, walk) are disc scripts (`guitar_anim_tree`,
`guitar_hand_events`, the venues' transition tables).

Clip choice (`hero_play_tempo_anim_cfunc`, each time a member starts an
animation `Anim`): the clip list is
`<anim_set>.<stance>.<Anim>.<performance>.<tempo>` (anim set data, e.g.
`axel_animations.Stance_A.idle.good.slow`); a missing level means no clip
and the script does not play one.
- Performance (good / normal / bad) from a health value h: the member's
  player's `current_health` (player 1 when the member is player 1's band
  member or `current_num_players` = 1; player 2 when it is player 2's band
  member; player 1 when `game_mode` is empty or `p2_coop`; otherwise no
  health and the performance is good). h < 0.66 -> bad; 0.66 <= h <= 1.33
  -> normal; h > 1.33 -> good (float32 constants 0.66 and 1.33).
- Tempo: beats per minute b = (1000 / beat time ms) x 60 in float32, from
  `player1_status.current_song_beat_time` (no value or 0: b = 100). b <
  (`slow_tempo` + `med_tempo`) / 2 = 95 -> slow; b < (`med_tempo` +
  `fast_tempo`) / 2 = 130 -> med; else fast (`slow_tempo` 75,
  `med_tempo` 115, `fast_tempo` 145).
- From the list of n clips: n = 1: that clip, no draw. n > 1: i = draw(n)
  from generator A (2.2); if clip i is the member's last played clip, a
  second draw j = draw(n - 1), and j = i + 1 when j = i; the clip is entry
  j. So each band-loop clip choice uses 1 or 2 generator A draws. n = 0:
  does not occur (no empty tempo list in the disc's anim sets).
- The clip plays with the call's blend time; motion extraction off when
  the stance is `stance_frontend` or `stance_frontend_guitar`, else on;
  the clip becomes the member's last played clip.

The other engine parts (animation blending, finger and drum solvers) are
`UNKNOWN` here (lab request L-S6). The frame each animation starts: the
frame on which its iterator finds the note due (2.1) with the lead above.

Drummer count-off stick taps (from the scripts and the anim-tree data,
research 2):

- None in two-player play: the band's simple-animation call returns at
  once when `current_num_players` = 2.
- The drummer's tree, top to bottom: constraint bones; ragdoll; IK (both
  hand chains); a partial switch of the cymbals branch over `face` and an
  apply-difference of `BodyTwist` over a partial switch of `arm_branch`
  (a modulate, strength 1.0, over the partials `DrummerLeftArm`,
  `DrummerRightArm`, `leftfoot`, `rightfoot`, where the drum hits play)
  and `body`. A tap plays as a full-body animation in `body`, not as an
  arm partial.
- Each tap first turns the arms off over its blend time (default
  `disable_arms`). Blend 0: `arm_branch` strength to 0.0 over 2.0 s.
  Blend > 0: `arm_branch` gets a start-blend with curve [0.0, 1.0] over
  that time (whether that runs from full arms to none: `UNKNOWN`; turning
  the arms on uses [1.0, 0.0]). Both hand IK chains go to 0.0 over the
  blend time. The tap then starts in `body` over the blend time; at blend
  0 the ragdoll is reset and the position snapped.
- 0.25 s before the tap's end the arms come back: `arm_branch` curve
  [1.0, 0.0] and the IK chains to 1.0, each over 0.25 s. At the end the
  stance returns to Stance_A and the drummer goes back to its idle loop.
- Order: the first count-off note plays `sticktap_into_l` (blend 0); the
  script waits for its end, then plays `sticktap_l` (blend 0). Each later
  note: a 12/30 s wait, then `sticktap_l` with blend 0.2.

### 3.4 Open items for section 3

- Snapshot blend curve and disabled blend time: resolved (R2-2). The
  meaning of "positions": open. The counter reset is resolved (3.2).
- Performance change rule for lights: resolved (R2-4).
- Tempo-based clip choice and its draws: resolved (3.3); L-S6 confirms.

## 4. Stage tapes

### 4.1 Format (proposal, stage format 1)

File: `~/.local/share/gd-engine/tapes/gd06/stage/<venue>_<song>_<inputs>_<n>.jsonl`,
n = 1 and 2 for the two identical recordings. One JSON object per line,
one line per frame from the first frame of the song transition to the
song's end. Keys, in this order:

| Key | Type | Meaning |
| --- | --- | --- |
| `frame` | int | frame number from the first line (0) |
| `song_ms` | float | song time at the start of the frame's game logic (ms) |
| `dt` | float | the frame's delta time (s) |
| `rng_a` | [u32, u32, u32] | generator A words (x, a, c) at the start of the frame; line 0 also has `rng_b` |
| `draws` | array of [n, result] | every generator A draw of the frame, in order (n = range size) |
| `notes` | array of [kind, time, note, length] | chart notes handled this frame, kind = `cam`, `light`, `anim`, `drums`, `crowd`, `event` |
| `cam` | object | `table` (array name), `index` (in the table), `name`, `type`, `start_ms`, `len_ms`, `pos` [x,y,z], `quat` [x,y,z,w], `fov` (deg), `lock` (object name), `dof` (screen-effect name), `crowd` (0/1), `pre_shake` {`pos`, `quat`} (the morphed camera before shake) — values as used to draw this frame |
| `light` | object | `mood`, `perf`, `snap` (last played), `remembered`, `counter`, `blend_s`, `override` (colour name or `off`), `lights`: for the venue's 4 sample lights below, [r, g, b, intensity] after blending |
| `band` | object | per member present (`Guitarist`, `Bassist`, `Rhythm`, `vocalist`, `vocalist2`, `Drummer`): `profile`, `body`, `stance`, `anim` (clip name), `anim_t` (s into the clip), `blend` (0-1 of the newest clip), `root` [x,y,z], `bones`: world positions of `head`, `chest`, `l_hand`, `r_hand` [x,y,z] |

Sample lights (first 4 lights of the venue's `poor01` snapshot, disc
order). Positions in metres, world space of the venue. Floats as the game
holds them (32-bit), printed with 9 significant digits.

`cam.quat` convention (lab, 2026-12-10): the shot-table convention
(`quat` of the camera structs, as our engine holds it). The lab's camera
hook (821C3AA0) logs a row-major 4x4 `m` per camera; let A be the 3x3 with
A[i][j] = m[4*j + i] (the transpose of the logged upper-left 3x3) and
p = (x, y, z, w) the unit quaternion of A (column-vector convention). Then
`quat` = p * (0, 1, 0, 0) = (-z, w, x, -y) (a half turn about the camera's
own Y axis), sign chosen with w >= 0 (q and -q are the same rotation; a
comparison should accept both). The drawn camera (lab, research 4,
replaces the earlier "third call" reading, which logged stack contents
before the call, not the camera): the venue camera update evaluates the
shot's two end cameras (cam1, cam2; position, matrix, fov), morphs them
(position lerp, matrix slerp, fov lerp by the TwoCam factor), applies
shake, then the cut blends, and stores the result as the camera that is
drawn: position, matrix (same row layout as above, same quat rule) and
fov. Stage tapes from 2026-12-10 17:30 hold that stored camera as
`cam.pos` / `cam.quat` / `cam.fov`, and the morphed camera before shake as
`cam.pre_shake` {`pos`, `quat`}. A second camera object is updated every
frame too, parked at (500, -100, -100), fov 68; it is not the venue view.
In GHA the
original's camera shot draws are not reproducible run to run (generator A
is shared with worker-thread effect draws), so a lab stage tape only holds
the moments where both recordings agree.

Comparison: every key except `dt`, `draws` (diagnostic) must match. A
stage replay feeds `dt` and the gameplay inputs of the matching gameplay
tape.

### 4.2 Lab requests (routed through the project manager)

- **L-S1** Who is on stage. In quickplay 1 player, choose guitarist Axel,
  play `makeit` (Aerosmith band) and `dreampolice` (default band), in each
  of the 6 venues: record each member's profile, body and instrument on the
  first song frame. Confirms 1.5 (guitarist replaced by JoeP outfit 1 style
  2-6 per venue) and the missing-global comparison. Also the boss song
  (`bossjoe`, career tier 6): members and `current_num_players` during the
  battle; and the venue after co-op quickplay song select.
- **L-S2** One frame's order: in one frame of dreampolice at 60,000 ms,
  record the order in which these run: song timer advance, camera note
  check, camera morph evaluation (the camera position written), bone
  evaluation of the guitarist, light blend, physics step, render
  submission. Same at 240 FPS (the frame rate must not change the order).
- **L-S3** Cut timing: on dreampolice, for the camera notes at 3,039 ms
  (note 36), 6,961 ms (47) and 10,418 ms (29): the frame on which the note
  is handled, the frame on which the new shot's camera is first drawn, the
  shot index and the draw; and whether the star power camera starts when
  star power is deployed (1 player, default band song).
- **L-S4** Morph and shake: during dreampolice's shot started by note 47
  at 6,961 ms (a TwoCam move of 3,456 ms): camera pos, quat (4 values), fov
  every frame; same for one HandCam shot; and the `motion = smooth` move of
  a FastIntro shot (1.5 s). Gives the curve, the quaternion w and the shake
  signal.
- **L-S5** Lights: on catscratchfever in Hall of Fame: the 4 sample
  lights' [r, g, b, intensity] every frame from 11,400 to 11,900 ms (note 58
  at 11,619, handled at 11,519, blend 0.15 s unless a blend note changed
  it); the counter at song start; the light performance and the rock meter
  on every frame where the performance changes (play badly from 20 s to
  40 s, then well).
- **L-S6** Band: guitarist and drummer clip names and clip times every
  frame from 59,000 to 61,000 ms of dreampolice, and every generator A draw
  of the whole song with the script that made it.
- **Gen A state**: every stage tape records the six seed words on line 0;
  the gameplay tapes' `random` column does not show generator A today, so
  please add a hook on it (the generator used by `GetRandomValue` and
  `random_range`).

### 4.3 Five moments per venue (gate 7)

Record a full stage tape (bot inputs, expert, 60 FPS, then 240 FPS) of the
song below in its venue (venue forced; quickplay would draw it, 1.3). The
gate compares the tape lines at these song times (the first frame whose
`song_ms` is at or after the value):

| Venue | Song (band) | M1 forced cut + 500 | M2 mid TwoCam / move | M3 mood change + 200 | M4 snapshot blend mid | M5 |
| --- | --- | --- | --- | --- | --- | --- |
| Nipmuc High | dreampolice (default) | 3,539 | 8,689 | 3,627 (chorus, note at 3,527) | 31,426 (note 58 at 31,451) | 60,000 |
| Maxs Kansas City | Movinout (Aerosmith) | 6,395 | 11,525 (MOCAP04 shot) | 23,796 (verse) | 39,241 (note 58 at 39,266) | 60,000 |
| Orpheum | CompleteControl (default) | 4,756 | 11,345 | 25,710 (chorus) | 14,255 (note 58 at 14,280) | 60,000 |
| Moscow | NobodysFault (Aerosmith) | 5,266 | 11,915 | 8,270 (solo) | 30,614 (note 58 at 30,639) | 60,000 |
| Half-time show | HardToHandle (default) | 5,172 | 10,753 | 34,827 (chorus) | 14,523 (STAGE_High shot mid; no note 58 in this song) | 60,000 |
| Hall of Fame | catscratchfever (default) | 2,819 | 6,510 | 11,009 (flare) | 11,594 (note 58 at 11,619) | 60,000 |

M1 = second camera note + 500 ms (a forced-type cut: tests the filter and
the draw); M2 = third camera note + half its length (rounded up to the ms); M3 = a mood note's
handling time (100 ms early) + 200 ms; M4 = a note 58's handling time + 75
ms (half of the default 0.15 s blend); M5 = 60,000 ms (band clips, crowd).

## 5. Known gaps of our port (agents/AUDIT.md) and the spec items that cover them

| Gap (AUDIT gate 7 / F12) | Spec item |
| --- | --- |
| `Singer_Bret` / `Singer_Bret_Alt`: no skeleton | 1.5: these profiles are on the disc but no band and no select screen puts them on stage; the right test checks only the profiles of 1.4-1.6 |
| `Aero_Singer_walk`: no body animation played | 1.4 / 1.5: it is the second vocalist of walkthiswayrundmc only (Rhythm slot emptied); its animation set is `singer_StevenT_animations`; the song's vocal archive `singer_dmc_anims_wtydmc` is loaded when each vocalist is created (creating the second unloads and reloads it), and which clips it holds for this profile is `UNKNOWN`; band loop 3.3; L-S1, L-S6 |
| BradW x4 / TomH x4: no Starpower anim in Stance_A | 1.5 table (BradW_animations, TomH_animations, stance Stance_A); the star power animation choice follows the 3.3 clip rule (anim set, stance, `Anim`, performance, tempo); with no list for that path no clip plays; L-S6 confirms |
| `Singer_Male + Microphone_ST_*` bone 126 / 127 not in skeleton (118 bones) | 1.5 / 1.6: the Steven Tyler microphones belong to the `Aero_Singer*` profiles, whose body is `Aero_Singer` or its venue body (1.6), never `Singer_Male`; the pairing in the test does not happen in the game |
| z_hof: 26 checkpoints lose the guitarist (STAGE_High01), z_JPPlay 20 (SINGER_CloseUp04), z_MaxsKC 5 (SINGER_Vert_Up01) | 2.4 (shot filter: `includeobjects` / `excludeobjects` copies, target node), 2.5 (control script and length), 1.6 (the right bodies), L-S3 / L-S4 (camera values per frame) and 4.3 (moments) |
| "Right band per song": no test | 1.2-1.6 and L-S1 |
| `--venuetest` 60/240 FPS identical | 2.1 (notes due by song time; several per frame in chart order), 2.2 (draw order), L-S2 |
| Band leaves camera framing | same as the three venues above |
| Lights not checked against anything | 3.1, 3.2, L-S5, 4.3 M3/M4 |

## Stage notes round 2 (2026-12-10, answers OPEN_QUESTIONS Q4 and Q5)

From the original's code and disc scripts, checked against the lab stage
tapes and the lab camera / bone logs of `runs/stage2`. Evidence:
`research/STAGE_EVIDENCE.md`, "Round 2".

### R2-1. Offset of the light and camera iterators

- `gem_scroller` (player 1) spawns `lightshow_iterator` with time_offset
  = its local `gem_offset` + `lightshow_offset_ms`, and
  `cameracuts_iterator` with its local `gem_offset`. That local is
  `time_gem_offset` (-66 on Xbox 360) after the lag calibration (Round
  23). So the lab's -66 is right for both; the "0" of the old 2.1 was the
  songs' own `gem_offset` field, a different value.
- Light notes: handled 34 ms early. Camera notes: handled 66 ms late.
- Lab check (camera logs): Moscow note 57 at 8,170 is due at song time
  8,236; the frame 8,250.0 still draws the old shot, 8,266.7 has no shot
  evaluation, and the new shot is first drawn at 8,283.3. Orpheum note 44
  at 8,498: due 8,564, old shot at 8,566.7, gap 8,583.3, new shot 8,600.0.
  So a cut becomes visible 2 frames after the frame that handles its note.

### R2-2. Snapshot blend curve and its clock

- Each light keeps its start values (colour r, g, b, a and three floats:
  intensity, specular, attenuation) from the moment the snapshot plays,
  and its target values. Every update: value = start + (target - start)
  x f(t), the same f for all channels.
- t = e / d, with e = elapsed whole milliseconds since the play and d =
  trunc(blend time x 1000) ms; t = 1 when e > d or d = 0.
- f is the morph curve of 2.5 chosen by the blender's motion type; the
  light blend uses smooth: f = 3t^2 - 2t^3.
- The clock counts whole ms, so the elapsed time is an integer: the lab
  samples fit e = 133 ms (Moscow M3, frames 133.33 ms apart: f = 0.04836,
  lab 0.04837) and e = 533 ms (Maxs KC M1: f = 0.54943, lab 0.5494).
  That is the "0.35 ms shorter" of Q4.1. Which whole-ms clock (game clock,
  which stops in pause, or raw timer) and its phase against the frame
  song time: `UNKNOWN`; the frame's song time truncated to ms fits both
  samples.
- Blend time disabled (strobe, `LightShow_SetTime enable = false`): the
  light takes `time` (default 0.0 s, so at once) and `motion` from the
  snapshot entry itself.

### R2-3. Colour override (notes 61-69)

- The override is applied when a snapshot plays (not when the note
  arrives): for each light of the snapshot that is not in
  `LightShow_ColorOverrideExcludeLights`, and only if the override is on
  and the performance is not poor, the light's target colour becomes:
  1. c = s + w x (o - s), with s the snapshot colour, o the override
     colour, w = `lightshow_coloroverrideblend` (0.4);
  2. c = c x |s| / |c| (keep the snapshot colour's length; |x| over r, g,
     b);
  3. clamp each of r, g, b to [0, 255] (0 to 1 in the engine's units).
- The light then blends to that target over the normal blend time (R2-2).
  The override note only stores the colour; lights already playing do not
  change until the next snapshot.
- Check, Orpheum M1 (red over Verse02): L0 (245, 210, 255) -> (255,
  162.830, 197.721), L2 (209, 109, 255) -> (255, 80.599, 188.555); lab
  [255, 162.830, 197.721] and [255, 80.599, 188.556].
- Override off (note 63) clears the flag; the next snapshot plays without
  it.

### R2-4. When the light performance changes

- The rock meter's gain and loss code (every hit, miss, bad strum and
  sustain release that changes the health) ends by setting the light
  show's performance from the health of player 1 (the mean of both
  players' health with 2 players, outside boss battles): health <
  `crowd_poor_medium` (0.6666) -> poor; < `crowd_medium_good` (1.3333)
  -> medium; else good. It is skipped in tutorial mode, with
  `crowd_debug_mode` or `end_credits` set, or when the crowd value is 0
  or less.
- `LightShow_SetParams` acts only when the value changes. Then it runs the
  venue's transition scripts and recomputes the node flags (3.2), and
  re-enters the processor (exit script, then enter script, which plays the
  next snapshot) only if the processor named by the mapping for the new
  (mood, performance) differs from the current one. A mood note works the
  same way.
- So medium <-> good, where both map to the same processor (e.g. Nipmuc
  `Verse_Generic`), re-enters nothing: the new snapshot list is used at
  the next `snapshotchange`. poor <-> medium changes processor
  (`Poor_Generic`), so the next snapshot plays at once. Mood notes while
  poor (all moods map to `Poor_Generic`) re-enter nothing.
- This fits both Q4.3 cases: Half-time M3 (no re-entry on a same-processor
  change) and Orpheum M3 (re-entry on a processor change).
- At song start `LightShow_InitEventMappings` sets medium / intro.

### R2-5. Camera hand-held shake (`ccam_enablehandcam`, `ccam_sethandcamparams`)

- A shake signal has amplitude A, center C, period base P and a list of
  whole multiples m (disc: `CameraCuts_SetHandCamParams`):
  - value = A x sum over m of sin(phase x m) / m + C;
  - each frame: phase += dt x 60 x P x pi (dt = frame time, s), wrapped
    to [0, 2 pi);
  - phase at reset = generator A draw in [0, 10000) x 0.0006283185.
- Signals and their disc values: motionx (A 0.034, P 0.013, m 1, 3, 4),
  motiony (A 0.04, P 0.017, m 1, 3, 4), position amplitude (A = the
  script's `amplitudeposition`, P 0.0023, m 1, 16), rotation amplitude (A
  = `amplituderotation`, P 0.0023, m 1), drift allowed amplitude (A 0.4,
  C 1.0, P 0.02, m 1). All centers 0 except the last.
- Script amplitudes (position / rotation): HandCam 0.24 / -0.384,
  HandCamSmooth and HandCamZoom2 0.05 / -0.08, while zooming 0.01 / -0.01
  (also the defaults of `CameraCuts_SetHandCamParams`). TwoCam uses them
  with `UseHandCam` / `UseHandCamSmooth`; Orbit turns shake off and keeps
  drift (`CameraCuts_SetHandCamDriftOnly`).
- Applied after the shot's camera is evaluated (after the look-at and the
  screen offset of 2.5), when shake is on:
  - k = `zoomstabilitymap` on the current FOV: 1.3 at FOV <= 30, 0.7 at
    FOV >= 100, linear between;
  - position += ap x mx x r0 + ap x my x r1 (camera right and up rows; ap
    = position amplitude signal, mx / my = motionx / motiony);
  - the camera is turned by two rotations, angles k x ar x mx and k x ar
    x my (ar = rotation amplitude signal), about two camera axes (yaw and
    pitch; which axis takes which angle: `UNKNOWN`).
- Reset (new phases) draws 5 values from generator A (4 for the four
  shake signals, 1 for the drift signal). When the reset runs (each
  `ccam_enablehandcam`, each shot, or once per camera): `UNKNOWN`; these
  draws are in rng_a.
- Camera morph clock: the camera's morph blenders are created with the
  smooth curve and count the raw millisecond timer (not the game clock,
  so they do not stop in pause).
- Size: with HandCam values the position offset is at most ~0.014 m and
  the turn ~1.6 degrees; the Q5.1 gaps are not shake (the lab values do
  not include shake, R2-7).

### R2-6. Camera look-at drift

- On look-at shots, with drift on, the camera's turn toward the look-at
  is slerped from the previous frame's orientation: the fraction comes
  from the angle between the old and new forward axes through
  `driftslerpmap` (HandCam default [(0.0, 0.8), (0.05, 1.0)]; drift only
  [(0.1, 0.3), (0.2, 0.3)]), scaled by `zoomdriftmap` on the FOV (1.2 at
  <= 30, 0.6 at >= 100) and by the drift allowed amplitude signal,
  clamped to [0, 1]. This is inside the shot evaluation, so the lab
  camera values include it. The exact order of the factors: `UNKNOWN`.
- The first frame of a shot (no previous orientation) has no drift.
- This is the likely source of the small quaternion gaps on look-at shots
  (Maxs KC M1 GUITAR_Closeup01, ~1 degree).

### R2-7. "Still" shots in the lab (Q5.2): a tape reading, not a held shot

- Each frame the original evaluates the current camera and, during a
  morph, the morph's target setting as a separate evaluation. The lab
  stage tape's `cam.pos` / `cam.fov` came from the target setting
  evaluation: Moscow M2 / M3 is LONGSHOT_High02's cam2, Orpheum M2 / M4 is
  STAGE_Orbit_CCW01's cam2, exactly the disc values.
- The lab camera log shows the current camera moving like ours: Moscow x
  from -3.4879 (8,283) to -2.7794 (11,916.7); Orpheum x from -1.4248
  (8,600) through -0.4242 (11,350) to 0.7062 (14,266.7). Ours (-3.487 ->
  -2.740) differs by the 66 ms later cut (R2-1).
- So no shot holds still; the stage tape's camera key must be re-extracted
  from the current camera evaluation (lab request below). The Orpheum M4
  "SINGER_Medium06" of ours is again the cut timing: the lab cuts at
  14,300 (note 14,192 + 66, two frames later).
- Q5.1 position gaps: LONGSHOT_Low03 and GUITAR_Closeup01 are LockTo a
  band member, so pos depends on the member's placement / bones; with the
  target-setting reading the 9 mm Hall of Fame gap is the drummer object
  position: `UNKNOWN` beyond that.

### R2-8. Band IK (Q5.3)

- Every band member is created with an IK node: the drummer with
  `Drummer_IK_Params`, a singer with `Singer_IK_Params`, others with
  `Hero_Ik_params` (unless the profile has its own `ik_params`).
- Drummer chains: bicep -> forearm -> palm (right and left) to the
  animated target bones `Bone_IK_Hand_Slave_R` / `_L`, hinge axis (0, 0,
  -1), cos of the hinge angle limited to [-0.97, 0.97]; legs thigh ->
  knee -> ankle to `Bone_IK_Foot_Slave_L` / `_R` (hinge (0, 0, 1), [-0.99,
  0.97]). Guitarists: the hands go to `Bone_IK_Hand_Guitar_R` / `_L`.
- Chain strength is 1.0 except while `hero_disable_arms` has set the hand
  chains to 0 (blend over its blend time); `hero_enable_arms` sets 1.0.
- So yes: the drummer's palms sit on the IK target bones of the clip. At
  Orpheum M1 / M2 both palms are nearly still in the lab (r [0.1117,
  1.5707, -2.4528 / -2.4523], l [0.527 / 0.529, 1.54, -2.45]) while the
  chest moves; later (30 s, 45 s) they move. Our bone_palm_r without IK is
  ~0.25 m away. The solver's exact maths (two-bone with hinge limits):
  `UNKNOWN` beyond these parameters.
- Orpheum guitarist 0.54 m further in -z: not a waypoint move. In a
  1-player song the guitarist is placed at `<zone>_TRG_Waypoint_Guitarist_Start`
  (z_Fenway: (3.519, -0.010, -0.169), yaw 0.142 rad) and nothing on this
  path moves it (CompleteControl has no song scripts; `Band_MoveToNode` /
  `Band_WalkToNode` are not called). The lab chest is at z -0.563, 0.39 m
  behind the node. Cause (clip root offset, IK, or another placement):
  `UNKNOWN`; lab request: log the guitarist object's position and current
  clip at M1.

### R2-9. Lab requests from this round (via the project manager)

- Stage tape camera: take pos / quat / fov from the current camera (the
  evaluation that feeds the screen), not from the morph target; add the
  post-shake values as a second key.
- Light: add `light.perf`, `light.processor` and the whole-ms clock value
  at each snapshot play, to pin R2-2's clock.
- Band: guitarist object position and clip name at Orpheum M1; IK chain
  strengths per member.

## Stage notes round 3 (2026-12-10, the two repeatable band gaps of D20)

From the disc scripts and data, the drum iterator's C code, the clip files
and the lab bone logs of `runs/stage3` (Orpheum = z_Fenway, Complete
Control; both lab runs are identical up to 10.3-15.1 s per member, so M1 and
M2 are repeatable). Evidence: `research/STAGE_EVIDENCE.md`, "Round 3".

### R3-1. Orpheum guitarist: a stance, not a placement

- Nothing moves the guitarist object. The 0.54 m is the stance: at M1
  (4,766.7) the lab guitarist is still in Stance_A, ours is already in
  Stance_B. Axel's Stance_A clips stand ~0.56 m further back (-z) than his
  Stance_B clips: the transition clip `GH3_Guit_Axel_Trans_AtoB` (2.133 s)
  moves the pelvis 0.56 m forward between 0.5 s and 1.8 s of the clip.
- Lab guitarist chest z (both runs): -0.39 to -0.63 from -8.0 s to 5.9 s
  (Stance_A), moving 6.0 -> 7.5 s, then -0.01 to -0.05 (Stance_B) until
  Stance_A comes back after 17,746. Our Stance_A clips give the same band
  (our M3, `GH3_Guit_Axel_A_Fst_Idle1`: -0.711).
- How a stance change is applied (scripts `Band_ChangeStance`,
  `handle_change_stance`, `hero_play_adjusting_random_anims`): without
  `no_wait` it only stores `next_stance`. The idle loop looks at it after
  the current clip has finished: if it differs, it plays
  `<old stance>.transitions.<new stance>` (if any) to its end, then the new
  stance's idles. So the change waits for the end of the idle clip that is
  playing when the event arrives.
- The transition entry is either a clip or a tree
  `transitions.<new stance>.<performance>.<tempo>` (performance good /
  normal / bad, tempo slow / med / fast), resolved by
  `play_stance_transition_cfunc` with the same performance and tempo rules
  as the clip choice of 3.3 (no generator draw: each leaf is one clip). On
  this disc the trees are in `singer_female_animations` (Stance_A -> B, e.g.
  `good.med` = `GH3_Singer_Fem_Trans_Med_NoSngSng`; the female vocalist of
  1.4) and `Johnny_animations`; every other anim set stores a clip (Phase 10
  compare, card C10-03).
- When the event arrives: `<song>_performance` is played by
  `event_iterator` with time_offset = `gem_offset` + 0 (scripts_array
  entry `performance`, lead_ms 0, not audio-only), the same as the
  `scripts`, `anim`, `triggers` and `cameras` arrays. So an entry at time T
  is handled at song time >= T + 66 ms (Xbox 360, `gem_offset` -66), not at
  T. The entry's script (`Band_ChangeStance`) runs at once and sends the
  member a `change_stance` event.
- Complete Control: `completecontrol_performance` [0] = Guitarist Stance_B
  at time 0 (handled at 66.7 ms), then Stance_A 17,746, Kick 32,171,
  Stance_B 32,890, Stance_A 42,046, Stance_B 51,067.
- Ours: the B idle `GH3_Guit_Axel_B_Fst_Idle02` is at 2.567 s at M1, so it
  started at 2,200 and the AtoB transition at 66.7 = -8,000 + 8,066.7, the
  length of `GH3_Guit_Axel_A_Fst_Idle2`. Our first A idle ended exactly
  when the event was due; our event fires at 0 (no `gem_offset`), so ours
  took the change there.
- Lab: a fit of the AtoB pelvis track to the lab chest z puts the
  transition start at 5.6 s (+-0.15 s), the B idles from ~7.7 s. Which A
  idles the lab played before it: `UNKNOWN` (no clip names in the lab
  log). Two readings fit: (a) the same first idle (`Fst_Idle2`, ending at
  66.7) with the event handled after the loop's end-of-clip check in that
  frame, then one more A idle of ~5.5-5.8 s (no fast A idle has that
  length: Fst 4.5 / 8.067 / 4.9 / 8.567 s; Slw_Idle4 5.633 and Med_Idle3
  5.833 do, which needs a non-fast tempo pick); (b) `Fst_Idle3` (4.9 s)
  then `Fst_Idle4` (8.567 s) from -8,000, ending at 5,466.7.
- Same-frame order of the performance event and the idle loop's
  end-of-clip check: `UNKNOWN` (lab request L-R3-1).
- Rule to port: performance entries at T + 66 ms; the stance change
  waits for the end of the current idle. Both are deterministic; the clip
  pick behind them is generator A.

### R3-2. Drummer right hand: the hi-hat count-off and `stickdown_r`

- The drummer's hand IK targets (`Bone_IK_Hand_Slave_R` / `_L`, bones 100 /
  99 of `GH3_Drummer`) are animated by the body idle and, on top of it, by
  the arm layers (`DrummerLeftArm` / `DrummerRightArm`, partial clips,
  `hero_drumming_branch`). The 0.24 m gap is the right arm layer: in the
  lab it is playing `stickdown_r` (`GH3_Drummer_Stickdown_R`, 2.467 s,
  cycled); ours has no right-arm clip yet, so the idle's slave bone shows.
- Slave bone local position: every drummer idle (-0.242, -0.005, 0.906);
  `Stickdown_R` (-0.294, -0.060, 0.667). Lab Orpheum r_hand (0.112, 1.570,
  -2.453), ours (0.353, 1.612, -2.397), lab before 0.9 s (0.354, 1.610,
  -2.399).
- What puts it there: the hi-hat count-off. Songs whose songlist
  `countoff` is `hihat01` or `hihat02` (Complete Control `hihat02`, Cat
  Scratch Fever `hihat01`) get no stick taps (`Drum_countoff_iterator`
  returns; it tests these two only, `hihat03` would still get taps; no song
  of this disc uses `hihat03`). Instead the drum iterator handles each
  drums note 70 (handled at note - 501 ms: `gem_offset` + 567
  `drum_anim_lead_time`):
  1. sets `drummer_info.desired_twist` = 0.0;
  2. if the song's countoff is a hi-hat one and the arm set has
     `countoff_hihat_r` (`Drummer_anims`: `Gh3_Drum_RH_HH_MEDLP`, 0.467 s;
     JoeyK: `Gh3_Drum_JoeyK_RH_HH_MEDLP`), starts
     `play_drummer_right_arm_anim` with it, blend 0.2, no delay;
  3. `play_drummer_right_arm_anim`: the clip on the right arm layer, at
     its end + `drummer_arm_blend_out_delay` (0.0025 s) `stickdown_r`
     cycled with blend `drum_blend_out_time` (0.3 s), then 0.005 s later
     `last_right_arm_note` = 0.
- The whole drum iterator skips a note while
  `drummer_info.playing_special_anim` is true. No player-count check on
  this path.
- Check, Orpheum (notes 70 at 1,416 / 1,770 / 2,125 / 2,479): taps handled
  at 915 / 1,269 / 1,624 / 1,978; lab right hand leaves rest at 0.9-1.0 s
  and swings with a 0.35 s period (left hand still); the last tap ends at
  2,444.7, `stickdown_r` blends 2,466.7 -> 2,766.7 in the lab (linear,
  0.035 m per 50 ms in x), then holds (0.112-0.120: the kick drum's
  movement, period 354 ms) until the first right-arm note (49 at 14,016:
  lab hit from 13.72 s, back at 0.112 by 14.52 s).
- Hall of Fame: notes 70 at 0 / 927 / 1,855 / 2,319: the lab right hand
  swings from ~-0.9 s and rests at (0.405, 1.970, -3.254) from ~2.7 s.
- The kick (notes 36 / 48, `GH3_Drum_Kick`, `rightfoot` layer) animates 6
  leg bones only (thigh_r, toe_r, `Bone_IK_Foot_Slave_R` and three
  others), not the hand slaves.

### R3-3. Lab request from this round

- L-R3-1: Orpheum, guitarist: log the body clip name and its start time
  for each clip from -8 s to 8 s, and the frame on which `next_stance`
  becomes Stance_B. That settles R3-1's reading (a) or (b).

## Stage notes round 4 (2026-12-11, the drummer's hits, issue #195)

From the disc data (`guitar_animation_data_drummer.qb`, `guitar_hand_events.qb`,
`guitar_character.qb`, the clip files) and the lab's whole-song bone logs
(`runs/stage3/*.bone.jsonl`, every frame -10 s to 61 s, six songs).

### R4-1. Drum hits

- `arm_anims.track_<note>` for an arm note (37-45 left, 49-57 right) is a
  tree, not a clip: `.soft` / `.med` / `.hard`, each
  `.track_<the arm's last note>` = the clip (same note: its `_SFTLP` /
  `_MEDLP` / `_HRDLP` loop, 0.233 / 0.467 / 0.8 s; another drum: the
  `<from>_2_<to>` move, 0.567 s, the same in the three strengths). From
  the sticks down (last note 0) the note's own loop. `track_36` / `track_48`
  are the kick clip (`rightfoot`).
- Strength: only the gap to the arm's NEXT note counts: the next entry
  of the same arm among the next 20 entries of the whole drums array
  (kicks, cymbals and 70 count; equal times count, gap 0); none when there
  is none there or it is over 2000 ms. Gap > `drum_hard_hit_time` (567)
  hard, > `drum_med_hit_time` (367) med, else soft (strict: 567 is med, 367
  soft). None: the left arm hard, the right arm med (Complete Control's
  lone `49` hits are med) [research anim_r3 1.2].
- Clip, delay, blend by `last` = `last_<arm>_arm_note` (set when the clip
  starts): `last` 0 or the same note: the note's own loop, the delay by
  strength (`use_delayed_drum_hits`: soft `drum_soft_delay` 0.4, med
  `drum_med_delay` 0.2, hard 0 s), blend 0.2 (from the sticks down) / 0.075
  (same note); any other `last`: the `<last>_2_<note>` move, delay always
  0.4 s, blend 0.12 s. `last` 70 (the hi-hat count-off, played through the
  right arm's play script) picks the own loop but the other-note delay and
  blend. The loops' stick contact (0.567 s into HRDLP, 0.367 into MEDLP,
  0.167 into SFTLP and the moves) lands on the note.
- The event (note - 567 ms) ends the arm's running play script; a delayed
  hit (`delay_play_drummer_<arm>_arm_anim`) is not ended by a newer hit.
  Delayed hits due on the same frame start newest first, so the oldest
  one's clip stays [L: Nobody's Fault 32.4 s (53 then 56 on one time: the
  53 plays) and 40.3 s (56 then 53: the 56); r_hand RMS 3.1 -> 1.7 cm; I:
  the script queue's order].
- The first clip ever on an arm channel shows at full weight at once (no
  blend); later clips blend, also from the sticks down after a rest [L, I].
- Timing: the lab's hit starts are 84-96 ms later than note - 567 (+ delay)
  in its song clock; cause `UNKNOWN` (not modelled; our stage tape matches
  the lab's bones at 1-2 cm with the 360's -66 gem offset).
- `play_drummer_<arm>_arm_anim`: after the clip + `drummer_arm_blend_out_delay`
  (0.0025 s) `stickdown_<arm>` cycled over `drum_blend_out_time` (0.3 s),
  and `drummer_clear_arm_twist_value_delay` (0.005 s) later the last note 0.
- Kicks: note 48 plays `arm_anims.track_48` on `rightfoot` (blend
  `drum_blend_time_kick` 0.2) at note - `kickanim_lead_time` (200 ms); note
  36 has no foot clip. Both broadcast `drumkick_left` / `_right` at note -
  (`drum_anim_lead_time` - `kickevent_lead_time`) = note - 185 ms
  (`Venue_PulseOnEvents`' light pulses).
- Body twist: `drummer_autotwist` plays the anim set's `BodyTwist`
  difference clip in `drummer_twist_branch`, a `timeonscriptglobal` node:
  clip time = clamp(`drummer_twist_factor`, 0, 1) x the clip length, every
  frame. The factor moves `drummer_twist_rate` (0.04) a frame toward the
  mean of the arms' `drummer_<arm>_arm_twist_factors.track_<last note>`.
- Before the song: `play_intro_anims` 1 ms after the intro transition
  starts: `intro` no_wait (a random `<set>.intro.idle` clip, Gh3_Drum_Intro01-03
  or the JoeyK ones), then `Stance_A` queued. Lab: Fenway Complete Control
  matches Intro02 at 1.3 cm, Nipmuc Dream Police Intro03 at 1.1 cm (the
  pick is random).
- Round 2 result (stage tape vs lab bones, 0-61 s, l_hand / r_hand RMS):
  Fenway 1.6/1.7 (was 2.3/6.1), hof 1.4/0.9 (4.5/6.5), JPPlay 1.2/0.9
  (3.2/4.5), MaxsKC 1.3/1.2 (1.3/1.2), Nine Lives 1.7/1.7 (1.9/4.0), Nipmuc
  1.2/1.3 (6.1/2.9) cm.

## Stage notes: Joe Perry's star power FX (2026-12-11, issue #197)

- One-player career / quickplay on a song whose `guitarist_checksum` is
  `aerosmith`: `Do_StarPower_StageFX` takes the JoeP case,
  `Do_StarPower_AerosmithBonesFX`: `GP_StarPower_AerosmithBones01` at
  `bone_pelvis` (Type `v`: red wings rising and turning in an EngineWind
  twist) and `Do_StarPower_TeslaFX` with `aerosmith`: teslaColor
  (1, 0.4, 0.2), spark colour 16711680 (RGBA alpha 0: no sparks seen),
  2-4 bolts from `BONE_GUITAR_FRET_POS` / `_STRUM_POS` to the zone's
  `<zone>_GFX_TRG_TeslaNode_1..10`, re-aimed every 0.1-1 s [C scripts].
- Xenia (Make It, Easy, Max's Kansas City): thin wavy orange lines
  (about 1 cm, a narrow glow) up to the ceiling nodes; red wing outlines
  about the guitarist's torso size tumbling around him [I: frames in
  refcaps/gd06/fixes/starpower].
- Port: `GetNode <id>` read the key with `Vm::positional`, which skips
  keys, so no node was found and every bolt went to the world origin (and
  its sparks were made there); fixed (app.cpp). The bolt takes
  CreateTeslaEffectObject's `color`; Type `v` is drawn as two hinged
  flapping wings [I: the hinge, size and flap angles].
- Round 4 (lab measurements, research/render_r3_answers.md Q3): each Type `v`
  particle is two quads on a world-up hinge, the V fixed in world axes
  opening toward -z. Fit to the measurements [I]: hinge height = depthrange
  (0.3 -> 0.15 over the life), tips at +-width / 2 along x and `height` back
  along -z, width / height from `starPower_Butterflies` (setparticlesize every
  0.05 s; on 60 Hz frames a step every 2 frames): (0.4, 0.2) -> (0.5, 0.1),
  so the opening swings 90 -> 136.4 degrees, held 4 frames, a 0.4 s cycle,
  all wings in phase. u along the hinge (0 top), v 1 on the hinge.
- Round 5 (wing motion, research/floor_r4_answers.md Q3): Type v with `$radiate`
  elevspread (90, 90) starts horizontal (uniform sweep, 0.5-1 m/s), offset along
  that line (-0.25..+0.61 m) and -0.45..+0.6 m up; no gravity; per-particle wind
  fitted [I]: horizontal force 4.9-5.3 m/s^2 starting 147 degrees from the
  heading (lab-measured), turning at 2.1-3.5 rad/s; a_y = 0.593 - 0.1375 v_y
  (closed form, Particles::draw `radiate`). Ends ~1.1 m above spawn after 2.2 s.
  The hearts / bats / butterflies / peace flats and the swirl ribbons share the
  same emitter fields but are NOT switched over (their wind is still the
  EngineWind model); unmeasured.
- Cone impostors (Max's KC, makeit 30 s): the six live cones and their
  densities match the lab; the smoke offset g_UVOffset drifts (+0.041,
  -0.010, +0.041) a second from a random base per cone, w the running time
  [M]. g_UVScale (c5) is 0.2 on every cone (the smoke repeats every 5 m of
  world space); the smoke is one 128 x 128 DXT1, no mips, linear, wrap
  (ours global_gfx 0xa500318e, same size and format), fetched with the
  (x, y), (y, z), (z, x) pairs of the scaled position [M: round 4].
