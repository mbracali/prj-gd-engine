# gd07 object tags (Card 10)

Evidence: decoded scripts `gd-game-07/research/card2/all.txt`, line numbers below. No clock: this is state, ordered by script execution.

- Every object carries its own tag struct: screen elements and also 3D composite objects (the band/CAS musicians). Tags are not a global set; the global set is a separate family (SetGlobalTags etc.).
- `X : settags a=1 b=2` merges: each named param is added or overwrites that key; other keys stay. Three separate settags on one musician (asset_heap, body_checksum, is_female, l.66391-66393), plus a later appearance_checksum (l.34733), are all read back later (l.32952, 32963, 33436). A value of `None` is stored like any value (l.132106, 150815).
- `X : removetags [a b]` deletes those keys (l.39285, 27300).
- `X : gettags` copies every tag into the caller's locals, overwriting same-named locals.
- `X : getsingletag key` copies that one tag into the caller's locals and returns true. Missing tag: returns false and adds nothing (callers test `not ... getsingletag` and assert, l.33436; or test GotParam after it, l.34617-34618).
- Without `X :` the call acts on the object the script runs on (l.34617, 34733 run on the musician being built).
- Who gets is_female: when a musician object is created for a profile (the CAS slot objects cas_musician1-4), is_female is read from its appearance's body (1 = female body) and set as a tag on that object right after creation (l.66390-66393). Gender changes never re-tag it; a change requests a rebuild, which creates a new object that gets its own tags.
- Gender screen order: on entry, after the menu is built, read the current gender for the current CAS player and store it in a global (l.159105-159106). Focusing an item sets the global to 1 for the female body, else 0, and starts a throttled reroll (wait 5 game frames if one was pending, l.159134-159175).
- Reading the gender (l.33409-33440), first match wins: (1) a pending queued request's gender; (2) the gender of the build job running for that player; (3) the player has no object yet: 0 (no assert); (4) the object must exist (else assert), then its is_female tag must exist (else assert "is_female missing from object").
- Port implication: settags, gettags, getsingletag and removetags must work on composite objects, not only on screen elements.
