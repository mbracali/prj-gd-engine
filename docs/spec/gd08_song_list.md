# gd08 Quickplay song list: which songs, which tiers, how it scrolls (Rock Band 2)

Measured from the original running in Xenia, 2026-12-23: fresh save, no signed-in profile, Quickplay > Solo Quickplay, guitar controller and drums controller. All pixel values are in the 1280x720 guest framebuffer. Captures and what each shows: `~/gd-scratch/gd08/xref/songlist/INDEX.txt`.

## Which songs are listed

- **A new save lists 20 songs, not the whole disc.** Every sort shows the same 20 songs. BY LOCATION shows a single category, "ROCK BAND 2 (20 SONGS)".
- **The 20 songs are the 20 lowest band ranks.** They are the disc songs with the lowest `rank (band ...)` values in songs.dta (band ranks 100..200). The next band rank, Feel the Pain at 205, is not listed. The 20 songs are:
  - Eye of the Tiger
  - My Own Worst Enemy
  - I Was Wrong
  - So What'cha Want
  - E-Pro
  - Hungry Like the Wolf
  - Pretend We're Dead
  - Rebel Girl
  - Nine in the Afternoon
  - Float On
  - Drain You
  - PDA
  - Man in the Box
  - Cool for Cats
  - Hello There
  - Today
  - That's What You Get
  - Spirit in the Sky
  - We Got the Beat
  - New Kid in School
- **The count is in the data.** config/modes.dta `defaults` has `(unlock_song_initial_num 20)`. No RB2 mode sets `unlock_song_instrument`, and the band rank is the order that matches.
- **The controller does not change the set.** The guitar and drums controllers list the same 20 songs. Only the tier grouping changes (see below).
- **One Step Closer is locked.** Its guitar rank is 128, which would put it in WARMUP, but its band rank is 214, so it is outside the first 20. It does not appear in any sort: the A-Z list has no "O" section. It becomes available through Tour; it is in the band2 and numetal challenge setlists in tour_challenge.dta.
- **The unlock code did not change the list.** Extras > Modify Game > Enter Unlock Code accepted "Unlock All Songs" (R Y B R R B B R Y B) with "Modifier Unlocked! Unlock every song in the game!". The song list afterwards still had the same 20 songs, including after changing the sort. This was with no signed-in profile, so it is unconfirmed whether the code works with a profile.
- The port lists every ranked disc song (93 rows). That is why its WARMUP shows 12 songs and its thumb is 0.12 of the track.

## Tiers (sort BY DIFFICULTY, the default)

- **Tier boundaries are taken from all 84 ranked disc songs, not only the listed ones.** The instrument's ranks are sorted and cut into 7 tiers by count: 12 songs per tier, with any remainder going to the last tiers. Each tier's top is the rank of its last song. A song belongs to the first tier whose top is at least the song's rank. Tiers with no listed songs are not shown.
  - Guitar tops: 144 193 246 300 353 405 505.
  - Drum tops: 132 168 207 293 348 400 550.
- **Tier names:** WARMUP, APPRENTICE, SOLID, MODERATE, then CHALLENGING, NIGHTMARE, IMPOSSIBLE (the last three did not appear on a new save).
- **Guitar list:** WARMUP 11, APPRENTICE 7, SOLID 1, MODERATE 1.
  - WARMUP: Eye of the Tiger, Float On, Today, Hungry Like the Wolf, Cool for Cats, Pretend We're Dead, My Own Worst Enemy, We Got the Beat, That's What You Get, Rebel Girl, So What'cha Want.
  - APPRENTICE: Drain You, New Kid in School, Hello There, I Was Wrong, Nine in the Afternoon, Man in the Box, E-Pro.
  - SOLID: Spirit in the Sky.
  - MODERATE: PDA.
