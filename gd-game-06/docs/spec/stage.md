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
