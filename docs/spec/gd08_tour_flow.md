# gd08 Tour: from the main menu to the first gig and back (Rock Band 2)

Measured from the original running in Xenia, 2026-12-24. Fresh session, guitar controller, autoplay, guitar Expert. All pixel values are in the 1280x720 guest framebuffer.

Captures: `~/gd-scratch/gd08/xref/round5/tour/`. `INDEX.txt` lists every still (`NN_*.png`), the motion clips (`mNN_*/`) and the gig frames (`gig1/`, one every 5 s).

## Key facts

- **There is one tour, not a "solo tour" plus a "band tour".**
  - TOUR on the main menu opens a submenu with LOCAL TOUR and XBOX LIVE TOUR.
  - LOCAL TOUR is the band world tour. A single player tours as a band of one: the lobby has four slots, and the other three stay "Connect Controller".
  - The band hub also offers PLAY CHALLENGE (the challenge mode, from tour_challenge.dta) and BATTLE OF THE BANDS.
- **The tour needs a signed-in profile.** With nobody signed in, LOCAL TOUR shows "You must be signed into a gamer profile." with SIGN IN / CANCEL. CANCEL returns to the TOUR submenu.
- **The town list comes from nested #includes.** All of it is driven by `config/tour.dta`:
  - `config/tour.dta` has `(world #include tour_world.dta)` and `(challenge (challenges #include tour_challenge.dta))`.
  - Each town in `config/tour_world.dta` has `(venues #include ../tour/<town>.dta)`, for example `../tour/boston.dta`. That path is relative to config/, so it points to `tour/gen/boston.dtb` in the ark.
  - There are 24 town files under `tour/gen/`.
  - **If the loader does not follow these #include nodes, the tour has 0 towns and 0 events.** That is exactly the port's log line.
- **What a new save starts with**, from `config/tour.dta`:
  - `(default_hometown boston)`
  - `(default_money 100)`
  - `(default_difficulty kDifficultyMedium)`: the difficulty screens open on MEDIUM.
  - `(max_stars_per_song 5)`
  - Character and band name generators: `(char_names ../ui/eng/locale_charnames.dta)` and `(band_names ../ui/eng/locale_bandnames.dta)`.
  - The rocker maker defaults are HOMETOWN Boston and ATTITUDE Metal. The suggested names seen were "Ady" (character, max 15 characters) and "Chewed-Up Interface" (band, max 31 characters).

## Screen sequence (what each shows and offers)

1. **Main menu > TOUR** (`m01_main_to_tour`)
   - Same push-in transition as OPTIONS (see gd08_menu_motion.md).
   - Submenu "TOUR": LOCAL TOUR / XBOX LIVE TOUR, with the gryphon art on the right.
2. **Sign-in gate** (`02_local_tour`)
   - Dialog panel: "You must be signed into a gamer profile." SIGN IN / CANCEL.
   - SIGN IN opens the console's sign-in UI. In Xenia that is the emulator's own dialog (`03_sign_in`). It is not game art.
3. **No save found** (`04_no_save_found`)
   - Dark-red panel. The gamertag is the title in a large font, followed by "No Rock Band 2 save data has been found for this gamer profile. To save your progress, choose a storage device on which we will create your save game file. If you cancel, you may play the game but your progress will not automatically save."
   - Options: SELECT A DEVICE / CANCEL.
4. **SELECT YOUR BAND** (`05_after_select_device`)
   - Over a **3D practice-space room**: brick wall with graffiti, plaid sofa, amps, lava lamp on a speaker, milk crates and a flight case. The camera drifts slowly.
   - A top ornamental border (paisley/snakes/skull, y 0..75) and an eagle/serpent art in the top-left corner stay on all tour hub screens.
   - The panel is a dark frame with a blue chain border, x 315..965, y 75..575, titled "SELECT YOUR BAND".
   - The first row is "(START A BAND)" with "Start a band and rock the world!" (yellow highlight).
   - Under it is the profile's band group "<gamertag>'s Bands", in green with the profile icon, empty on a new save.
   - Footer: BACK / SELECT.
5. **Choose Band Owner** (`06_start_band`)
   - Brown panel: "Please choose the gamer profile that should own this band:". One row: "0/24 Tester". 0/24 is the profile's band count out of 24 slots.
   - Footer: BACK / CONFIRM.
