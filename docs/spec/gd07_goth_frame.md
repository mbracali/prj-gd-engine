# gd07 gameplay frame (card 56) - pass list and post values

Source: one GPU-traced gameplay frame, "You're Gonna Say Yeah!", Beginner, native trace Xenia (690 draws, 1 swap), about 10 s into the song.
**The venue was NOT z_goth**: this profile's Quickplay played the song at the Asian street venue three times in a row (research/card56 w1.png, g1.png). So the pass order and the post values below are the shared gameplay pipeline. The z_goth haze colour, rim light and pool colours are **UNKNOWN**: I tried Quickplay twice (New Song, then Retry) and got the same venue both times. Card 54's Wine Xenia profile did reach z_goth.

1. Projector masks: 3 overhead spots each render the band into 1040/520-pitch targets, opaque, and blur the result (d24-77).
2. Opaque scene, 1280x720 linear 8888, no sRGB (d78-303).
3. Transparent scene, alpha-blended, with some additive-alpha draws (neon, cards, glow sprites) (d304-350).
4. Soft smoke particles, premultiplied (ONE, 1-srcA). They sample the scene depth and are drawn at full res and into a 320x180 buffer. That buffer is alpha-blended back onto the scene at d371 and d383. This is the "fog" layer.
5. Light beams: per light, cone depth goes into a 320x180 buffer and is raytraced ONE+ONE into a quarter buffer (d384-541).
6. Floor pools: 3 projector draws ONE+ONE on the floor (d430, d488, d528). Each multiplies a gobo by the blurred band mask.
7. The light-beam buffer is added to the scene ONE+ONE (d542).
8. DOF and bloom: bloom takes only the flagged emissive materials, applies gain 69 with offset -13.8 (that is, (x - 0.2) x 69), then blurs (d543-594).
9. One full-screen "uber" pass with blend (ONE, SRC_ALPHA) does DOF, bloom and film grain (d595).
10. Highway, gems and HUD (d596-689).
11. There is **no tonemap and no gamma step**. The frame stays in 8-bit linear from start to finish (card 47).

| item | value (from the trace, per-frame clock) |
|---|---|
| fog/smoke particles | DXT5 256x256 sprites, premultiplied alpha, depth-faded (PS c6 = 100, c3 = 0.537, c7 = 0.3). Low-res composite d371: c1 = 0.2, c2 = 0.3 |
| floor pools (this venue) | colour (0.2431, 0.2353, 0.2510) x gobo DXT1 256x256 x mask, ONE+ONE, 3 spots, intensity 1.0 |
| light-beam composite | ONE+ONE, c0 = (0.1088, 0.1088, 0.1088, 0.0151), c1 = (18.20, 0.0549) |
| additive glow sprites | ONE+ONE with alpha, c8 = (0.918, 0.914, 0.871), c2 = 0.337, c9 = 0.6 |
| bloom threshold/gain | (x - 0.2) x 69, 320x180, H/V blur |
| uber pass | c0 = (0, 20, 10, **0.46**) (DOF near end, front, range, strength), c1 = (8, 6), c3 = grain (0.04 x3, 0.92) |
| band rim/key light, z_goth haze colour, cue colours | UNKNOWN (venue not reached) |

## Round 2 (smoke colour, low-res pass, band lights)

