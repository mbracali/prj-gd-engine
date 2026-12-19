# gd07 Career gig poster: play a single song (card 264)

Evidence: decoded scripts `~/gd-scratch/gd07/card25r/qb_all.txt` (line numbers below), capture `caps/orig_career_gig_poster.png`. No clock: this is save state and menu logic, in script order.

- The poster set-list always has a header item "PLAY ENTIRE GIG" (l.301170-301181). Under it every song of the gig is listed as its own item (l.301233-301340).
- A song item can be chosen only when BOTH hold (l.301280-301296): the gig is completed (gig tag `completed` is 1 or 2; it starts at 0 and the first win of the gig sets it, l.248719, 281661-281672), and that song has 3 or more stars on any difficulty (l.282157-282175). Otherwise the item is drawn at the poster's unavailable alpha, shows no stars/score, and focus skips it.
- So an uncompleted gig offers only PLAY ENTIRE GIG, with the songs greyed: this is the original capture (Phi Psi Kappa, both songs greyed). After the gig is won, each beaten song becomes selectable.
- Encore and boss songs are hidden from the list until the gig tags `encore_unlocked` / `boss_unlocked` are 1 (l.301242-301266).
- Choosing a song item of a completed gig (l.300150-300156): Progression tag `career_play_song_and_end` = 1, that song is played, then the gig ends after it (l.281625-281628, 281775-281778); no encore is set up (l.281061-281066). PLAY ENTIRE GIG sets that tag to 0 and plays from song 1.
- On a completed gig, either choice first opens a venue picker listing every venue unlocked for the gig's instrument; the chosen venue is used for the play (l.300168-300176, 300962-301060). An uncompleted gig skips the picker and plays in the gig's own venue.
- The set-list is scrollable with up/down only when 2 or more song items are selectable (l.301351-301354).
- Port: gd-game-07 runs these same scripts and honours `not_focusable` (ui/ui_system.cpp l.402), so "only PLAY ENTIRE GIG" on an uncompleted gig is correct. A difference exists only if a completed gig (completed 1/2, a song with 3+ stars) still greys its songs; that was not reproduced here.