6. **Band lobby** (`07_after_owner`)
   - Four slots across the room, centred at x ~333, 540, 746, 953, with the icons at y ~405: guitar "Join" (green bar), drums, mic, bass, each labelled "Connect Controller" when empty.
   - Profile tag box at the top left (x 228..440, y 65..140) with the gamertag.
7. **Join** (`08_after_join`)
   - A "CHOOSE CHARACTER" popup appears under the slot (x 228..440, y 480..650) with "[Create New]". On a new save it has no characters.
8. **CHOOSE GENDER** (`09_create_new`)
   - Panel at x 195..645, y 80..600: "CHOOSE GENDER", gamertag + instrument icon, MALE / FEMALE.
   - A 3D preview rocker stands on the right in a stage room with pink lights.
9. **ROCKER MAKER** (`10_after_gender`)
   - NAME [Enter Name] / HOMETOWN Boston / ATTITUDE Metal / MODIFY FACE / MODIFY BODY / CREATE. Footer "CHANGE CAMERA ANGLE" (left stick).
   - CREATE without a name shows "You must name your character before it can be created." CONTINUE.
   - NAME opens the system keyboard, prefilled with a generated name.
   - CREATE asks "Are you sure you want to create this character?" YES / NO.
10. **Lobby with the character** (`15_after_yes`, `m16_*`)
    - The new rocker stands in slot 1. The tag box shows the gamertag and the character name.
    - A wide translucent bar at y 565..615 reads "(>) PRESS START TO CONTINUE".
11. **BAND NAME** (`16_after_start`)
    - Green patterned panel: BAND NAME [Enter Name] / HOMETOWN Boston / ACCEPT / CANCEL.
    - The name opens the system keyboard with a generated band name.
12. **Band hub** (`19_after_accept`)
    - Panel at the top right (x 670..1120, y 75..420): START TOUR / PLAY CHALLENGE / BATTLE OF THE BANDS, a gap, then ROCK SHOP / BAND PROFILE / LEADERBOARDS.
    - Bottom bar (y 565..640): band name in large white letters, a difficulty letter ("E" before playing, "X" after the Expert gig) and four member icons.
    - The character stands in the room with the camera behind the drum kit.
    - After the first gig the first item reads **CONTINUE TOUR** and the bar shows "107,118 Career Score" (`30_back_to_practice_space`).
13. **First-gig hint** (`20_after_start_tour`)
    - Full-screen hint on a dark green paisley background: "Congratulations! Your band has been offered a gig at Charles Pub! Welcome to the wonderful world of touring! Taking your band on tour means travel, excitement, and constant, non-stop, ever-present drama. Have fun! Pick a setlist to play!"
    - Footer: CONTINUE.
    - This is tour_world.dta `(hints (first_event (one_off TRUE) (screen tour_world_firstgig_screen)))`. A `welcome` hint also exists.
14. **Gig guide** (`21_after_congrats`)
    - Over a **3D night map of Boston**: the city block on a dark disc, starry sky, and a big glowing "BOSTON" title at the top right.
    - Panel at x 248..832, y 25..560:
      - Venue name "CHARLES PUB" (`small_club_01`, `boston_small_club`) and the address "243 BEACON ST, SOMERVILLE" (`boston_small_club_desc`).
      - "CHOOSE SETLIST" and the setlist rows.
    - Each row has two lines (title + artist, or setlist name + "N Song Set"), at a pitch of 66 px. Five rows are visible.
    - The first-gig list: **Eye of the Tiger, My Own Worst Enemy, Pretend We're Dead, Float On, Simple Mystery Setlist** (greyed).
      - These are tour_world.dta `tiers > tier1_1`, first group: songs with band ranks 1, 2, 7, 10, `(display_song TRUE) (money_per_star 5)`.
      - `random_easy` is "Simple Mystery Setlist", 2 RANDOM_EASY songs. It needs `PREREQ_GENERIC_SMALL_CLUB = (fame (world 3))`, so it is locked until 3 stars.
    - Bottom bar: band name. After a gig it also shows the star total and the fan total.
    - Footer: RETURN TO PRACTICE SPACE / VIEW SETLIST (yellow) / CHOOSE SETLIST.
