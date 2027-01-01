# gd08 spec r66 - venue halftone textures (arena_06 and other venues): what the original does

Scope: the owner's report "strange textures on characters, venues and instruments". Result of the GPU ground truth: in arena_06
(Penfold Dome, London) the black/white halftone patterns are part of the original art and must stay visible. These rules describe
how the original draws those materials, so the build agent can confirm ours matches and must NOT "fix" the halftone away.

## Rules

1. Halftone art is authentic. stagebanner06.tex (256x512 DXT1, stage-front banner), parliment.tex and bigben.tex (512x512 DXT1,
   backdrops) are halftone images and the original shows them as crisp, high-contrast black/white dot patterns, lit and tinted by the
   stage lights. Do not blur, desaturate, mask or replace them.

2. Material stagebanner06.mat (data fields: blend 1, color 1 1 1 1, z 1, cut 0, write 0, wrap 1, diffuse 'stagebanner06.tex',
   normal 'bigben_NORM.tex'):
   - diffuse field -> the DIFFUSE (base colour) texture, sampled as colour and multiplied into the lit result like any other venue diffuse;
   - normal field -> the tangent-space NORMAL map (two-channel DXN/BC5), even though it belongs to another object's texture (bigben);
   - the same material layout and the same shading path as phonebooth_london.mat, lamppost01.mat, parliment.mat and bigben.mat.
   There is no mask, alpha, detail, emissive or second-diffuse role for these textures.

3. Output state for these materials (blend 1, cut 0): opaque - source ONE, destination ZERO; alpha test OFF; depth test and depth write ON;
   colour write RGBA.

4. Sampler for diffuse and normal maps of venue materials with wrap 1: linear magnification, linear minification, linear between mips
   (trilinear), no anisotropic filtering, wrap in U and V, LOD bias 0, the full mip chain of the texture.

5. No texture transform on these draws: UVs are used as stored in the mesh (identity texture matrix, no scale, no scroll).

6. Every lit venue draw in the original also has the projected-spot cookie texture (floor_spottex, 256x256 DXT1) bound in two extra
   slots with clamp-to-border addressing and trilinear filtering, plus two shared non-material textures (an RGBA8 256x256 and a tiny 8x8).
   These are the scene's lighting inputs, identical for all venue materials in a frame; they must not be taken from the material.

7. Per-material constants seen on the GPU for these draws: material colour = the material's color field (1,1,1,1 here); a scene ambient
   grey shared by all venue draws of the frame (0.137 in the traced shot); a per-material grey plus power 10 that differs between
   materials (0.502 for stagebanner06, 0.345 for lamppost01), consistent with a specular colour and power. Ours should pass each material's
   own value, not a shared default.

8. Venue materials whose files also name a specular map (stage_front, stage_side, stage_riser, stage_drumstage, stage_wedge) use the
   same roles plus a third texture: the *_SPEC map (1024x1024 or 512x512 DXT1) as the specular map. Diffuse stays the base colour.

9. The final frame composite in the original applies depth of field (the 1280x720 scene mixed with three 320x180 blurred copies and a
   640x360 copy by depth) and film grain from noise_mono.tex (512x512 DXT1, wrap, trilinear). Close shots therefore show background
   halftone walls blurred and slightly grainy; the stage-front banner in focus stays crisp.

## Acceptance checks

A. Texture data: our decoded base level of stagebanner06, parliment, stage_front, phonebooth_london, lamppost01 and stage_drumstage
   equals the console's texture data within mean absolute difference <= 1.0 of 255 (original reference measured 0.24-0.71).

B. arena_06, We Got the Beat, any close shot where the bass player stands in front of the halftone brick wall with the red phone booth
   to the left (original reference: r66/sbs/halftone_wall_close.jpg, left half): the halftone must be visible in ours. In the original the
   wall region (1280x720, right 60% of the frame above the note highway) measures luminance mean 54-92, standard deviation 34-41,
   fine detail (mean |image - 3x3 box blur|) 2.0-3.1 and mid detail (mean |3x3 box - 9x9 box|) 4.5-6.9. Ours must fall within
   std 25-50 and mid detail 3-9 for a comparable shot (same subjects in frame; the exact shot name of the original frame is not known).

C. arena_06 wide stage shot from the crowd (original reference r66/sbs/wide_stage.jpg left; camera at our shot coop_fs_g_n14 position):
   the Big Ben and Parliament backdrops show grey halftone dot art and the stage-front banner shows white halftone bricks; both present in ours.

D. Debug check that the roles are right: with only the diffuse texture of stagebanner06 removed (white diffuse), the banner becomes a
   plain lit surface with the bumps of the Big Ben normal map; with only its normal map removed, the halftone bricks remain fully visible.

E. Characters and instruments in arena_06, small_club_08 and big_club_08 (4 players, autoplay): clothes, hair, guitars, bass, drum kit
   and microphone show no halftone, dot or blotch pattern in ours (none is present in the original; skin is not comparable in the emulator).