These come from 2 more traces of "You're Gonna Say Yeah!". This time Quickplay put the song at House of Blues (s1, about 45 s in, a wide band shot). The original's shaders were read from Xenia's ucode disassembly. Each frame's values hold for that frame only.
1. **Smoke colour, House of Blues shader.** The output is texture × a per-draw constant colour: rgb = tex.rgb × C.rgb × a and alpha = a × 0.3, where a = tex.a × C.w × depthFade. Blend is ONE, 1-srcA. There is no vertex colour and no lighting in the shader. C is the same for all draws of one emitter: (0.1228, 0.7060, 0.7116, w 0.7116) on 4 draws, (0.1151, 0.1151, 1.1288, 1.1288) on 2 draws. C is above 1 and its w equals the largest channel, so it looks like light colour × intensity. Its source on the CPU side was not traced. The 0.3 is 1 - 0.7, from a per-draw constant of 0.7: smoke is 70% additive and only 30% occluding. depthFade = clamp((sceneDepth - particleDepth) × 3.333) (0.3 m soft edge, linear view depth, near 0.1 m).
2. **Smoke colour, Asian-venue shaders (w1).** These are other smoke shaders. Their vertex shaders fetch position (float4), an 8888 colour and uv (float2), and they set no colour constant. So there the colour is per-vertex (per-particle), written by the CPU. Their pixel shaders were not disassembled because the trace that held them had already been deleted.
3. **320x180 pass.** Some smoke emitters draw into a 320x180 8888 buffer instead of full res. Full-res emitters: w1 d354-357. Low-res emitters: w1 d360-365, the same texture, premultiplied, testing against a 320x180 downsampled scene depth.
4. The buffer is cleared, resolved, and blurred with 7 taps horizontally then vertically. Weights are 0.0006, 0.0349, 0.3235, 0.2821, 0.3235, 0.0349, 0.0006. Offsets are 0, ±1.3, ±3.1 and ±5.1 texels.
5. One bilinear fetch then blends it onto the 1280x720 scene with SRC_ALPHA, 1-SRC_ALPHA, factor 1. The buffer's rgb is already premultiplied, so this multiplies colour by alpha a second time (softer and dimmer smoke). The shader outputs the texel unchanged and reads no constants: the c1 0.2 / c2 0.3 from round 1 are leftovers of the previous material and are not used.
6. **Band lights (gameplay, s1, all 4 members on the SkinShader).** The members get no directional key: the colour is 0 and the direction is (0, -1, 0). There is no fill, and no spot lights in VS c176+. Ambient is (0.039, 0.341, 0.387) for every member. Each member has its own 4 spherical-harmonic (SH) light terms, shared DC term (0.074, 0.537, 0.584). The 3 directional terms differ per member, for example (-0.031, -0.176, -0.178), (0.035, 0.199, 0.201), (0.030, 0.173, 0.174). These terms carry the venue's light colour, here teal-blue, and should give the magenta tint at z_goth (assumption). All band draws are opaque and there is no additive band re-draw, so no separate rim light exists. One non-band skin draw (d34) has a key of (0.153, 1.324, 1.5) on direction (0, -0.532, 0.847), with ambient (0, 0.064, 0.08).

## Round 3 (z_goth)