15. **Part / difficulty** (`22_after_choose_setlist`, `23_difficulty`)
    - The same CHOOSE DIFFICULTY screen as Quickplay, but the panel sits on the left (x 213..410), shows the character name, and has the Boston map behind it.
    - It asks GUITAR / BASS first, then EASY / MEDIUM / HARD / EXPERT, with MEDIUM as the default. White doves fly across here too.
16. **Loading and gig** (`m24_expert_to_gig`, `gig1/`)
    - Loading screen, then the gig in the 3D club with crowd. The HUD is the same as Quickplay.
    - Autoplay result: 107,118, 5 stars, 100%, 800 note streak.
17. **Song results** (`25_results_now`)
    - "EYE OF THE TIGER" big at the top (x 335..945, y 65..130).
    - Score "107,118" with five star discs (y 145..210).
    - A blue band (y 235..505) holds the player card: "Ady", guitar icon, "EXPERT", "100%" (yellow), "800 NOTE STREAK" (yellow), "Flawless". Empty drum, mic and bass discs sit at x 528, 738, 943, y 375.
    - Footer: FINISH SET.
18. **GIG COMPLETED!** (`26_after_finish_set`)
    - Title, then score and stars, then icon lines:
      - "You earned $25": 5 stars x money_per_star 5.
      - "You gained 98 fans"
      - "A city shirt is now in your closet!" (tour_world `boston (unlocks (played ...))`)
      - "New gigs available: 2"
    - A yellow hint line: "To become locally known, you need more stars in Boston."
    - Footer: RETURN TO GIG GUIDE.
19. **First-song hint** (`27_gig_guide_after`)
    - "CONGRATULATIONS! You beat your first song! Every time you finish a song, you'll get stars and fans based on how well you play. The more stars and fans you have, the better gigs you can play!"
    - "MORE STARS = BIGGER GIGS!" / "(RB) + yellow TO VIEW SET DETAILS".
    - Footer: CONTINUE.
20. **Back on the gig guide** (`28_tour_map_after_gig`, `29_gig_guide_scrolled`)
    - Eye of the Tiger now shows five small star discs on the right of its row and an "x" difficulty mark plus a band icon on the left.
    - **Simple Mystery Setlist is enabled and marked NEW** (yellow italic "NEW" at x ~275). **Make a Setlist** ("2 Song Set", NEW) is added at the bottom: this is boston.dta `small_club_01 (any (songs any any) (fame (world 3)))`. These are the "2 new gigs".
    - The list scrolls when it has more than five rows.
    - Bottom bar: star icon "5" and fans icon "98".
21. **B** goes back to the band hub. START TOUR is now CONTINUE TOUR.

## Data files on the disc that drive the tour

- `config/tour.dta`
  - Defaults: hometown, money, difficulty, name generators.
  - `default_money_per_star` by band-rank tier: 7 / 10 / 15 / 20 / 30 / 40 / 60.
  - Track icons, and the includes of tour_world.dta and tour_challenge.dta.
- `config/tour_world.dta`
  - Items and vehicles.
  - Buzz rules: venue difficulty, star multipliers, caps per difficulty, and the fans table.
  - Region achievements, moments, staff, hints (the first-gig, first-venue, buzz-cap... screens).
  - `tiers` (tier1_1..tier3_8): setlist groups with prerequisites.
  - `towns`, each with order, continent, shirt unlocks, and `(venues #include ../tour/<town>.dta)`.
- `tour/<town>.dta` (24 files)
  - Per venue type: small_club, big_club, theater, arena.
  - Each venue entry is the venue's world name (for example `small_club_01`), then the events: `any` with `(songs any ...)`, fame prerequisites, money_per_star and optional named setlists.
- `config/tour_challenge.dta`: the challenge setlists, behind PLAY CHALLENGE.
- `ui/tour/tour.dta`, `ui/tour/tour_band_sel.dta`, `ui/tour_world/tour_world.dta`, `tour_world_hints.dta`, `tour_world_win.dta`, `ui/tour_challenge/*`: the screen definitions.
- Strings: `ui/eng/locale_translationpackage1.dta`. Examples: `small_club_01` "Charles Pub", `boston_small_club_desc` "243 Beacon St, Somerville", `tier1_N_random_easy` "Simple Mystery Setlist", `tour_band_city_shirt`, `tour_vehicle_van_carrot_needmore`.