- **Drums list:** WARMUP 8, APPRENTICE 7, SOLID 4, MODERATE 1.
  - WARMUP: Eye of the Tiger, Hungry Like the Wolf, New Kid in School, Nine in the Afternoon, Rebel Girl, My Own Worst Enemy, I Was Wrong, Float On.
  - APPRENTICE: So What'cha Want, Hello There, Pretend We're Dead, Man in the Box, Cool for Cats, Spirit in the Sky, That's What You Get.
  - SOLID: Drain You, Today, We Got the Beat, E-Pro.
  - MODERATE: PDA.
  - This matches the rule above exactly, including the order.
- **Order inside a tier:** by the instrument's rank, lowest first.
- **Predicted bass and vocals lists (not captured):**
  - Bass: WARMUP 8, APPRENTICE 6, SOLID 4, MODERATE 2.
  - Vocals: WARMUP 9, APPRENTICE 4, SOLID 4, MODERATE 1, CHALLENGING 1, NIGHTMARE 1.

## Rows and headers

- **Rows:** the list starts with (Random Song) and (Make A Setlist). Then each tier header is followed by all of its songs.
- **Tiers are never collapsed.** Every header is followed by its songs.
- **Header text:** "(N SONGS)" on the right, or "(1 SONG)" for one song.
- **Headers can be selected.**
  - A focused header shows "(PLAY ALL)" in place of the count.
  - The side card then shows the tier name and "N Songs / N Disc Songs / 0 Download Songs". It says "1 Songs" even for one song.
- **Song rows** carry the RB2 "2" disc icon.
- **NEXT CATEGORY (yellow)** jumps to the next header.
  - The focused header sits in the 7th visible slot (y ~404).
  - After the last tier it wraps to WARMUP. The list is then scrolled one row, so (Make A Setlist) is the top row and WARMUP is in the 2nd slot.

## Sorts

- **Order:** CHANGE SORTING (the Back/Select button) cycles BY DIFFICULTY > ALPHABETIC BY SONG > ALPHABETIC BY BAND > BY GENRE > BY DECADE > BY LOCATION > BY DIFFICULTY. There is no band-difficulty sort in Solo Quickplay.
- **A sort change resets the list to the top,** with (Random Song) focused. The chosen sort stays when you leave and come back to the list.
- **Sort header:** "SORTING: <sort> : <category of the focused row>". The category part is empty on (Random Song) and (Make A Setlist).
- **ALPHABETIC BY SONG:** one header per first letter that has songs: C D E F H I M N P R S T W. That is 13 headers and 35 rows.
- **The other sorts use these headers:**
  - BY BAND: one header per artist.
  - BY GENRE: genre headers (ALTERNATIVE, CLASSIC ROCK, GRUNGE, INDIE ROCK, ...).
  - BY DECADE: '60S HITS, '70S HITS, '80S HITS, '90S HITS, ...
  - BY LOCATION: ROCK BAND 2.

## Visible window and scroll bar

- **The window shows 12 rows,** each 39 px tall. The first row spans y ~152..189.
- **Cursor movement:**
  - From the top, the highlight moves down until it reaches the 7th slot (y ~404).
  - After that, the list scrolls and the highlight stays in that slot. This continues to the end, so the last rows are followed by blank slots. For example, with MODERATE focused, PDA is the last row and 4 empty slots follow it.
- **The scroll track** is at x ~1056, from y 152 to 619 (~468 px). The unfilled track is grey 130 and the thumb is white 254.
- **Thumb length** is track x 12 / num_rows, where num_rows counts every row, including the two top rows and the headers.
  - Guitar BY DIFFICULTY has 26 rows (2 + 4 headers + 20 songs). Its thumb spans y 153..367, which is 215 px, or 0.46 of the track.
  - A-Z has 35 rows. Its thumb is 159 px, or 0.34 of the track.
- **Thumb top** is at track_top + track x min(first_showing, num_rows - 12) / num_rows. It stops at the bottom once the window is past the last full page.
  - Measured, guitar: first_showing 0 > y 153, 5 > 242, 8 > 296, 14 or more > 404 (bottom, the thumb ends at 619), 1 > 171.
  - Measured, drums: first_showing 4 > 224.
