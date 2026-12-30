# r70 spec - gd08 character rendering (skin, faces, hair tint, neck, gameplay filters)

Behaviour, data-file fields and implementable rules. Evidence: r70/notes.md. Ordered by visual impact.
Reference shot for checks unless noted: battery, big_club_06, 4 parts, autoplay, forced vocalist close-up coop_v_c07.shot,
HUD and track off, song time 72.0 s, 1440x810 frame. Regions are (x0, y0, x1, y1) in that frame.

1. Two-colour materials WITHOUT a mask file use the diffuse texture's alpha as the mask.
   - Applies to every Mat with two_color on and an empty two_color_mask: hair (hippybangs_hair, youngozzy_hair, ...), eyebrows, eyes,
     legs_skin, head_naked.
   - Tint = mix(color, color2, diffuse alpha): alpha 0 gives the material colour, alpha 1 gives colour2. It multiplies the lit result
     exactly where a mask-file two-colour tint does today. Materials with a mask file keep the mask file.
   - The colour2 value is the Mat's colour2 (pieces may override it, as they override colour).
   - Today ours ignores two-colour when there is no mask file, so such hair is drawn in colour 1 only (youngozzy_hair colour 0,0,0
     = solid black), and the detail colour is lost.
   - Check: GD08_MATLOG lists every two-colour material. For each one with mask '', the drawn hair region must show both colours:
     in a hair crop the hue spread between the 10th and 90th luma percentiles must be > 0 for hair whose colour != colour2.
     Over all band hair pixels of a frame, the mean must lie between colour and colour2 (each channel), never equal to colour alone,
     when the hair diffuse alpha mean is 0.1..0.9.
   - Check (data, unit): legs_naked_diffuse alpha mean < 0.2, so legs stay the skin tone; head_head1_eye alpha mean > 0.9, so eyes stay colour2 (white).

2. The forehead mark is the hair mesh drawn without its tint (follows rule 1). After rule 1 the fringe region over the forehead
   ((780,120,900,200) at 72.0 s) must have the hair hue: its mean hue must be within 20 degrees of the hair's colour/colour2 hue,
   and there must be no skin-coloured patch with a hard edge. Raw-diffuse debug (GD08_POST=0 GD08_DBG_POS=5) must show the same
   region as hair texture, as it does now.

3. Skin draws: textures and constants must match the console's skin shader.
   - Slots: diffuse = the runtime skin composite (head 512x512, torso 1024x512); normal = the *_norm two-channel map; specular = the
     *_spec map; custom diffuse = skinshader.tex (1024x8), sampled clamped, single level.
   - No spot cookie, no shared venue lighting texture and no environment map on band skin.
   - Composite: one level only (no mip chain), wrap U/V, linear filtering. The console stores it as DXT1, so its alpha is 1 everywhere.
     The skin shader must not read alpha from the composite: a two-colour head_naked gets colour2 (white) everywhere.
   - Constants: material colour = the Mat colour (torso and head 1,1,1; legs = the skin tone through the Mat colour);
     ambient = the band environ's ambient; specular = specular_rgb and specular_power (skin 1,1,1 and 30).
   - Lights: the band environ's three directional lights (key, fill, rim), directions and colours as the light rig gives them.
     No point or projected lights on band draws when the environ has none.
   - Check (data): our skinshader.tex equals the console's within mean abs diff <= 1.0 of 255 (measured 0.60).
   - Check: GD08_DRAWLOG on a CPU-skinned head (today it logs only head2_patch, so extend the log to band meshes) shows
     specular 1 1 1 power 30, a custom-diffuse texture bound, and no spot/projected light.

4. Hard white band under the jaw and on the side of the neck (lighting; it is there with the post-process off).
   - Today, at 75.5 s (side view) and at 72.0 s, the right jaw region (1050,560,1140,650) has 35 % of pixels clipped (>= 250) with
     post off and 12 % with post on. The neck band (900,640,1100,700) has 8 % / 14 %. The raw diffuse is smooth there.
   - Rule, the parts known: the band rim light's colour is the light rig's (e.g. 0.187 0.837 0.928 in the traced frame, NOT white).
     Specular comes from the specular map times the specular colour (skin 1,1,1) with power 30. The ramp gives at most 0.94 of the
     light colour.
   - [OPEN] whether the ramp's index is 0.5 N.L + 0.5 (ours) or N.L for the rim light. The ramp is near black (about 5/255) over
     its first 45 %. Settle it with an original in-song close-up: the lit-side terminator on skin must not be wider than the
     terminator on clothes of the same member.
   - Check after any change: right jaw region clipped fraction <= 5 % with post off, and no single-hue white band wider than 15 px
     along the jaw edge (the luma profile across the jaw/neck edge at x 1000..1100 must not plateau at >= 250 for more than 15 px).

5. Gameplay final-frame chain (constants already match; keep as is):
   - Order: 640x360 copy blurred with 5 horizontal taps (weights 0.1 0.25 0.3 0.25 0.1) plus 2 vertical taps.
   - The 1280x720 scene is downsampled to 320x180 with 5 taps.
   - The 320x180 copy gets a 15-tap gaussian vertically (weights 0.1249 0.1192 0.1035 0.0818 0.0589 0.0386 0.0230 0.0125,
     offsets up to 0.030 of the screen) and a 15-tap gaussian horizontally (offsets up to 0.0167).
   - A 7-tap box (1/7) at 320x180.
   - The composite mixes the scene, the three 320x180 copies and the 640x360 copy by depth (depth of field). It then applies the
     film grain from noise_mono.tex (512x512, wrap, trilinear) with base scale (8, 4.5), second-layer scale 1.359 and intensity 0.3,
     a fresh random phase every frame, then the PostProc colour matrix (saturation 0.9, scaled by the flicker; e.g. 0.886).
   - Check: GD08_PPLOG in arena_06 song: noise 0.3, colour rows diag = 0.9333 x flicker, off-diagonal 0.0333 x flicker (ours already prints this).
   - Check (grain amplitude, needs an original lit frame): on a flat lit surface of mean luma 60..90 (clothes or a wall), the console's
     high-frequency std (image minus 5x5 box) is the reference. Ours must be within +-30 % of it. Ours today on the face is 6.1 at mean
     67.5 (0.5 without post). The grain map must be the PostProc's noise_map (noise_mono.tex), not a generated white-noise fallback.

6. Head composites: painted black regions in head textures (eye sockets, black arcs at the hairline of some heads, e.g. head_head3,
   latina) are hidden by eyes, eyebrows and hair in the console. They become visible only if a covering mesh is missing or untinted
   (rule 1).
   - Check: with GD08_SKINDUMP the composites match the head bitmap x skin tone (skin.pal entry), and the overlay pass keeps the
     bitmap untinted where its alpha is high.
   - In frame, no pure-black (< 10 luma) pixel cluster larger than 20 px on the forehead or temple region of any band close-up
     where the hair covers in raw-diffuse view.

7. Not settled (needs an original in-song close-up, which Xenia did not reach this session):
   - the neck-to-chest seam;
   - coloured patches on the drummer's arms and the guitarist's chest. Candidates: the tattoo overlay passes (blend 7, colour
     skin_tattoo_overlay.pal entry, alpha 0.7 over transparent patch textures) and a head/torso normal discontinuity.
   - Check to run in ours first: with GD08_SKINSKIP=skin_left_arm_overlay,skin_right_arm_overlay,skin_chest_overlay the patches must
     disappear if the overlays cause them. Mean abs colour difference across the neck seam (5 px each side, along the seam) must be
     <= 6 of 255 between the head and torso sides with post off.