Source: 1 traced wide gameplay frame at z_goth (Wilted Orchid). Song: "Are You Gonna Go My Way" (Lenny Kravitz), Beginner, Quickplay (the venue is random per Quickplay start; it took 2 tries). The band ambient is 0.2577, which only the venue's "Intro" light snapshot uses, so the light show was in Intro. Values hold for this frame only (per-frame clock; the song time is not known). Evidence: research/card56/r3 (z2_zgoth.png, smoke_vertex_colours.txt, flow_245_301.txt).
1. **Smoke at z_goth has no constant colour C.** The House of Blues shader from round 2 is not drawn here. Each smoke pixel is the texture × the per-vertex 8888 colour, with no shader constant, no lighting and no depth fade. Blend is ONE, 1-srcA.
2. **Per-emitter smoke colour (vertex RGB, same for every particle of one draw), 0-255:** (0x70,0x5E,0x34) on 2 draws, (0x49,0x3E,0x22) on 2, (0x44,0x39,0x20) on 2, (0x35,0x2D,0x19) on 1. All 4 have the same hue (1 : 0.84 : 0.465) at different strengths. The data colours of these emitters are grey or white (BackFog 0xFFFFFF / 0x868686, CrowdFog 0x5F5F5F). So a warm light × the emitter colour is applied on the CPU. No z_goth light or snapshot entry has that hue, so the source light is **UNKNOWN** (I tried the trace, the qb light and snapshot tables, and matching emitter positions).
3. **Alpha fade:** only the vertex alpha fades (0x00, 0x29, 0x53, 0x9A, 0xFF over a particle's life, following the particlecolor alpha keys). The vertex RGB is not multiplied by the fade, and the emitter's own colour alpha (0x43, 0x26, ...) is not in the vertex alpha.
4. **Unlit emitters pass their data colour straight through:** sparks give vertex 0xFF9433, which equals their colour 0xFF9433. Dust gives RGB 0x585736, which equals its data RGB, with alpha 0x1F.
5. **320x180 rule (this frame):** every smoke draw with blendmode $blend (texture PH_Smoke_SinglePuff_Blend_02, 256x256: BackFog_01-04 and CrowdFog_01, 7 draws) goes to the 320x180 buffer. The $add emitters (sparks 64x64, dust 32x32) stay at full res. Before the smoke, scene depth is downsampled into the 320x180 buffer as the max of the depth.
6. **Band lighting:** all 45 band draws (4 members, both skin shaders) have the same light. Ambient is (0.2577, 0.2577, 0.2577), which is Band_Ambient01's colour (1, 1, 1) × its intensity 0.2577. The SH DC term equals the ambient, and the 3 directional SH terms are 0. The key colour is 0 on direction (0, -1, 0). There are no spot lights in VS c176+.
7. So in this frame none of the Intro snapshot's band lights reach the band's shader constants: Band_Back_Spot01 (magenta, intensity 2.0), Band_Front_Spot01 (0.362) and Band_Direct01/02 (0.227) are all on but absent. The vertex spot lights (VS c176-c179: position (0.254, 0.815, -1.158), colour (0.341, 1.053, 1.5), params (144, 0.0093)) are set only on venue draws, never on band draws.
8. How "no SH" lights are folded into a member's SH (the weights, any 4/17 factor) is **UNKNOWN**. Nothing was folded in this frame, so the trace cannot show the rule. It needs the CPU code (Ghidra), which was not done within the time box.
9. The crowd uses separate lights: ambient 0.1595 (Crowd_Ambient01) and a key of (0.4706, 0.4902, 0.8196) (Crowd_Direct01) on direction (0, -0.761, 0.649).

## Card 63 (z_goth LowFog, band light fold)

Source: static reading of the z_goth data and the CPU code only. No new trace was taken (time box). Evidence: research/card63 (notes.txt, lowfog_node.txt).
1. **LowFog data vs BackFog:** the emitter sits 0.30 m below the floor (y = -0.299 m) with a 3.5 x 0.5 x 2.5 m box. It has no soft edge and no "skip visibility test" flag (same as BackFog). Its colour is 0x5656565D, its texture JOW_SteamFill01 (in z_goth's own pak, not the global one), blend $blend with burn 0.05.
2. **Particle budget:** when max = 0, the system holds round(longest life × rate) particles: 10 s × 70/s = 700 for LowFog, 20 for BackFog. No cap on that number was found in the creation code.
3. **r3 clock hint:** each BackFog draw in r3 held only 2-3 particles (r3 smoke_vertex_colours.txt, 8-12 vertices), not the steady-state ~18. So the systems had been emitting for about 1-1.5 s in that frame.
4. **Why LowFog has no draw: UNKNOWN.** Ruled out: missing texture, missing node, a script or snapshot that names it (no reference in z_goth's qb files). The open candidate is the per-system visibility test: the flag is stored at creation, but the code that reads it was not found. An emitter box fully under the floor and the drum riser would fail an occlusion-style test. Next step: trace a drum close-up 10+ s into a z_goth song and look for the JOW_SteamFill01 texture (a 69632-byte img).
5. **Band light when Band_Ambient01 is 0, and the fold of spot/directional lights into each member's SH: UNKNOWN.** Tried: the light flags in the data (the band lights are spot type with $vertexlight, lightgroup = band, $SelectRenderOnly, $RenderToViewport), and searching the code for those flag keys (no hits as code constants). No frame in such a snapshot was traced.

## Card 65: band light and LowFog across 6 frames

Source: 8 GPU traces of one z_goth song ("Are You Gonna Go My Way", Beginner, Quickplay, then Restart). Clock: wall seconds after the Restart confirm press (traces at +10, +19 ... +73 s). Replays: caps/trace/orig_trace_zgoth_1..8.png. Evidence: research/card65 (band_lights*.txt, lowfog.txt, fog_draws.txt). The band's lights are in **VS c192-c211**: 5 spot lights, 4 registers each (direction, position, colour × intensity, params). Rounds 3 and card 63 read only c176-c183 and missed them. Light per vertex = colour × N·L × clamp((p.x − d²) × p.y) × clamp((cos − p.z) × p.w), with d in metres. p.x is attenend², p.y is 1/(attenend² − attenstart²), p.z is the cosine of the outer cone, and p.w is 1/(cos inner − cos outer). The band's 4 point lights (c176-c191) and its key light are 0 in every frame.

| # | wall s | camera | snapshot | ambient = SH DC | back spot c192 (pos 0.02, 2.11, −3.17) | 2 side spots c196/c200 (x ±5) | front spot (pos 0.02, 7.13, 7.20) | LowFog particles | luma mean / median / p5 / ≥230 % |
|---|---|---|---|---|---|---|---|---|---|
| 1 | 10 | close, guitarist front | Silhouette01 | 0 | (3, 3, 3), 14 m, cos 0.643 | (1, 0.914, 1) each, cos 0.695, w 79.7 | 0 | 401 | 72.8 / 68.4 / 2.9 / 2.50 |
| 2 | 19 | close, guitarist low, back-lit | Silhouette01 → Intro (blend) | 0 | (2.984, 2.982, 2.986) | (0.994, 0.907, 1.0) and (0.989, 0.903, 0.995) | 0.006 | 454 | 107.6 / 91.1 / 4.3 / 11.62 |
| 3 | 28 | close, singer from behind | Intro | 0.2577 | (1.851, 1.012, 2.0) | (0.227, 0.227, 0.202), cos 0.707, w 10000 | 0.362 grey, 10 m, cos 0.643 | 410 | 61.1 / 48.4 / 6.0 / 1.26 |
| 4 | 37 | close, guitarist low, back-lit | Intro | 0.2577 | same as 3 | same as 3 | same as 3 | 435 | 25.5 / 7.7 / 2.9 / 0.44 |
| 5 | 46 | close, singer front | Intro | 0.2577 | same | same | same | 441 | 40.8 / 27.3 / 3.0 / 0.06 |
| 6 | 55 | medium, singer + drums | Intro | 0.2577 | same | same | same | 454 | 38.5 / 31.2 / 3.2 / 0.13 |
| 7 | 64 | medium, singer + guitarist | Intro | 0.2577 | same | same | same | 418 | 31.6 / 19.7 / 3.0 / 0.08 |
| 8 | 73 | wide stage | Intro | 0.2577 | same | same | same | 443 | 19.4 / 6.0 / 1.1 / 0.33 |

1. **When Band_Ambient01 is 0 (Silhouette01, frames 1-2), the band's ambient, all 4 SH terms and the key light are exactly 0.** All of its light comes from the VS spot lights. Band_Back_Spot01 is white × 3.0 (14 m range, 10 m attenstart, cos 0.643). Band_Direct01/02 are (255, 233, 255)/255 × 1.0, on both sides. Band_Front_Spot01 is 0. Every snapshot value is the light's data colour/255 × intensity.
2. In Intro (frames 3-8) the same slots hold Band_Back_Spot01 (236, 129, 255)/255 × 2.0, Band_Direct01/02 (255, 255, 227)/255 × 0.227 and Band_Front_Spot01 × 0.362. The front spot's slot moves between c204 and c208 from snapshot to snapshot. The cone parameters change with the snapshot: the side spots have cos 0.695 and w 79.7 in Silhouette01, and cos 0.707 and w 10000 in Intro.
3. **LowFog draws in every frame,** as one 320x180 draw (same low-res buffer and blend ONE, 1-srcA as BackFog). It holds 401-454 particles of the 700 budget, 4 vertices each, with texture 128x128 DXT5 (JOW_SteamFill01, z_goth pak) and burn constant 0.05. Its vertices sit at y −1.43..0.86 m around the emitter's −0.3 m. The vertex alpha peaks at 93 (0x5D, the emitter's alpha), and the vertex RGB is grey 2..58 (mean about 23). So card 63's "no LowFog draw" is wrong.
