# gd07: game-mode screen double poll (Card 12b)

- The double spawn is real script behaviour, not a VM branch error. In Quickplay with 2 or more controllers, the game-mode screen script starts the band-mode poll on the menu window twice: first with band-mode allowed = 1, then with allowed = 0. With 1 controller it starts the allowed = 0 poll twice. The second spawn sits after the inner if/else closes, so it always runs. Evidence: the jump targets in the raw bytecode (880 bytes) land exactly on the else and endif boundaries, in gd-game-07/research/card2/all.txt lines 160466-160476 and ~/gd-scratch/gd07/card12b/raw.py. No clock involved.
- Career mode starts no poll at all.
- The poll script loops once per game frame:
  - allowed = 1: it does nothing while 2 or more controllers are connected. When the count drops below 2, it fires one menu-replace to the game-mode state (quickplay), then blocks forever.
  - allowed = 0: it does nothing while fewer than 2 are connected. When 2 or more are connected, it fires one menu-replace, then blocks.
  - (all.txt lines 160544-160558)
- Expected result with 2 controllers in Quickplay: the screen is built once, BAND is enabled, there is no rebuild, and Select works. The only rebuild comes from a controller being plugged in or pulled out.
- obj_spawnscript when the same script is already running on the object: UNKNOWN from the binary.
  - Tried: the checksum constant in the exported pseudocode (absent), lis/ori split-constant scans, and a byte search. The only hit is a data word with no references, which is probably a member-function name table, not followed.
  - Inferred from the scripts: if the second copy ran, or replaced the first, the original would rebuild forever too. So the second spawn of the same script on the same object must be ignored, and the first (allowed = 1) copy kept.
- To do in the port: make the object spawn ignore a request whose script name is already running on that object (first copy wins). Confirm against the original by watching the 2-controller Quickplay screen in Xenia: it should be built once.
