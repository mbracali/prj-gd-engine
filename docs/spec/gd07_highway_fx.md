# gd07 highway effects: Star Power highway, hit flames, SP phrase award (card #272)

Sources: the disc's game scripts (guitar_events, guitar_tweaks) and Xenia frames of Eye of the Tiger, Quickplay, Easy and Beginner (host frame grabs about 110 ms apart, wall clock). Ours: build/devv, Dammit, Expert, autoplay. Our log says Star Power ran from 22250 to 26633 ms of song time.
- (a) Star Power on: the highway takes the colour (64, 255, 255, 255), multiplied in. Normal is (255, 255, 255, 255). A missed note pulses it to black and back over 0.2 s total: 0.1 s each way. Star Power off sets the colour back to normal at once and hides the left and right side containers (alpha 0). Ours applies the same colour and side bolts: frame ours_34000.
- (a) Original look not captured: the bot never filled the meter. UNKNOWN whether the original's side glow and bolts match ours in size and position.
- (b) Hit: a flip-book fire sprite on the hit button. In the original (frames b04-b06) an orange flame about 70 px tall (1280 x 720) rises out of the lit button, and it is gone about 0.3 s later.
- (b) Hit sparks: material Spark01, start colour (255, 128, 0, 255), end colour (255, 0, 0, 0). Scale 1 to 0.5, one particle every 0.02 s, spread 160 deg, velocity 10, friction (0, 50), life 0.25 s. In Star Power the colour goes from (0, 255, 255, 255) to (0, 255, 255, 0). The emitter is removed 6 game frames after the hit and the flame element after 16 more. Sparks were not visible in the original frames.
- (b) Gem burst (explode_gem event): grey smoke Smoke01, (66, 66, 66, 255) to (123, 123, 128, 0), scale 0.1 to 1, life 0.25 s, plus orange sparks Spark01, (255, 128, 0, 255) to (255, 255, 255, 0), scale 5 to 2, velocity 4, one every 0.002 s, life 0.25 s. Both are removed 3 frames later. Ours does not handle this event.
- (b) Open-note hit (Beginner, frames b348-b351): a purple and white flare on all five buttons, plus a purple ring along the strike line. It lasts about 2 frames.
- (c) Phrase completed: one Big_Bolt01 sprite per fret of the last note. White, scale (1.0, 1.5), anchored centre-bottom, z 6, shown for 0.3 s. Each bolt gets three particle systems for its lifetime:
  - Star01: (0, 128, 255, 255) to (0, 128, 128, 0), scale 0.55 to 0.25, velocity 24, friction (0, 66), spread 44, life 2 s.
  - Star02: white to (128, 128, 128, 0), scale 0.5 to 0.25, velocity 22, friction (0, 55), spread 28, life 2 s.
  - Spark01: 15 px higher, (0, 255, 255, 255) to (0, 255, 255, 0), scale 1.5 to 0.25, velocity 12, spread 180, life 1 s.
  - All three: one particle every 0.04 s, emit radius 2, start angle spread 360. After 0.3 s they stop emitting and the live particles die out.
- (c) Ours draws the Big_Bolt01 flip-book. It creates the three particle systems through its 2D particle native, but no frame verified them.
- (c) The Star Power ready state is shown on the side meter only: sidebar_starready1 is (128, 192, 255, 255). No highway change is scripted for it.
