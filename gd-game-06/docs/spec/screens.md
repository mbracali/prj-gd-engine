# gd06 screens and HUD (Guitar Hero: Aerosmith, Xbox 360)

Phase 6 research item. Every screen of this disc and the in-song HUD for
1 and 2 players: positions, sizes, fonts, colours, animation times. Names
in `code font` are keys of the disc's own data (QB globals, flow states,
script names, screen element ids, texture names), never names from the
executable. Evidence: `research/screens/` (research room only).

Sources: the menu, HUD and flow scripts and globals of `qb.pak`
(`scripts\guitar\menu\*`, `scripts\guitar\guitar_hud*`,
`scripts\engine\menu\*`, `scripts\game\menu\*`, `scripts\game\net\*`),
texture sizes from `ZONES\global.pak.xen`, and the Xenia captures in
`~/.local/share/gd-engine/refcaps/gd06/`.

Every value is the value in the data. Colours are the data's 0-255 values:
captures of the Xbox 360 output show text whose data value is 160 at 149
(display gamma), so a capture is never the source of a colour here.

Sections: 1 conventions, 2 screen flow, 3 screens (summary and capture
checks; the full element lists are generated in `screens-elements.md`),
4 song intro, 5 HUD for 1 and 2 players, 6 open items and capture
requests, 7 UI physics (the "You Rock!" explosion).

## 1. Conventions

### 1.1 Screen space

All positions and sizes are in a 1280 x 720 screen space, origin top left,
x to the right, y down (`root_window`). The captures are 1280 x 720 and
the HUD check in 5.2 lands on them pixel for pixel.

### 1.2 Element tree

Every screen is a tree of screen elements under `root_window`. Element
types used by the scripts (count of `Type =`): `TextElement` 613,
`SpriteElement` 477, `containerelement` 297, `vmenu` 69,
`textblockelement` 61, `vscrollingmenu` 48, `windowelement` 11, `hmenu` 8,
`physicselement` 5, `viewportelement` 3, `movieelement` 1. An element's `pos` is in its
parent's space: screen position = parent screen position + `pos` x parent
screen scale; an element's size on screen = its own size x its own
`scale` x the parents' scales. Checked on capture
`makeit_maxkc_04_wide_stage_spotlight.png`: the 1-player score box
(`HUD2D_score_body`, texture 256 x 256 whose opaque part is x 19-238, y
3-251) under `HUD_2D_Containerp1` (scale 0.7) at `score_pos` (300, 650)
gives a box top at y 457.1 and right edge at x 376.6; the capture shows
both edges there (1 px).

- `dims`: element size in pixels; a sprite with no `dims` is its
  texture's size (texture sizes in the tables).
- `scale`: a number or an (x, y) pair, multiplies `dims`.
- `just`: anchor of `pos` inside the element, `[h, v]`, each on a -1..1
  scale: `left` / `top` = -1, `right` / `bottom` = 1, `center` (and any
  other name) = 0; a numeric pair (e.g. the rock needle's `[0.5, 0.8]`) is
  used as given. The element's top-left corner is `pos` minus
  ((h + 1) / 2 x width, (v + 1) / 2 x height), width and height after
  scale, that offset turned around `pos` by the element's rotation. Text
  elements place their text block by the sign of h only (h < 0: left
  edge at `pos`; h = 0: centred; h > 0: right edge at `pos`).
- `z_priority` (also `z` in `displayText` / `displaySprite`): draw order;
  higher is drawn over lower.
  - An element given `z_priority` (at creation or later by
    `SetScreenElementProps`) keeps that value as its drawn z. It is
    absolute (not added to the parent's) and parent changes do not
    overwrite it.
  - An element without one gets its parent's drawn z + 1 when it is
    attached. The screen root's elements without one get 0.
  - When an already-built subtree is re-attached, its unset children get
    the value passed to their parent + 1. That value is the parent's
    inherited value, even when the parent itself has an explicit
    `z_priority`.
  - Order of two elements with equal drawn z: `UNKNOWN`. The data puts
    the pause menu at 10000-10005 over the HUD at 0-26.
- `rgba`: 0-255 per channel; `alpha` 0-1. Drawn alpha = rgba alpha x the
  element's `alpha` x the `alpha` of every parent up the tree (parents'
  rgba alpha is not inherited); below 0.0001 the element draws with alpha 0.
  Scale is inherited the same way (product of the parents' scales).
- `rot_angle`: degrees; positive turns clockwise on screen. Checked on
  `ui_09_hud_1p.png`: the rock tube containers at -47.5, -33, -18.5 (5.3)
  lean left, the -47.5 one furthest left.
- `blend`: `add` (7 uses), `subtract` / `sub` (2), `blend` (1),
  `blendprev` (1); no `blend` = normal alpha blend.
- `shadow`, `shadow_offs` (x, y), `shadow_rgba`: text shadow on, its
  offset and colour; `noshadow` off. The shadow is a second copy of the
  text with the same font, scale and text, at the text's screen position +
  `shadow_offs` (screen pixels, not scaled), coloured `shadow_rgba` with
  its alpha x the text's inherited alpha (as above), at drawn z - 0.005
  (just behind the text).
- `flip_v` / `flip_h`: mirrored sprite.

### 1.3 Animations

Screen animations are morphs: a change of `pos`, `scale`, `alpha`,
`rgba`, `rot_angle` (and `dims`) over `time` seconds, with a `motion`:

| `motion` | Uses |
| --- | --- |
| none (default) | most morphs |
| `ease_in` | 58 |
| `ease_out` | 64 |
| `smooth` | 20 |
| `gentle` | 1 |
| `linear` | 1 |

Progress t = elapsed / duration, clamped to 1. The duration is `time` x
1000 truncated to whole milliseconds; `time` 0 (or none) gives t = 1 at
once. Value = start + (end - start) x f(t):

| `motion` | f(t) |
| --- | --- |
| `smooth` | 3t² - 2t³ |
| `ease_in` | t² |
| `ease_out` | 2t - t² |
| `linear` | t |
| none | the element's last motion (see below) |
| `gentle` | the element's last motion (not a recognised name) |

A screen element starts with `linear`. A morph that gives a recognised
`motion` sets it for that element; a morph with no `motion` (or with
`gentle`) keeps the element's current one, so on a fresh element it is
`linear`, and after e.g. an `ease_in` morph it stays `ease_in`. (Camera
morphs differ: each camera morph starts as `smooth`, `stage.md` 2.5.)

Colour morphs interpolate each rgba channel the same way.
`relative_scale` and `pos = { <pair> relative }` mark a scale or position
given relative to the current one (exact rule `UNKNOWN`).

### 1.4 Fonts

Fonts are `.fnt` files (`formats.md` 8.6): `text_a1` (`FONTS\text_a1.pak`)
and, in `ZONES\global.pak`, `buttonsxenon`, `fontstrip_numbers_mono_sk8`,
`fontgrid_title_gh3`, `text_a3`, `text_a4`, `text_a5`, `text_a6`,
`num_a7`, `text_a8`, `num_a9`, `text_a10`, `text_a10_large`, `text_a11`,
`text_A11_Large`; `debug` (`FONTS\debug.pak`) is the debug font. Uses in
the scripts (count of `font = <name>`): `text_a1` 183,
`fontgrid_title_gh3` 174, `text_a4` 98, `text_a6` 38, `text_a5` 27,
`text_a11` 24, `text_a3` 23, `text_a10` 17, `dialog` 15, `text_A11_Large`
4, `text_a10_large` 3, `buttonsxenon` 3, `debug` 3, `num_a9` 1, `num_a7`
1, `small` 1, and 219 through per-screen font globals (`training_font`, `cash_reward_font`,
`menu_using_guitar_controller_font`, `store_menu_font`, ...) whose values
are in the element tables. `dialog` and `small`: no font file of
that name on the disc. The font lookup finds no font for them, and the
text element is left without a font; what that draws: `UNKNOWN`. No screen
a player reaches offline uses them: `dialog` only in `DisplayAnimCacheState`
(debug) and the never-called `sliderbar_add_item`, `small` only in the
Xbox LIVE friends list. `font_spacing` (the HUD score uses 5): a whole
number >= 0 (negative values are ignored) added between glyphs; unit
(glyph pixels before or after scale) `UNKNOWN`.

`font_spacing` given as a float is ignored, the same as no
`font_spacing`. Examples: 0.8 on the setlist footnote, 0.5 elsewhere.
- The text element reads `font_spacing` only as an integer component,
  and the component lookup matches the type exactly. The only type
  change it allows is integer to float, never float to integer, so a
  float value is not found at all: it is not truncated or scaled.
- The element then keeps the font's own spacing (bearing / advance) and
  its spacing flag stays off.
- An integer `font_spacing` >= 0 sets the element's spacing value and
  turns that flag on.
- How the flag replaces the font's own spacing when drawing was not
  traced. The capture reading ("replaces bearing / tracking") is
  consistent with the code but not confirmed by it.

### 1.5 Colours

Every colour global of the disc (4 values, r, g, b, a). These are the
globals' values on the disc; scripts change some at run time (e.g.
`new_menu` sets `menu_focus_color` / `menu_unfocus_color` from its
`focus_color` / `unfocus_color` (names in `g_menu_colors`; without them
from `default_menu_focus_color` / `default_menu_unfocus_color`), so the
main menu's focus colour is
`g_menu_colors.dk_violet_red`, not the start value (170, 80, 115)):

| Global | r, g, b, a |
| --- | --- |
| `online_light_purple` | 190, 180, 205, 250 |
| `online_dark_purple` | 70, 40, 70, 250 |
| `online_light_blue` | 180, 230, 250, 250 |
| `online_medium_blue` | 35, 130, 175, 250 |
| `online_dark_blue` | 0, 70, 100, 250 |
| `online_score_bars` | 60, 50, 70, 128 |
| `online_trans_grey` | 0, 0, 0, 200 |
| `online_grey` | 75, 75, 75, 250 |
| `online_light_grey` | 75, 75, 75, 150 |
| `online_red` | 255, 0, 0, 255 |
| `online_yellow` | 210, 210, 0, 255 |
| `online_orange` | 255, 165, 0, 255 |
| `online_green` | 0, 150, 0, 255 |
| `player1_color` | 177, 130, 88, 255 |
| `player2_color` | 158, 126, 173, 255 |
| `menu_focus_color` | 170, 80, 115, 255 |
| `menu_unfocus_color` | 135, 100, 60, 255 |
| `user_control_pill_color` | 20, 20, 20, 155 |
| `user_control_pill_text_color` | 180, 180, 180, 255 |
| `sidebar_normal0` | 255, 255, 255, 255 |
| `sidebar_normal1` | 192, 255, 255, 255 |
| `sidebar_starready0` | 255, 255, 255, 255 |
| `sidebar_starready1` | 128, 192, 255, 255 |
| `sidebar_dying0` | 255, 255, 255, 255 |
| `sidebar_dying1` | 255, 80, 80, 255 |
| `sidebar_starpower0` | 255, 255, 255, 255 |
| `sidebar_starpower1` | 192, 255, 255, 255 |
| `highway_normal` | 255, 255, 255, 255 |
| `highway_starpower` | 64, 255, 255, 255 |
| `highway_pulse` | 0, 0, 0, 255 |
| `training_header_color` | 110, 190, 190, 255 |
| `training_text_color` | 165, 165, 165, 255 |
| `training_rect_color` | 0, 0, 0, 80 |
| `calibrate_lag_hilite_unselected` | 110, 100, 120, 255 |
| `calibrate_lag_hilite_selected` | 130, 100, 150, 255 |
| `menu_choose_practice_section_inactive_color` | 0, 0, 0, 80 |
| `detailed_stats_text_color` | 0, 0, 0, 255 |
| `g_grey` | 128, 128, 128, 255 |
| `g_ss_offwhite` | 230, 230, 230, 255 |
| `g_ss_black` | 0, 0, 0, 255 |
| `g_ss_orangeish` | 200, 135, 55, 255 |
| `g_ss_AP_reddish` | 200, 60, 55, 255 |
| `g_ss_AP_blueish` | 55, 80, 135, 255 |
| `g_ss_AP_yellowish` | 230, 220, 25, 255 |
| `g_ss_decibel_magentaish` | 180, 40, 160, 255 |
| `g_ss_decibel_yellowish` | 230, 220, 25, 255 |
| `g_ss_decibel_greenish` | 180, 185, 85, 255 |
| `g_ss_GP_blueish` | 40, 110, 130, 255 |
| `g_ss_GP_greyish` | 90, 90, 90, 255 |
| `g_ss_Kerrang_reddish` | 170, 50, 55, 255 |
| `g_ss_Paste_beigeish` | 195, 190, 155, 255 |
| `g_ss_Paste_brownish` | 140, 100, 40, 255 |
| `g_ss_Paste_maroonish` | 80, 20, 10, 255 |
| `g_ss_HELL_lighter_reddish` | 220, 200, 190, 255 |
| `g_ss_HELL_darker_reddish` | 130, 45, 35, 255 |
| `g_ss_pomp_dk` | 50, 0, 75, 255 |
| `g_ss_pomp_md` | 170, 59, 75, 255 |
| `g_ss_pomp_lt` | 203, 192, 80, 255 |
| `g_ss_crab_dk` | 1, 41, 38, 255 |
| `g_ss_crab_md` | 166, 80, 82, 255 |
| `g_ss_crab_lt` | 165, 149, 172, 255 |
| `g_ss_metal_dk` | 44, 26, 14, 255 |
| `g_ss_metal_md` | 172, 48, 53, 255 |
| `g_ss_metal_lt` | 224, 185, 140, 255 |
| `g_ss_prance_dk` | 48, 91, 129, 255 |
| `g_ss_prance_md` | 193, 97, 102, 255 |
| `g_ss_prance_lt` | 143, 153, 169, 255 |
| `g_ss_hibeat_dk` | 0, 104, 55, 255 |
| `g_ss_hibeat_md` | 142, 203, 134, 255 |
| `g_ss_hibeat_lt` | 217, 224, 33, 255 |
| `g_ss_teenjam_dk` | 33, 135, 127, 255 |
| `g_ss_teenjam_md` | 226, 183, 196, 255 |
| `g_ss_teenjam_lt` | 204, 196, 51, 255 |
| `g_ss_p1_orangeish` | 210, 165, 110, 255 |
| `g_ss_p2_violetish` | 180, 155, 205, 255 |
| `g_ss_2p_song_title_whiteish` | 220, 220, 220, 255 |
| `menu_select_controller_light` | 180, 180, 180, 255 |
| `menu_select_controller_dark` | 100, 100, 100, 255 |

`g_menu_colors` (palette):

| Name | r, g, b, a |
| --- | --- |
| `light_brown` | 240, 225, 200, 255 |
| `brown` | 172, 124, 112, 255 |
| `pink` | 170, 80, 115, 255 |
| `lt_violet_grey` | 230, 220, 240, 255 |
| `md_violet_grey` | 190, 180, 200, 255 |
| `dk_violet_grey` | 110, 100, 120, 255 |
| `dk_violet_red` | 100, 31, 53, 255 |
| `lt_plum` | 240, 200, 250, 255 |
| `brick` | 128, 32, 32, 255 |
| `grey50` | 50, 50, 50, 255 |
| `grey100` | 100, 100, 100, 255 |
| `grey150` | 150, 150, 150, 255 |
| `lt_violet_bar` | 180, 150, 175, 255 |
| `violet_focus` | 70, 0, 80, 255 |
| `dk_violet_bar` | 45, 40, 50, 255 |
| `brown_unfocus` | 145, 120, 75, 255 |
| `red` | 130, 0, 0, 250 |
| `black` | 0, 0, 0, 255 |
| `white` | 230, 230, 230, 255 |
| `reddish_grey` | 180, 50, 50, 255 |
| `gold` | 254, 204, 55, 255 |
| `grey182` | 182, 182, 182, 255 |
| `gold2` | 230, 190, 70, 255 |
| `cream` | 250, 245, 195, 255 |
| `cream2` | 235, 240, 200, 255 |
| `khaki` | 60, 60, 30, 255 |
| `burnt_orange` | 180, 100, 60, 255 |
| `dark_red` | 115, 10, 10, 255 |
| `blueish_grey` | 150, 170, 215, 255 |
| `light_grey` | 240, 235, 240, 255 |
| `pink2` | 235, 120, 135, 255 |
| `white230` | 230, 230, 230, 255 |
| `flesh` | 255, 220, 140, 255 |
| `dark_red2` | 90, 25, 5, 255 |
| `creamy_grey` | 190, 185, 165, 255 |
| `chocolate` | 60, 45, 30, 255 |
| `dark_red3` | 110, 30, 20, 255 |
| `blueish_grey2` | 135, 170, 200, 255 |
| `pinkish_red` | 195, 50, 55, 250 |
| `dark_red4` | 130, 40, 40, 250 |
| `setlist_orange` | 200, 120, 0, 250 |
| `dark_orange` | 50, 30, 10, 255 |
| `white220` | 220, 220, 220, 255 |
| `fill_rgba` | 50, 25, 40, 230 |
| `frame_rgba` | 255, 153, 205, 255 |
| `online_fill_rgba` | 10, 0, 30, 170 |

## 2. Screen flow

The menus are flow states (`<name>_fs` structs, 228 on the disc). Entering
a state runs its create script (with its create params), leaving it runs
its destroy script; each action a screen raises moves to the state named
(or the state a script picks, or the previous state). Flags: `popup` (the
state opens over the previous screen), `transition_left` /
`transition_right` (screen change direction). The start state is
`bootup_sequence_fs` (boot.md). 104 different create scripts build the
screens.

| Flow state | Create script (file) | Create params, flags | Actions -> next state |
| --- | --- | --- | --- |
| `bootup_sequence_fs` | `start_bootup_sequence` (bootup_menu_flow.qb) | - | skip_bootup_sequence -> bootup_press_any_button_fs |
| `bootup_press_any_button_fs` | `create_press_any_button_menu` (menu_press_any_button.qb) | - | enter_attract_mode -> bootup_attract_mode_fs; continue -> script bootup_check_for_sign_in |
| `bootup_attract_mode_fs` | `create_attract_mode` (menu_press_any_button.qb) | - | exit_attract_mode -> bootup_press_any_button_fs |
| `bootup_signin_warning_fs` | `create_signin_warning_menu` (menu_memcard_messages.qb) | - | select_continue_without_saving -> bootup_using_guitar_controller_fs; select_choose_storage_device -> script bootup_check_for_sign_in; select_continue_without_signing_in -> bootup_signin_complete_message |
| `bootup_do_memcard_sequence_fs` | `memcard_sequence_begin_bootup` (guitar_memcard.qb) | StorageSelectorForce 1 | memcard_sequence_save_success -> bootup_using_guitar_controller_fs; memcard_sequence_save_failed -> bootup_using_guitar_controller_fs; memcard_sequence_load_success -> bootup_download_scan_fs; memcard_sequence_load_failed -> bootup_using_guitar_controller_fs |
| `bootup_using_guitar_controller_fs` | `create_using_guitar_controller_menu` (menu_using_guitar_controller.qb) | - | continue -> bootup_download_scan_fs |
| `bootup_download_scan_fs` | `create_download_scan_menu` (guitar_download.qb) | - | continue -> main_menu_fs |
| `career_choose_band_fs` | `create_choose_band_menu` (menu_choose_band.qb) | - | select_existing_band -> career_select_difficulty_fs (transition_right); select_new_band -> career_enter_band_name_fs (transition_right); go_back -> main_menu_fs (transition_left) |
| `career_enter_band_name_fs` | `create_enter_band_name_menu` (menu_enter_band_name.qb) | - | enter_band_name -> career_select_difficulty_fs (transition_right); enter_no_band -> career_no_band_fs (transition_right); go_back -> script career_enter_band_name_flow_state_func (transition_left) |
| `career_no_band_fs` | `create_no_band_menu` (menu_no_band_name.qb) | popup | continue -> career_enter_band_name_fs (transition_left); go_back -> career_enter_band_name_fs (transition_left) |
| `career_select_difficulty_fs` | `create_select_difficulty_menu` (menu_select_difficulty.qb) | - | continue -> script career_select_difficulty_flow_state_func; go_back -> career_choose_band_fs (transition_left) |
| `career_select_character_fs` | `create_character_select_menu` (menu_character_select.qb) | - | continue -> career_character_hub_fs; go_back -> career_select_difficulty_fs (runs progression_push_current) |
| `career_character_hub_fs` | `create_character_hub_menu` (menu_character_hub.qb) | - | select_play_show -> career_select_venue_fs; select_the_store -> store_fs (runs set_store_came_from_p1_career); select_change_outfit -> career_select_outfit_fs; select_change_guitar -> career_select_guitar_fs; go_back -> career_select_character_fs |
| `career_select_outfit_fs` | `create_select_outfit_menu` (menu_outfit_select.qb) | - | select_character_hub -> career_character_hub_fs; select_select_style -> career_select_style_fs; go_back -> career_character_hub_fs |
| `career_select_style_fs` | `create_select_style_menu` (-) | - | select_character_hub -> career_character_hub_fs; select_select_outfit -> career_select_outfit_fs; go_back -> career_select_outfit_fs |
| `career_select_guitar_fs` | `create_select_guitar_menu` (menu_guitar_select.qb) | - | select_character_hub -> career_character_hub_fs; select_guitar_finish -> career_select_guitar_finish_fs; go_back -> career_character_hub_fs |
| `career_select_guitar_finish_fs` | `create_select_guitar_finish_menu` (menu_character_hub.qb) | - | select_character_hub -> career_character_hub_fs; select_select_guitar -> career_select_guitar_fs; go_back -> career_select_guitar_fs |
| `career_select_venue_fs` | `create_select_venue_menu` (menu_venue.qb) | - | continue -> career_setlist_fs (transition_right); go_back -> career_character_hub_fs (runs set_character_hub_dirty) |
| `career_play_song_fs` | `create_play_song_menu` (guitar_menu.qb) | - | pause_game -> career_pause_fs; preboss_win_song -> career_play_song_fs (runs start_boss); battle_mode_helper -> career_autosave_boss_confirmation_fs; preencore_win_song -> career_encore_confirmation_fs; preaerosmith_win_song -> career_aerosmith_confirmation_fs; unlocktier_win_song -> career_select_venue_fs; win_song -> script career_check_for_beat_game (runs kill_gem_scroller_hack); fail_song -> script career_fail_song_fs_decider; controller_disconnect -> controller_disconnect_fs |
| `career_boss_wuss_out_fs` | `create_wuss_out_menu` (menu_wuss_out.qb) | - | continue -> career_fail_song_fs; wuss_out -> career_aerosmith_confirmation_fs (runs wuss_out_transition) |
| `career_beat_game_fs` | `create_beat_game_menu` (menu_beat_game.qb) | - | continue -> career_newspaper_fs (transition_right) |
| `career_pause_fs` | `create_pause_menu` (menu_pause.qb) | - | select_resume -> career_play_song_fs; select_restart -> career_restart_warning_fs; select_practice -> career_practice_warning_fs; select_options -> career_pause_options_fs; select_quit -> script end_credits_quit_fs_decider; select_debug_menu -> debug_menu_fs |
| `career_pause_options_fs` | `create_pause_menu` (menu_pause.qb) | for_options 1 | select_audio_settings -> career_audio_settings_fs; select_calibrate_lag -> career_calibrate_lag_warning; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; select_lefty_flip -> career_lefty_flip_warning; go_back -> career_pause_fs |
| `career_credits_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> main_menu_fs; memcard_sequence_save_failed -> main_menu_fs |
| `career_controller_settings_fs` | `create_controller_settings_menu` (menu_controller_settings.qb) | popup 1 | select_lefty_flip -> career_lefty_flip_warning; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; go_back -> career_pause_fs |
| `career_audio_settings_fs` | `create_audio_settings_menu` (menu_audio_settings.qb) | popup 1 | continue -> career_pause_fs; go_back -> previous state |
| `career_video_settings_fs` | `create_video_settings_menu` (menu_video_settings.qb) | popup 1 | select_calibrate_lag -> career_calibrate_lag_warning; go_back -> previous state |
| `career_calibrate_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> career_play_song_fs (runs restart_song); memcard_sequence_save_failed -> career_play_song_fs (runs restart_song) |
| `career_calibrate_lag_fs` | `create_calibrate_lag_menu` (menu_calibrate_lag.qb) | - | continue -> career_calibrate_autosave_fs; go_back -> career_play_song_fs (runs career_restart_song); show_dialog_1 -> options_calibrate_lag_dialog_1_fs (runs setup_calibration_lag_dialog_1); show_dialog_2 -> options_calibrate_lag_dialog_2_fs (runs setup_calibration_lag_dialog_2) |
| `career_fail_song_fs` | `create_fail_song_menu` (menu_fail_song.qb) | - | select_practice -> career_practice_warning_fs; select_retry -> career_play_song_fs; select_new_song -> script career_autosave_or_setlist; select_tutorial -> career_practice_warning_fs; select_quit -> script career_fail_song_select_quit |
| `career_end_song_select_quit_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> main_menu_fs; memcard_sequence_save_failed -> main_menu_fs |
| `career_song_ended_fs` | `create_song_ended_menu` (menu_song_ended.qb) | - | select_retry -> career_play_song_fs; select_new_song -> script career_autosave_or_setlist; select_quit -> script career_song_ended_select_quit |
| `career_restart_warning_fs` | `create_restart_warning_menu` (menu_restart_warning.qb) | - | continue -> career_play_song_fs (runs career_restart_song); go_back -> career_pause_fs |
| `career_quit_warning_fs` | `create_quit_warning_menu` (menu_quit_warning.qb) | - | continue -> career_song_ended_fs (runs xenon_singleplayer_session_complete_uninit, spawned_func); go_back -> career_pause_fs |
| `career_practice_warning_fs` | `create_practice_warning_menu` (menu_practice_warning.qb) | - | continue -> practice_select_song_section_fs (runs career_go_to_practice_setup); continue_tutorial -> practice_tutorial_select_fs (runs career_go_to_tutorial_setup); go_back -> previous state |
| `career_newspaper_fs` | `create_newspaper_menu` (menu_newspaper.qb) | - | continue -> script career_find_newspaper_successor; try_again -> career_play_song_fs (runs restart_song); select_detailed_stats -> career_detailed_stats_fs (transition_right); quit -> main_menu_fs (runs progression_push_current) |
| `career_cash_reward_fs` | `create_cash_reward_menu` (menu_cash_reward.qb) | - | continue -> script career_autosave_or_setlist |
| `career_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> script career_autosave_venue_select; memcard_sequence_save_failed -> script career_autosave_venue_select |
| `career_detailed_stats_fs` | `create_detailed_stats_menu` (menu_detailed_stats.qb) | - | go_back -> career_newspaper_fs (transition_left); continue -> script career_find_newspaper_successor |
| `career_unlock_1_fs` | `create_unlock_menu` (menu_unlock.qb) | - | continue -> script find_career_unlock_successor (transition_right) |
| `career_unlock_2_fs` | `create_unlock_menu` (menu_unlock.qb) | - | continue -> script find_career_unlock_successor (transition_right) |
| `career_encore_confirmation_fs` | `create_encore_confirmation_menu` (menu_encore_confirmation.qb) | - | continue -> career_play_song_fs (runs start_encore); quit -> career_newspaper_fs (runs kill_gem_scroller) |
| `career_aerosmith_confirmation_fs` | `create_aerosmith_confirmation_menu` (menu_encore_confirmation.qb) | - | continue -> career_play_song_fs (runs start_aerosmith_encore); quit -> career_newspaper_fs (runs kill_gem_scroller) |
| `career_setlist_fs` | `create_setlist_menu` (menu_setlist.qb) | - | continue -> career_play_song_fs (runs start_song); show_help -> career_battle_help_fs (transition_right); go_back -> career_select_venue_fs (transition_left) |
| `career_battle_help_fs` | `create_battle_helper_menu` (menu_guitar_battle_help.qb) | - | continue -> career_play_song_fs (runs start_song); go_back -> career_setlist_fs (transition_left) |
| `career_autosave_boss_confirmation_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> career_battle_help_boss_confirmation_fs; memcard_sequence_save_failed -> career_battle_help_boss_confirmation_fs |
| `career_battle_help_boss_confirmation_fs` | `create_battle_helper_menu` (menu_guitar_battle_help.qb) | popup 1 | continue -> career_play_song_fs (runs start_boss); go_back -> career_setlist_fs (runs kill_gem_scroller, transition_left) |
| `coop_quickplay_select_difficulty_fs` | `create_select_difficulty_menu` (menu_select_difficulty.qb) | - | continue -> coop_quickplay_venue_fs (transition_right); go_back -> mp_faceoff_split_off_flow_for_character_select_fs (runs set_character_hub_dirty) |
| `coop_quickplay_venue_fs` | `create_select_venue_menu` (menu_venue.qb) | player 2 | continue -> coop_quickplay_setlist_fs (transition_right); go_back -> coop_quickplay_select_difficulty_fs (transition_left) |
| `coop_quickplay_setlist_fs` | `create_setlist_menu` (menu_setlist.qb) | - | continue -> coop_quickplay_choose_part (transition_right); go_back -> coop_quickplay_venue_fs (transition_left) |
| `coop_quickplay_play_song_fs` | `create_play_song_menu` (guitar_menu.qb) | - | pause_game -> coop_quickplay_pause_fs; win_song -> coop_quickplay_win_song_fs (runs kill_gem_scroller); fail_song -> coop_quickplay_fail_song_fs; controller_disconnect -> controller_disconnect_fs |
| `coop_quickplay_pause_fs` | `create_pause_menu` (menu_pause.qb) | - | select_resume -> coop_quickplay_play_song_fs; select_restart -> coop_quickplay_restart_warning_fs; select_practice -> coop_quickplay_practice_warning_fs; select_options -> coop_quickplay_pause_options_fs; select_quit -> coop_quickplay_quit_warning_fs; select_debug_menu -> debug_menu_fs |
| `coop_quickplay_pause_options_fs` | `create_pause_menu` (menu_pause.qb) | for_options 1 | select_audio_settings -> coop_quickplay_audio_settings_fs; select_calibrate_lag -> coop_quickplay_calibrate_lag_warning_fs; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; select_lefty_flip -> coop_quickplay_lefty_flip_warning_fs; go_back -> coop_quickplay_pause_fs |
| `coop_quickplay_restart_warning_fs` | `create_restart_warning_menu` (menu_restart_warning.qb) | - | continue -> coop_quickplay_play_song_fs (runs career_restart_song); go_back -> coop_quickplay_pause_fs |
| `coop_quickplay_controller_settings_fs` | `create_controller_settings_menu` (menu_controller_settings.qb) | popup 1 | select_lefty_flip -> coop_quickplay_lefty_flip_warning_fs; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; go_back -> coop_quickplay_pause_fs |
| `coop_quickplay_practice_warning_fs` | `create_practice_warning_menu` (menu_practice_warning.qb) | - | continue -> practice_select_song_section_fs (runs coop_quickplay_go_to_practice_setup); go_back -> previous state |
| `coop_quickplay_audio_settings_fs` | `create_audio_settings_menu` (menu_audio_settings.qb) | popup 1 | continue -> coop_quickplay_pause_fs; go_back -> previous state |
| `coop_quickplay_video_settings_fs` | `create_video_settings_menu` (menu_video_settings.qb) | popup 1 | select_calibrate_lag -> coop_quickplay_calibrate_lag_warning_fs; go_back -> previous state |
| `coop_quickplay_lefty_flip_warning_fs` | `create_lefty_flip_warning_menu` (menu_lefty_flip_warning.qb) | - | continue -> coop_quickplay_play_song_fs (runs lefty_flip_func); go_back -> previous state |
| `coop_quickplay_calibrate_lag_warning_fs` | `create_calibrate_lag_warning_menu` (menu_calibrate_lag_warning.qb) | - | continue -> coop_quickplay_calibrate_lag_fs; go_back -> previous state |
| `coop_quickplay_calibrateautosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> coop_quickplay_play_song_fs (runs career_restart_song); memcard_sequence_save_failed -> coop_quickplay_play_song_fs (runs career_restart_song) |
| `coop_quickplay_calibrate_lag_fs` | `create_calibrate_lag_menu` (menu_calibrate_lag.qb) | - | continue -> coop_quickplay_calibrateautosave_fs; go_back -> coop_quickplay_play_song_fs (runs career_restart_song); show_dialog_1 -> options_calibrate_lag_dialog_1_fs (runs setup_calibration_lag_dialog_1); show_dialog_2 -> options_calibrate_lag_dialog_2_fs (runs setup_calibration_lag_dialog_2) |
| `coop_quickplay_fail_song_fs` | `create_fail_song_menu` (menu_fail_song.qb) | - | select_practice -> coop_quickplay_fail_song_fs; select_retry -> coop_quickplay_play_song_fs; select_new_song -> coop_quickplay_setlist_fs (runs kill_gem_scroller); select_quit -> main_menu_fs (runs coop_quickplay_song_select_quit) |
| `coop_quickplay_song_ended_fs` | `create_song_ended_menu` (menu_song_ended.qb) | - | select_retry -> coop_quickplay_play_song_fs; select_new_song -> coop_quickplay_setlist_fs (runs kill_gem_scroller); select_quit -> main_menu_fs (runs kill_gem_scroller) |
| `coop_quickplay_quit_warning_fs` | `create_quit_warning_menu` (menu_quit_warning.qb) | - | continue -> coop_quickplay_song_ended_fs (runs xenon_singleplayer_session_complete_uninit, spawned_func); go_back -> coop_quickplay_pause_fs |
| `coop_quickplay_win_song_fs` | `create_newspaper_menu` (menu_newspaper.qb) | - | continue -> coop_quickplay_toprockers_fs; try_again -> coop_quickplay_play_song_fs (runs start_song); save_and_try_again -> coop_quickplay_tryagainautosave_fs; select_detailed_stats -> coop_quickplay_detailed_stats_fs; quit -> main_menu_fs |
| `coop_quickplay_tryagainautosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> coop_quickplay_play_song_fs (runs start_song); memcard_sequence_save_failed -> coop_quickplay_play_song_fs (runs start_song) |
| `coop_quickplay_detailed_stats_fs` | `create_detailed_stats_menu` (menu_detailed_stats.qb) | - | go_back -> coop_quickplay_win_song_fs; continue -> coop_quickplay_toprockers_fs |
| `coop_quickplay_toprockers_fs` | `create_top_rockers_menu` (menu_top_rockers.qb) | - | continue -> coop_quickplay_autosave_fs |
| `coop_quickplay_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> coop_quickplay_setlist_fs; memcard_sequence_save_failed -> coop_quickplay_setlist_fs |
| `main_menu_fs` | `create_main_menu` (menu_main.qb) | - | select_career -> script main_menu_career_flow_state_func (transition_right); select_coop_career -> coop_career_select_controllers_fs (transition_right); select_quickplay -> quickplay_select_difficulty_fs (transition_right); select_multiplayer -> mp_select_controller_fs (transition_right); select_xbox_live -> online_signin_fs; select_options -> options_select_option_fs (transition_right); select_training -> practice_select_mode_fs (transition_right); select_debug_menu -> debug_menu_fs |
| `debug_menu_fs` | `create_debugging_menu` (guitar_debug_menu.qb) | - | select_resume -> career_play_song_fs; go_back -> main_menu_fs (use_last_flow_state); set_p1_career -> career_play_song_fs; set_p1_quickplay -> quickplay_play_song_fs; set_p2_quickplay -> coop_quickplay_play_song_fs; set_p2_general -> mp_faceoff_play_song_fs; set_p1_training -> practice_play_song_fs |
| `controller_disconnect_fs` | `create_controller_disconnect_menu` (menu_controller_disconnect.qb) | - | select_resume -> previous state; select_quit -> script controller_disconnect_quit_warning_decider |
| `mp_select_controller_fs` | `create_select_controller_menu` (menu_select_controller.qb) | player 2 | continue -> mp_select_mode_fs (transition_right); go_back -> main_menu_fs (transition_left) |
| `mp_select_mode_fs` | `create_mp_select_mode_menu` (menu_mp_select_mode.qb) | player 2 | select_faceoff -> mp_faceoff_split_off_flow_for_character_select_fs (runs set_character_hub_dirty); select_coop -> mp_faceoff_split_off_flow_for_character_select_fs (runs setup_coop_quickplay); go_back -> mp_select_controller_fs (transition_left) |
| `mp_faceoff_split_off_flow_for_character_select_fs` | `create_mp_split_off_flow_for_character_select` (multiplayer_menu_flow.qb) | - | continue -> mp_faceoff_character_select_fs |
| `mp_faceoff_character_select_fs` | `create_character_select_menu` (menu_character_select.qb) | - | continue -> mp_faceoff_character_hub_fs; go_back -> mp_select_mode_fs (transition_left) |
| `mp_faceoff_split_off_flow_for_character_hub_fs` | `create_mp_split_off_flow_for_character_hub` (multiplayer_menu_flow.qb) | - | continue -> mp_faceoff_character_hub_fs |
| `mp_faceoff_character_hub_fs` | `create_character_hub_menu` (menu_character_hub.qb) | - | select_play_show -> script mp_where_to_go_from_hub; select_change_outfit -> mp_faceoff_select_outfit_fs; select_change_guitar -> mp_faceoff_select_guitar_fs; select_change_bass -> mp_faceoff_select_bass_fs; go_back -> mp_faceoff_character_select_fs |
| `mp_faceoff_select_bass_fs` | `create_select_bass_menu` (menu_guitar_select.qb) | - | select_character_hub -> mp_faceoff_character_hub_fs; continue -> mp_faceoff_character_hub_fs; select_guitar_finish -> mp_faceoff_select_guitar_finish_fs; go_back -> mp_faceoff_character_hub_fs |
| `mp_faceoff_select_outfit_fs` | `create_select_outfit_menu` (menu_outfit_select.qb) | - | select_character_hub -> mp_faceoff_character_hub_fs; select_select_style -> mp_faceoff_select_style_fs; go_back -> mp_faceoff_character_hub_fs |
| `mp_faceoff_select_style_fs` | `create_select_style_menu` (-) | - | select_character_hub -> mp_faceoff_character_hub_fs; select_select_outfit -> mp_faceoff_select_outfit_fs; go_back -> mp_faceoff_select_outfit_fs |
| `mp_faceoff_select_guitar_fs` | `create_select_guitar_menu` (menu_guitar_select.qb) | - | select_character_hub -> mp_faceoff_character_hub_fs; continue -> mp_faceoff_character_hub_fs; select_guitar_finish -> mp_faceoff_select_guitar_finish_fs; go_back -> mp_faceoff_character_hub_fs |
| `mp_faceoff_select_guitar_finish_fs` | `create_select_guitar_finish_menu` (menu_character_hub.qb) | - | continue -> mp_faceoff_select_guitar; go_back -> mp_faceoff_select_guitar |
| `mp_faceoff_select_venue_fs` | `create_select_venue_menu` (menu_venue.qb) | player 2 | continue -> mp_faceoff_setlist_fs (transition_right); go_back -> mp_faceoff_split_off_flow_for_character_select_fs (runs set_character_hub_dirty) |
| `mp_faceoff_setlist_fs` | `create_setlist_menu` (menu_setlist.qb) | player 2 | continue -> mp_faceoff_select_difficulty_fs (transition_right); show_help -> mp_faceoff_battle_help_fs (transition_right); go_back -> mp_faceoff_select_venue_fs (transition_left) |
| `mp_faceoff_battle_help_fs` | `create_battle_helper_menu` (menu_guitar_battle_help.qb) | - | continue -> mp_faceoff_select_difficulty_fs (transition_right); go_back -> mp_faceoff_setlist_fs (transition_left) |
| `mp_faceoff_select_difficulty_fs` | `create_select_difficulty_menu` (menu_select_difficulty.qb) | player 2 | continue -> mp_faceoff_play_song_fs (runs start_song); continue_coop -> mp_faceoff_select_part_fs; go_back -> mp_faceoff_setlist_fs (transition_left) |
| `mp_faceoff_select_part_fs` | `create_choose_part_menu` (menu_choose_part.qb) | - | continue -> mp_faceoff_play_song_fs (runs start_song); go_back -> mp_faceoff_select_difficulty_fs (transition_left) |
| `mp_faceoff_play_song_fs` | `create_play_song_menu` (guitar_menu.qb) | player 2 | pause_game -> mp_faceoff_pause_fs; win_song -> mp_faceoff_newspaper_fs (runs kill_gem_scroller); fail_song -> mp_faceoff_fail_song_fs; controller_disconnect -> controller_disconnect_fs |
| `mp_faceoff_pause_fs` | `create_pause_menu` (menu_pause.qb) | player 2 | select_resume -> mp_faceoff_play_song_fs; select_restart -> mp_faceoff_restart_warning_fs; select_options -> mp_faceoff_pause_options_fs; select_quit -> mp_faceoff_quit_warning_fs; select_debug_menu -> debug_menu_fs |
| `mp_faceoff_pause_options_fs` | `create_pause_menu` (menu_pause.qb) | for_options 1 | select_audio_settings -> mp_faceoff_audio_settings_fs; select_calibrate_lag -> mp_faceoff_calibrate_lag_warning; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; select_lefty_flip -> mp_faceoff_lefty_flip_warning; go_back -> mp_faceoff_pause_fs |
| `mp_faceoff_restart_warning_fs` | `create_restart_warning_menu` (menu_restart_warning.qb) | - | continue -> mp_faceoff_play_song_fs (runs career_restart_song); go_back -> mp_faceoff_pause_fs |
| `mp_faceoff_quit_warning_fs` | `create_quit_warning_menu` (menu_quit_warning.qb) | - | continue -> mp_faceoff_song_ended_fs (runs xenon_singleplayer_session_complete_uninit, spawned_func); go_back -> mp_faceoff_pause_fs |
| `mp_faceoff_controller_settings_fs` | `create_controller_settings_menu` (menu_controller_settings.qb) | popup 1 | select_lefty_flip -> mp_faceoff_lefty_flip_warning; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; go_back -> mp_faceoff_pause_fs |
| `mp_faceoff_audio_settings_fs` | `create_audio_settings_menu` (menu_audio_settings.qb) | popup 1, player 2 | continue -> mp_faceoff_pause_fs; go_back -> previous state |
| `mp_faceoff_video_settings_fs` | `create_video_settings_menu` (menu_video_settings.qb) | popup 1, player 2 | select_calibrate_lag -> mp_faceoff_calibrate_lag_warning; go_back -> previous state |
| `mp_faceoff_calibrate_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> mp_faceoff_play_song_fs (runs career_restart_song); memcard_sequence_save_failed -> mp_faceoff_play_song_fs (runs career_restart_song) |
| `mp_faceoff_calibrate_lag_fs` | `create_calibrate_lag_menu` (menu_calibrate_lag.qb) | player 2 | continue -> mp_faceoff_calibrate_autosave_fs; go_back -> mp_faceoff_play_song_fs (runs career_restart_song); show_dialog_1 -> options_calibrate_lag_dialog_1_fs (runs setup_calibration_lag_dialog_1); show_dialog_2 -> options_calibrate_lag_dialog_2_fs (runs setup_calibration_lag_dialog_2) |
| `mp_faceoff_fail_song_fs` | `create_fail_song_menu` (menu_fail_song.qb) | player 2 | select_retry -> mp_faceoff_play_song_fs; select_new_song -> mp_faceoff_setlist_fs (runs kill_gem_scroller); select_quit -> main_menu_fs (runs mp_faceoff_song_select_quit) |
| `mp_faceoff_song_ended_fs` | `create_song_ended_menu` (menu_song_ended.qb) | player 2 | select_retry -> mp_faceoff_play_song_fs; select_new_song -> mp_faceoff_setlist_fs (runs kill_gem_scroller); select_quit -> main_menu_fs (runs kill_gem_scroller) |
| `mp_faceoff_newspaper_fs` | `create_newspaper_menu` (menu_newspaper.qb) | player 2 | continue -> mp_faceoff_setlist_fs (runs mp_faceoff_change_mode_if_coop_dlc, transition_right); try_again -> mp_faceoff_play_song_fs (runs restart_song); select_detailed_stats -> mp_faceoff_detailed_stats_fs (transition_right); quit -> main_menu_fs |
| `mp_faceoff_detailed_stats_fs` | `create_detailed_stats_menu` (menu_detailed_stats.qb) | player 2 | go_back -> mp_faceoff_newspaper_fs (transition_left); continue -> mp_faceoff_setlist_fs (runs mp_faceoff_change_mode_if_coop_dlc, transition_left) |
| `online_signin_fs` | `create_online_signin_splash` (menu_net_signin.qb) | - | online_enabled -> online_menu_fs; go_back -> main_menu_fs; cancel -> main_menu_fs |
| `online_signin_warning_fs` | `create_online_signin_warning_menu` (menu_memcard_messages.qb) | - | continue -> main_menu_fs |
| `online_menu_fs` | `create_online_main_menu` (menu_net_main.qb) | - | continue -> main_menu_fs; select_quickmatch_player -> quickmatch_player_options_fs (runs setup_searching); select_quickmatch_ranked -> quickmatch_ranked_options_fs (runs setup_searching); select_custom_match -> custom_match_fs; select_create_match -> script select_create_match_transition; select_leaderboards -> online_leaderboard_groups_fs (runs set_leaderboards_presence); select_downloadable_content -> online_downloadable_fs; go_back -> main_menu_fs |
| `online_downloadable_fs` | `create_download_scan_menu` (guitar_download.qb) | - | continue -> online_menu_fs |
| `quickmatch_player_options_fs` | `create_online_quickmatch_prefs` (menu_net_options.qb) | - | save -> online_option_autosave_fs; start_quickmatch -> quickmatch_search_fs; go_back -> online_menu_fs |
| `quickmatch_ranked_options_fs` | `create_online_quickmatch_prefs` (menu_net_options.qb) | - | save -> online_option_autosave_fs; start_quickmatch -> quickmatch_search_fs; go_back -> online_menu_fs |
| `online_option_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> quickmatch_search_fs; memcard_sequence_save_failed -> quickmatch_search_fs |
| `online_play_song_fs` | `create_net_play_song_menu` (menu_net_main.qb) | - | pause_game -> online_pause_fs; win_song -> online_win_song_fs (runs kill_gem_scroller); fail_song -> online_fail_song_fs (runs kill_gem_scroller); sudden_death_begin -> online_loading_fs; controller_disconnect -> controller_disconnect_fs |
| `online_win_song_fs` | `create_newspaper_menu` (menu_newspaper.qb) | - | continue_to_next_song -> online_loading_fs; choose_tie_breaker_song -> online_setlist_fs; continue_to_net_stats -> online_match_stats_fs |
| `online_fail_song_fs` | `create_newspaper_menu` (menu_newspaper.qb) | - | continue_to_next_song -> online_loading_fs; choose_tie_breaker_song -> online_setlist_fs; continue_to_net_stats -> online_match_stats_fs |
| `online_match_stats_fs` | `create_net_detailed_stats_menu` (menu_net_detailed_stats.qb) | - | continue -> script check_if_ranked_game (runs quit_network_game) |
| `online_end_ranked_game_save_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> online_menu_fs; memcard_sequence_save_failed -> online_menu_fs |
| `online_pause_fs` | `create_pause_menu` (menu_pause.qb) | - | select_resume -> online_play_song_fs; select_quit -> script check_if_ranked_game (runs select_quit_network_game) |
| `online_pause_options_fs` | `create_pause_menu` (menu_pause.qb) | for_options 1 | select_audio_settings -> online_menu_fs; select_calibrate_lag -> quickplay_calibrate_lag_warning; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; select_lefty_flip -> quickplay_lefty_flip_warning; go_back -> quickplay_pause_fs |
| `online_leaderboard_groups_fs` | `create_leaderboard_groups_menu` (menu_net_leaderboards.qb) | - | select_leaderboard_group -> online_leaderboard_list_fs; go_back -> online_menu_fs |
| `online_leaderboard_list_fs` | `create_leaderboard_group_listing_menu` (menu_net_leaderboards.qb) | - | select_leaderboard -> view_leaderboard_fs; go_back -> online_leaderboard_groups_fs |
| `view_leaderboard_fs` | `create_leaderboard_menu` (menu_net_leaderboards.qb) | - | select_leaderboard -> view_leaderboard_fs; next_leaderboard -> view_leaderboard_fs; prev_leaderboard -> view_leaderboard_fs; pull_up_filter_dialog -> leaderboard_filter_fs; go_back -> online_leaderboard_list_fs |
| `leaderboard_filter_fs` | `create_leaderboard_filter_dialog` (menu_net_leaderboards.qb) | popup | submit_query -> view_leaderboard_fs; go_back -> view_leaderboard_fs |
| `quickmatch_search_fs` | `create_online_server_list` (menu_net_server_list.qb) | - | select_server -> quick_match_joining_game_fs; response_create_selected -> script select_create_match_transition; response_cancel_selected -> online_menu_fs; go_back -> online_menu_fs |
| `quick_match_joining_game_fs` | `create_join_server_menu` (menu_net_joining_server.qb) | - | connection_lost -> online_menu_fs; join_server -> online_character_select_fs; go_back -> online_menu_fs; response_create_selected -> script select_create_match_transition; response_cancel_selected -> online_menu_fs |
| `invite_joining_game_fs` | `create_join_server_menu` (menu_net_joining_server.qb) | - | connection_lost -> online_menu_fs; join_server -> online_character_select_fs; join_failed -> online_menu_fs; go_back -> online_menu_fs |
| `custom_match_fs` | `create_custom_create_menu` (menu_net_custom_create.qb) | - | select_done -> online_server_list_fs; go_back -> online_menu_fs |
| `online_server_list_fs` | `create_online_server_list` (menu_net_server_list.qb) | - | select_server -> custom_match_joining_game_fs; response_create_selected -> script select_create_match_transition; response_cancel_selected -> custom_match_fs; go_back -> custom_match_fs |
| `custom_match_joining_game_fs` | `create_join_server_menu` (menu_net_joining_server.qb) | - | join_server -> online_character_select_fs; go_back -> custom_match_fs; connection_lost -> online_menu_fs; timeout -> custom_match_fs |
| `create_match_select_match_type_fs` | `create_mp_select_match_type_menu` (menu_net_matchtype.qb) | - | select_match_type -> script transition_from_select_match_type; go_back -> online_menu_fs |
| `create_match_select_private_match_fs` | `create_select_private_match_menu` (menu_net_privatematch.qb) | - | continue -> create_match_select_game_mode_fs; go_back -> create_match_select_match_type_fs |
| `create_match_select_game_mode_fs` | `create_mp_select_mode_menu` (menu_mp_select_mode.qb) | - | select_game_mode -> script transition_from_select_game_mode_forward; go_back -> script transition_from_select_game_mode_back |
| `create_match_select_diff_fs` | `create_select_difficulty_menu` (menu_select_difficulty.qb) | - | continue -> create_match_select_num_songs_fs; go_back -> create_match_select_game_mode_fs |
| `create_match_select_num_songs_fs` | `create_select_num_songs_menu` (menu_net_num_songs.qb) | - | continue -> create_match_select_venue_fs; go_back -> script transition_from_select_num_songs_back |
| `create_match_select_venue_fs` | `create_select_venue_menu` (menu_venue.qb) | - | continue -> online_character_select_fs (runs setup_and_post_game); go_back -> create_match_select_num_songs_fs |
| `online_character_select_fs` | `create_character_select_menu` (menu_character_select.qb) | - | connection_lost -> character_lobby_cleanup_fs; continue -> online_character_hub_fs; go_back -> online_menu_fs (runs quit_network_game) |
| `online_character_hub_fs` | `create_character_hub_menu` (menu_character_hub.qb) | - | connection_lost -> character_lobby_cleanup_fs; select_ready -> script transition_from_char_hub; select_change_outfit -> online_select_outfit_fs; select_change_guitar -> online_select_guitar_fs; select_change_bass -> online_select_bass_fs; go_back -> online_character_select_fs; handle_dropped_client -> online_character_select_fs |
| `online_select_outfit_fs` | `create_select_outfit_menu` (menu_outfit_select.qb) | - | connection_lost -> character_lobby_cleanup_fs; select_character_hub -> online_character_hub_fs; select_select_style -> online_select_style_fs; go_back -> online_character_hub_fs; handle_dropped_client -> online_character_select_fs |
| `online_select_style_fs` | `create_select_style_menu` (-) | - | connection_lost -> character_lobby_cleanup_fs; select_character_hub -> online_character_hub_fs; select_select_outfit -> online_select_outfit_fs; go_back -> online_select_outfit_fs; handle_dropped_client -> online_character_select_fs |
| `online_select_guitar_fs` | `create_select_guitar_menu` (menu_guitar_select.qb) | - | connection_lost -> character_lobby_cleanup_fs; select_character_hub -> online_character_hub_fs; continue -> online_character_hub_fs; select_guitar_finish -> online_select_guitar_finish_fs; go_back -> online_character_hub_fs; handle_dropped_client -> online_character_select_fs |
| `online_select_guitar_finish_fs` | `create_select_guitar_finish_menu` (menu_character_hub.qb) | - | connection_lost -> character_lobby_cleanup_fs; continue -> online_select_guitar_fs; select_character_hub -> online_character_hub_fs; go_back -> online_select_guitar_fs; handle_dropped_client -> online_character_select_fs |
| `online_select_bass_fs` | `create_select_bass_menu` (menu_guitar_select.qb) | - | connection_lost -> online_menu_fs; select_character_hub -> online_character_hub_fs; continue -> online_character_hub_fs; select_guitar_finish -> online_select_guitar_finish_fs; go_back -> online_character_hub_fs; handle_dropped_client -> online_character_select_fs |
| `online_coop_choose_part_fs` | `net_create_choose_part_menu` (menu_net_choose_part.qb) | - | connection_lost -> online_menu_fs; continue -> script transition_from_instrument_select; go_back -> script transition_back_from_instrument_select; handle_dropped_client -> online_character_select_fs (runs set_character_hub_dirty) |
| `online_select_diff_fs` | `net_create_select_difficulty_menu` (menu_net_select_difficulty.qb) | - | connection_lost -> online_menu_fs; continue -> online_setlist_fs; handle_dropped_client -> online_character_select_fs (runs set_character_hub_dirty); go_back -> script transition_from_select_diff_back |
| `online_setlist_fs` | `create_setlist_menu` (menu_setlist.qb) | - | connection_lost -> online_menu_fs; continue -> script setlist_continue_func; continue_to_final_song -> online_loading_fs (runs start_final_song); go_back -> script transition_from_setlist_back; handle_dropped_client -> script setlist_client_dropped |
| `online_loading_fs` | `online_loading_special_script` (online_menu_flow.qb) | - | net_begin_song -> online_play_song_fs; connection_lost -> online_menu_fs (runs kill_gem_scroller) |
| `character_lobby_cleanup_fs` | `cleanup_online_lobby_select` (guitar_net.qb) | - | continue -> online_menu_fs |
| `options_select_option_fs` | `create_options_menu` (menu_options.qb) | - | select_audio_settings -> options_audio_settings_fs (transition_right); select_calibrate_lag -> options_calibrate_lag_fs (runs setup_calibration_lag_none, transition_right); select_controller_settings -> options_controller_settings_fs (transition_right); select_manage_band -> options_choose_band_fs (transition_right); select_data_settings -> options_data_settings_fs (transition_right); select_bonus_videos -> options_bonus_videos_fs (transition_right); select_credits -> options_credits_fs (transition_right); select_store -> options_choose_band_for_store_fs (transition_right); select_top_rockers -> options_top_rockers_select_mode_fs (transition_right); select_cheats -> options_cheats_fs (transition_right); go_back -> main_menu_fs (transition_left) |
| `options_audio_settings_fs` | `create_audio_settings_menu` (menu_audio_settings.qb) | - | go_back -> options_select_option_fs (transition_left) |
| `options_controller_settings_fs` | `create_controller_settings_menu` (menu_controller_settings.qb) | - | select_calibrate_whammy_bar -> calibrate_whammy_bar_from_main_options_fs (transition_right); select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs (transition_right); go_back -> options_select_option_fs (transition_left) |
| `calibrate_whammy_bar_fs` | `create_whammy_bar_calibration_menu` (menus_whammy_star_calibration.qb) | - | go_back -> previous state |
| `calibrate_whammy_bar_from_main_options_fs` | `create_whammy_bar_calibration_menu` (menus_whammy_star_calibration.qb) | - | go_back -> previous state (transition_left) |
| `calibrate_star_power_trigger_fs` | `create_star_power_trigger_calibration_menu` (menus_whammy_star_calibration.qb) | - | go_back -> previous state (transition_left) |
| `options_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> script check_autosave_for_sign_out; memcard_sequence_save_failed -> options_select_option_fs (transition_left) |
| `options_calibrate_lag_dialog_1_fs` | `create_calibrate_lag_dialog_menu` (menu_calibrate_lag.qb) | title_text AUDIO TEST, body_text First, we will do an audio only calibration. Just strum to the beat of the clicks. Try to make your strum bar click at exactly the same time as the audio click., #0 dialog_1 | continue -> script calibrate_lag_dialog_where_to_go (runs setup_calibrate_lag_audio_test) |
| `options_calibrate_lag_dialog_2_fs` | `create_calibrate_lag_dialog_menu` (menu_calibrate_lag.qb) | title_text VIDEO TEST, body_text Next, we will do a video only calibration test. Try to strum when the circles line up perfectly with the target., #0 dialog_2 | continue -> script calibrate_lag_dialog_where_to_go (runs setup_calibrate_lag_video_test) |
| `options_calibrate_lag_fs` | `create_calibrate_lag_menu` (menu_calibrate_lag.qb) | from_in_game 0 | continue -> options_autosave_fs; go_back -> options_select_option_fs (transition_left); show_dialog_1 -> options_calibrate_lag_dialog_1_fs (runs setup_calibration_lag_dialog_1); show_dialog_2 -> options_calibrate_lag_dialog_2_fs (runs setup_calibration_lag_dialog_2) |
| `options_choose_band_fs` | `create_choose_band_menu` (menu_choose_band.qb) | - | select_new_band -> options_enter_band_name_fs (transition_right); select_existing_band -> options_manage_band_fs (transition_right); go_back -> options_select_option_fs (transition_left) |
| `options_manage_band_fs` | `create_manage_band_menu` (menu_manage_band.qb) | - | select_rename_band -> options_enter_band_name_for_manage_band_fs (transition_right); select_delete_band -> options_confirm_band_delete_fs (transition_right); go_back -> options_choose_band_fs (transition_left) |
| `options_enter_band_name_for_manage_band_fs` | `create_enter_band_name_menu` (menu_enter_band_name.qb) | - | enter_band_name -> options_manage_band_fs (transition_right); go_back -> options_manage_band_fs (transition_left); enter_band_name_for_manage_band -> options_manage_band_fs (transition_right) |
| `options_confirm_band_delete_fs` | `create_confirm_band_delete_menu` (menu_confirm_band_delete.qb) | popup | continue -> script options_confirm_band_delete_where_to_go; go_back -> options_manage_band_fs (transition_left) |
| `options_delete_band_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> options_choose_band_fs; memcard_sequence_save_failed -> options_choose_band_fs |
| `options_data_settings_fs` | `create_data_settings_menu` (menu_data_settings.qb) | - | select_save_game -> options_save_fs; select_load_game -> options_load_fs; go_back -> options_select_option_fs (transition_left) |
| `options_save_fs` | `memcard_sequence_begin_save` (guitar_memcard.qb) | - | memcard_sequence_save_success -> options_data_settings_fs; memcard_sequence_save_failed -> options_data_settings_fs |
| `options_load_fs` | `memcard_sequence_begin_load` (guitar_memcard.qb) | - | memcard_sequence_load_success -> options_data_settings_fs; memcard_sequence_load_failed -> options_data_settings_fs |
| `options_bonus_videos_fs` | `create_bonus_videos_menu` (menu_bonus_videos.qb) | - | continue -> options_video_play_state_fs (transition_right); select_credits -> options_credits_fs; go_back -> options_select_option_fs (transition_left) |
| `options_video_play_state_fs` | `on_options_video_play` (-) | - | continue -> options_bonus_videos_fs; go_back -> options_bonus_videos_fs |
| `options_credits_fs` | `create_credits_menu` (menu_credits.qb) | - | continue -> options_bonus_videos_fs; go_back -> options_bonus_videos_fs |
| `options_top_rockers_select_mode_fs` | `create_select_quickplay_mode` (menu_quickplay_select_mode.qb) | - | select_p1_quickplay -> options_top_rockers_difficulty_select_fs (runs setup_top_rockers_single); select_p2_quickplay -> options_top_rockers_difficulty_select_fs (runs setup_top_rockers_coop); go_back -> options_select_option_fs (runs destroy_select_quickplay_mode, transition_left) |
| `options_top_rockers_difficulty_select_fs` | `mqsm_focus_difficulty_menu` (menu_quickplay_select_mode.qb) | - | continue -> options_toprockers_setlist_fs (runs setup_top_rockers_for_mode, transition_right); go_back -> options_top_rockers_select_mode_fs |
| `options_toprockers_setlist_fs` | `create_setlist_menu` (menu_setlist.qb) | - | continue -> script keep_song_preview_for_top_rockers (transition_right); go_back -> options_top_rockers_select_mode_fs (runs reset_top_rockers_mode, transition_left) |
| `options_toprockers_fs` | `create_top_rockers_menu` (menu_top_rockers.qb) | for_options 1 | continue -> options_toprockers_setlist_fs (transition_left) |
| `options_cheats_fs` | `create_cheats_menu` (menu_cheats.qb) | - | continue -> options_select_option_fs (transition_right); enter_new_cheat -> options_enter_new_cheat_fs; go_back -> script go_back_from_cheats (transition_left) |
| `options_enter_new_cheat_fs` | `cheats_zoomin_guitar` (menu_cheats.qb) | - | new_cheat_finished -> options_cheats_fs |
| `options_choose_band_for_store_fs` | `create_choose_band_menu` (menu_choose_band.qb) | - | select_new_band -> options_enter_band_name_fs (transition_right); select_existing_band -> store_fs (runs set_store_came_from_options); go_back -> options_select_option_fs (transition_left) |
| `options_enter_band_name_fs` | `create_enter_band_name_menu` (menu_enter_band_name.qb) | - | enter_band_name_for_manage_band -> options_choose_band_fs (transition_right); enter_band_name -> store_fs (runs set_store_came_from_options); enter_no_band -> options_no_band_fs (transition_right); go_back -> previous state (transition_left) |
| `options_no_band_fs` | `create_no_band_menu` (menu_no_band_name.qb) | popup | continue -> options_enter_band_name_fs (transition_right); go_back -> options_enter_band_name_fs (transition_left) |
| `store_fs` | `create_store_menu` (menu_store.qb) | - | select_guitars -> store_guitars_fs; select_finishes -> store_finishes_fs; select_songs -> store_songs_fs; select_characters -> store_characters_fs; select_outfits -> store_outfits_fs; select_styles -> store_styles_fs; select_videos -> store_videos_fs; select_downloads -> store_downloads_fs (runs store_select_downloads); go_back -> script store_maybe_autosave |
| `store_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> script go_back_to_where_you_came_from; memcard_sequence_save_failed -> script go_back_to_where_you_came_from |
| `store_songs_fs` | `create_store_songs_menu` (menu_store.qb) | - | go_back -> store_fs |
| `store_guitars_fs` | `create_store_guitars_menu` (menu_store.qb) | - | go_back -> store_fs |
| `store_finishes_fs` | `create_store_guitar_finishes_menu` (menu_store.qb) | - | go_back -> store_fs |
| `store_characters_fs` | `create_store_characters_menu` (menu_store.qb) | - | go_back -> store_fs |
| `store_outfits_fs` | `create_store_outfits_menu` (menu_store.qb) | - | go_back -> store_fs |
| `store_styles_fs` | `create_store_styles_menu` (menu_store.qb) | - | go_back -> store_fs |
| `store_videos_fs` | `create_store_videos_menu` (menu_store.qb) | - | go_back -> store_fs |
| `store_downloads_fs` | `create_download_scan_menu` (guitar_download.qb) | - | continue -> store_fs |
| `practice_select_mode_fs` | `create_select_practice_mode_menu` (menu_select_practice_mode.qb) | - | select_practice -> practice_setlist_fs (transition_right); select_tutorial -> practice_tutorial_select_fs (transition_right); go_back -> main_menu_fs (transition_left) |
| `practice_setlist_fs` | `create_setlist_menu` (menu_setlist.qb) | - | continue -> script practice_check_song_for_parts (transition_right); go_back -> practice_select_mode_fs (transition_left) |
| `practice_select_part_fs` | `create_choose_practice_part_menu` (menu_choose_practice_part.qb) | - | continue -> practice_select_difficulty_fs (transition_right); go_back -> practice_setlist_fs (transition_left) |
| `practice_select_difficulty_fs` | `create_select_difficulty_menu` (menu_select_difficulty.qb) | - | continue -> practice_select_song_section_fs (transition_right); go_back -> script practice_check_song_for_parts_back (transition_left) |
| `practice_select_song_section_fs` | `create_choose_practice_section_menu` (menu_choose_practice_section.qb) | - | continue -> practice_select_speed_fs; go_back -> script where_do_we_go_from_practice (runs end_practice_song, transition_left) |
| `practice_select_speed_fs` | `create_choose_practice_speed_menu` (menu_choose_practice_speed.qb) | - | continue -> practice_play_song_fs (runs practice_start_song); go_back -> previous state |
| `practice_play_song_fs` | `` (-) | - | pause_game -> practice_pause_fs; end_song -> practice_newspaper_fs (runs practice_reset_char_id) |
| `practice_pause_fs` | `create_pause_menu` (menu_pause.qb) | for_practice 1 | select_resume -> practice_play_song_fs; select_restart -> practice_restart_warning_fs; select_change_speed -> practice_change_speed_quit_warning_fs; select_options -> practice_options_fs; select_change_section -> practice_change_section_quit_warning_fs; select_new_song -> practice_new_song_quit_warning_fs; select_quit -> practice_quit_warning_fs |
| `practice_options_fs` | `create_pause_menu` (menu_pause.qb) | for_options 1 | select_audio_settings -> practice_audio_settings_fs; select_calibrate_lag -> practice_calibrate_lag_warning; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; select_lefty_flip -> practice_lefty_flip_warning; go_back -> practice_pause_fs |
| `practice_audio_settings_fs` | `create_audio_settings_menu` (menu_audio_settings.qb) | popup 1 | continue -> practice_pause_fs; go_back -> previous state |
| `practice_calibrate_lag_fs` | `create_calibrate_lag_menu` (menu_calibrate_lag.qb) | - | continue -> practice_calibrate_autosave_fs; go_back -> practice_play_song_fs (runs practice_calibrate_restart_song); show_dialog_1 -> options_calibrate_lag_dialog_1_fs (runs setup_calibration_lag_dialog_1); show_dialog_2 -> options_calibrate_lag_dialog_2_fs (runs setup_calibration_lag_dialog_2) |
| `practice_calibrate_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> practice_play_song_fs (runs practice_calibrate_restart_song); memcard_sequence_save_failed -> practice_play_song_fs (runs practice_calibrate_restart_song) |
| `practice_restart_warning_fs` | `create_restart_warning_menu` (menu_restart_warning.qb) | - | continue -> practice_play_song_fs (runs practice_restart_song); go_back -> previous state |
| `practice_quit_warning_fs` | `create_quit_warning_menu` (menu_quit_warning.qb) | - | continue -> script where_do_we_go_from_practice (runs end_practice_song); go_back -> practice_pause_fs |
| `practice_change_speed_quit_warning_fs` | `create_quit_warning_menu` (menu_quit_warning.qb) | option2_text CHANGE SPEED, menu_pos (470, 475), bg_dims (400, 80), #0 no_joiners | continue -> practice_change_speed_fs; go_back -> previous state |
| `practice_change_section_quit_warning_fs` | `create_quit_warning_menu` (menu_quit_warning.qb) | option2_text CHANGE SECTION, menu_pos (445, 475), bg_dims (500, 80), #0 no_joiners | continue -> practice_select_song_section_fs (runs end_practice_song); go_back -> previous state |
| `practice_new_song_quit_warning_fs` | `create_quit_warning_menu` (menu_quit_warning.qb) | option2_text NEW SONG, menu_pos (520, 475), bg_dims (350, 80), #0 no_joiners | continue -> practice_setlist_fs (runs end_practice_song); go_back -> previous state |
| `practice_change_speed_fs` | `create_choose_practice_speed_menu` (menu_choose_practice_speed.qb) | - | continue -> practice_play_song_fs (runs practice_restart_song); go_back -> practice_pause_fs (runs clean_up_user_control_helpers) |
| `practice_newspaper_fs` | `create_newspaper_menu` (menu_newspaper.qb) | for_practice 1 | restart -> practice_play_song_fs (runs practice_restart_song); change_speed -> practice_select_speed_fs (runs kill_gem_scroller); change_section -> practice_select_song_section_fs (runs end_practice_song); new_song -> practice_setlist_fs (runs end_practice_song); back_2_setlist -> script where_do_we_go_from_practice (runs end_practice_song); exit -> main_menu_fs (runs end_practice_song) |
| `practice_end_fs` | `create_practice_end_menu` (menu_practice_end.qb) | - | restart -> practice_play_song_fs (runs practice_restart_song); change_speed -> practice_select_speed_fs (runs kill_gem_scroller); change_section -> practice_select_song_section_fs (runs end_practice_song); new_song -> practice_setlist_fs (runs end_practice_song); exit -> script where_do_we_go_from_practice (runs end_practice_song) |
| `practice_tutorial_select_fs` | `create_tutorial_select_menu` (menu_tutorial_select.qb) | - | continue -> practice_play_tutorial_fs (runs run_training_script, transition_right); go_back -> script where_do_we_go_from_practice (transition_left) |
| `practice_play_tutorial_fs` | `` (-) | - | complete_tutorial -> practice_tutorial_autosave_fs; quit_tutorial -> practice_tutorial_select_fs |
| `practice_tutorial_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> practice_tutorial_select_fs; memcard_sequence_save_failed -> practice_tutorial_select_fs |
| `quickplay_select_difficulty_fs` | `create_select_difficulty_menu` (menu_select_difficulty.qb) | - | continue -> quickplay_setlist_fs (transition_right); go_back -> main_menu_fs (transition_left) |
| `quickplay_setlist_fs` | `create_setlist_menu` (menu_setlist.qb) | - | continue -> quickplay_play_song_fs (runs quickplay_start_song); go_back -> quickplay_select_difficulty_fs (transition_left) |
| `quickplay_play_song_fs` | `create_play_song_menu` (guitar_menu.qb) | - | pause_game -> quickplay_pause_fs; win_song -> quickplay_win_song_fs (runs kill_gem_scroller); fail_song -> quickplay_fail_song_fs; controller_disconnect -> controller_disconnect_fs |
| `quickplay_pause_fs` | `create_pause_menu` (menu_pause.qb) | - | select_resume -> quickplay_play_song_fs; select_restart -> quickplay_restart_warning_fs; select_practice -> quickplay_practice_warning_fs; select_options -> quickplay_pause_options_fs; select_quit -> quickplay_quit_warning_fs; select_debug_menu -> debug_menu_fs |
| `quickplay_pause_options_fs` | `create_pause_menu` (menu_pause.qb) | for_options 1 | select_audio_settings -> quickplay_audio_settings_fs; select_calibrate_lag -> quickplay_calibrate_lag_warning; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; select_lefty_flip -> quickplay_lefty_flip_warning; go_back -> quickplay_pause_fs |
| `quickplay_restart_warning_fs` | `create_restart_warning_menu` (menu_restart_warning.qb) | - | continue -> quickplay_play_song_fs (runs career_restart_song); go_back -> quickplay_pause_fs |
| `quickplay_controller_settings_fs` | `create_controller_settings_menu` (menu_controller_settings.qb) | popup 1 | select_lefty_flip -> quickplay_lefty_flip_warning; select_calibrate_whammy_bar -> calibrate_whammy_bar_fs; select_calibrate_star_power_trigger -> calibrate_star_power_trigger_fs; go_back -> quickplay_pause_fs |
| `quickplay_practice_warning_fs` | `create_practice_warning_menu` (menu_practice_warning.qb) | - | continue -> practice_select_song_section_fs (runs quickplay_go_to_practice_setup); go_back -> previous state |
| `quickplay_audio_settings_fs` | `create_audio_settings_menu` (menu_audio_settings.qb) | popup 1 | continue -> quickplay_pause_fs; go_back -> previous state |
| `quickplay_video_settings_fs` | `create_video_settings_menu` (menu_video_settings.qb) | popup 1 | select_calibrate_lag -> quickplay_calibrate_lag_warning; go_back -> previous state |
| `quickplay_calibrateautosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> quickplay_play_song_fs (runs career_restart_song); memcard_sequence_save_failed -> quickplay_play_song_fs (runs career_restart_song) |
| `quickplay_calibrate_lag_fs` | `create_calibrate_lag_menu` (menu_calibrate_lag.qb) | - | continue -> quickplay_calibrateautosave_fs; go_back -> quickplay_play_song_fs (runs career_restart_song); show_dialog_1 -> options_calibrate_lag_dialog_1_fs (runs setup_calibration_lag_dialog_1); show_dialog_2 -> options_calibrate_lag_dialog_2_fs (runs setup_calibration_lag_dialog_2) |
| `quickplay_fail_song_fs` | `create_fail_song_menu` (menu_fail_song.qb) | - | select_practice -> quickplay_fail_song_fs; select_retry -> quickplay_play_song_fs; select_new_song -> quickplay_setlist_fs (runs kill_gem_scroller); select_quit -> main_menu_fs (runs quickplay_song_select_quit) |
| `quickplay_song_ended_fs` | `create_song_ended_menu` (menu_song_ended.qb) | - | select_retry -> quickplay_play_song_fs; select_new_song -> quickplay_setlist_fs (runs kill_gem_scroller); select_quit -> main_menu_fs (runs kill_gem_scroller) |
| `quickplay_quit_warning_fs` | `create_quit_warning_menu` (menu_quit_warning.qb) | - | continue -> quickplay_song_ended_fs (runs xenon_singleplayer_session_complete_uninit, spawned_func); go_back -> quickplay_pause_fs |
| `quickplay_win_song_fs` | `create_newspaper_menu` (menu_newspaper.qb) | - | continue -> quickplay_toprockers_fs; try_again -> quickplay_play_song_fs (runs start_song); save_and_try_again -> quickplay_tryagainautosave_fs; select_detailed_stats -> quickplay_detailed_stats_fs (runs set_quickplay_newspaper_not_first_time); quit -> main_menu_fs |
| `quickplay_tryagainautosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> quickplay_play_song_fs (runs start_song); memcard_sequence_save_failed -> quickplay_play_song_fs (runs start_song) |
| `quickplay_detailed_stats_fs` | `create_detailed_stats_menu` (menu_detailed_stats.qb) | - | go_back -> quickplay_win_song_fs; continue -> quickplay_toprockers_fs |
| `quickplay_toprockers_fs` | `create_top_rockers_menu` (menu_top_rockers.qb) | - | continue -> quickplay_autosave_fs |
| `quickplay_autosave_fs` | `memcard_sequence_begin_autosave` (guitar_memcard.qb) | - | memcard_sequence_save_success -> quickplay_setlist_fs; memcard_sequence_save_failed -> quickplay_setlist_fs |

### 2.1 Menu input, the fail menu and the encore cash (notes round 27)

- Menu events from the controller:
  - Each newly pressed mapped button sends its event once per press.
    On Xbox 360: A / green = choose, B / red = back, Y / yellow,
    X / blue, LB / orange, Back. A held button sends nothing more.
  - Up / down come from the d-pad (guitar strum = d-pad; lefty flip
    swaps them). Each sends its event on the first frame of the press,
    then repeats while held.
  - A frame has one direction slot. A newly pressed mapped button on
    the same frame takes it, and that frame's direction is lost.
- A menu built by a frame's scripts first takes input on the next
  frame. That frame's controller events were already sent.
- Fail menu (`create_fail_song_menu`):
  - items: RETRY SONG; then PRACTICE (career, non-boss song) or
    TUTORIAL (boss song, guitar controller); then NEW SONG and QUIT;
  - focus starts on RETRY SONG, and the list wraps;
  - the menu is built on the frame the game pauses after the song-lost
    transition. It takes input from the next frame.
  - RETRY SONG: stop the fail sounds, unpause, `select_retry`, then
    `restart_song`. Details are in gameplay-notes-r2.md, notes round
    27, Q2.
- Encore / Aerosmith confirmation screens:
  - they show the just-won song's new cash and use it up;
  - LEAVE (`quit`, only while the encore is ready) goes to the results;
  - the results' `career_find_newspaper_successor` then finds no new
    cash, so no cash screen follows LEAVE.

## 3. Screens

### 3.1 Where each screen's values are

A screen is the elements its flow state's create script (2) builds. The
generated file `screens-elements.md` lists, for every script of the disc
that builds or animates screen elements (debug menus left out), each
element in order with every value the data gives: type, id, parent,
texture, font, text, pos, dims, scale, just, rgba, alpha, z_priority,
rot_angle, blend, shadow, and each animation (morph) with its target
values, time and motion. Values the script computes from data are given
as the computed number; values that depend on the running game (an
argument, a player's name, a song title) are given as the data
expression with its parts. Shared builders used by many screens are in
the same file under their own names: `new_menu` (vertical menus),
`create_menu_backdrop`, `displaySprite`, `displayText`,
`fit_text_in_rectangle`, the dialog box and popup builders
(`dialogbox.qb`, `menu_popup.qb`, `panelmessage.qb`).

### 3.2 Screens checked on captures

| Capture | Flow state, create script | Check |
| --- | --- | --- |
| `00_title.png`, `boot/press_start_*.png` | `bootup_press_any_button_fs`, `create_press_any_button_menu` | not measured |
| `01_controller_help.png` | `bootup_using_guitar_controller_fs`, `create_using_guitar_controller_menu` | not measured |
| `02_main_menu.png` | `main_menu_fs`, `create_main_menu` | menu items at `g_mm_base_menu_pos` (874, 360), item pitch `menu_offset` (0, 45): text row tops on the capture 380, 425, 470, 516, 560 (pitch 45, 45, 46, 44); focus bar `hilite_bar_01` 240 x 45 plus two `character_hub_hilite_bookend` 32 x 46 at x -136 and +136 (304 px wide in all, as on the capture); unfocused text `g_menu_colors.md_violet_grey` (190, 180, 200) is (182, 171, 193) on the capture (display gamma, 1.5) |
| `03_nofail_unlocked.png` | `options_enter_new_cheat_fs`, `cheats_zoomin_guitar` | not measured |
| `04_setlist_make_it.png` | `quickplay_setlist_fs`, `create_setlist_menu` | not measured |
| `05_results_make_it.png` | `quickplay_win_song_fs`, `create_newspaper_menu` | not measured |
| `makeit_*`, `movinout_*` | `quickplay_play_song_fs`, HUD (5) | 1-player score box position (1.2) |

The L-U2 set (`ui/` under the refcaps directory, `ui/MANIFEST.tsv` gives
file, flow state and note for each) adds, not yet measured:
`bootup_do_memcard_sequence_fs` (load popup), `quickplay_select_difficulty_fs`,
`quickplay_setlist_fs` (and the Vault tab), song intro title,
`quickplay_pause_fs`, `quickplay_pause_options_fs`,
`quickplay_audio_settings_fs`, `quickplay_fail_song_fs`,
`quickplay_win_song_fs`, `quickplay_detailed_stats_fs`,
`options_select_option_fs`, `options_audio_settings_fs`,
`options_calibrate_lag_fs`, `options_controller_settings_fs`,
`options_choose_band_fs`, `options_data_settings_fs`,
`options_bonus_videos_fs`, `options_choose_band_for_store_fs`,
`options_top_rockers_select_mode_fs`, `options_cheats_fs` (with and
without the warning box), `options_enter_new_cheat_fs`,
`practice_select_mode_fs`, `practice_setlist_fs`, `practice_select_part_fs`,
`practice_select_difficulty_fs`, `practice_select_song_section_fs`,
`practice_select_speed_fs`, `mp_select_controller_fs`,
`online_signin_warning_fs`, `career_enter_band_name_fs`, `career_no_band_fs`,
`career_select_difficulty_fs`, `career_select_character_fs`,
`career_character_hub_fs`, `career_select_outfit_fs`,
`career_select_guitar_fs`, `store_fs`, `store_songs_fs`, the 1-player HUD
(start, red meter, 16 frames late in a song) and two 60 fps videos (main
menu focus change, setlist scroll; the emulator window updates every 4th
frame). Every other screen: no capture yet.

## 4. Song intro (song title, highway, HUD entry)

When a song starts, `play_intro` picks one timing set: `fast` ->
`fastintro_sequence_props`, `practice` -> `practice_sequence_props`,
otherwise `intro_sequence_props` (`immediate_sequence_props` exists in the
data; the global `current_intro` starts as `fast_intro_sequence_props`, a
name with no struct on the disc). Times are ms of song time relative to
the song's start time (`current_starttime`); each step starts on the
first frame whose song time is past its start time.

| Key | `intro_sequence_props` | `fastintro_sequence_props` | `practice_sequence_props` | `immediate_sequence_props` |
| --- | --- | --- | --- | --- |
| `song_title_pos` | (255, 75) | (255, 75) | (255, 75) | (255, 75) |
| `performed_by_pos` | (255, 135) | (255, 135) | (255, 135) | (255, 135) |
| `song_artist_pos` | (255, 150) | (255, 150) | (255, 150) | (255, 150) |
| `covered_by_text_pos` | (255, 200) | (255, 200) | (255, 200) | (255, 200) |
| `covered_by_pos` | (255, 215) | (255, 215) | (255, 215) | (255, 215) |
| `song_title_start_time` | -6500 | -6700 | -6500 | 0 |
| `song_title_fade_time` | 700 | 700 | 700 | 700 |
| `song_title_on_time` | 3000 | 3000 | 3000 | 0 |
| `highway_start_time` | -2000 | -2000 | -3000 | 0 |
| `highway_move_time` | 2000 | 2000 | 2000 | 0 |
| `button_ripple_start_time` | -800 | -800 | -1800 | 0 |
| `button_ripple_per_button_time` | 100 | 100 | 100 | 0 |
| `hud_start_time` | -400 | -400 | -1400 | 0 |
| `hud_move_time` | 200 | 200 | 200 | 0 |

- Song title text (not in tutorial mode): at `song_title_start_time` the
  title, artist, "AS PERFORMED BY" line and, when the song has one, the
  "COVERED BY" lines (all upper case) move to their positions above.
  The fade-in over `song_title_fade_time` starts without blocking, and
  the `song_title_on_time` wait counts from that same moment. The fade
  out over `song_title_fade_time` starts when the wait ends. With the
  disc values (700 / 3000): fading in 0-700 ms, full until 3000 ms,
  fading out 3000-3700 ms, measured from `song_title_start_time`. With
  `song_title_on_time` 0 nothing is shown.
  Elements (built by `setup_sprites`, font `text_a10`, `just` left top,
  z 5, shadow offset (1, 1)): `intro_song_info_text` scale 1.23, rgba
  (210, 210, 210, 250); `intro_performed_by_text` scale (1, 0.5), rgba
  (230, 205, 160, 255); `intro_artist_info_text` scale 1, rgba (255, 190,
  70, 255); `intro_covered_by_text` scale (1, 0.5), rgba (230, 205, 160,
  255); `intro_covered_by` scale 1, rgba (255, 190, 70, 255).
- Highway (`intro_highway_move`, skipped with the performance-mode cheat):
  starts at `highway_start_time`. `highway_move_time` is not used: the
  rise is counted in frames (start y 720, speed -720/s x unscaled delta,
  times a factor starting at 1.0 that drops 0.00044 per frame). It is in
  place on the 129th frame at 60 fps (2.15 s) and on the 33rd frame at
  30 fps. See `gameplay-guitar.md` 1.
- Button ripple (each player): at `button_ripple_start_time` the
  `Notes_Ripple_Up_SFX` sound, then every `button_ripple_per_button_time`
  ms one more fret button pops up (5 buttons, 6 steps); the player's input
  is off until the ripple ends.
- HUD (unless `tutorial_disable_hud`): at `hud_start_time` each player's
  HUD moves in (5.4) over `hud_move_time`.

## 5. HUD

### 5.1 Which HUD

Per player (`setup_hud`), the 2D HUD layout struct is:

| `game_mode` | Struct |
| --- | --- |
| `p2_coop`, `p2_quickplay` | `coop_career_hud_2d_elements` |
| `p2_faceoff`, `p2_pro_faceoff` | `faceoff_hud_2d_elements` |
| `p2_battle`, or `boss_battle` = 1 | `battle_hud_2d_elements` |
| any other (1 player: `p1_career`, `p1_quickplay`, training) | `career_hud_2d_elements` |

(Online solo highways use `net_faceoff_hud_2d_elements_solo` /
`net_battle_hud_2d_elements_solo`; online is out of scope.)

Each player gets a container `HUD_2D_Container<p>` (`<p>` = `p1` or `p2`)
under `root_window` at (0, 0) with the struct's `scale` (career 0.7,
co-op 0.75, face-off 0.5, battle 0.75). Element ids are the data ids with
`<p>` appended.

### 5.2 How the struct's elements are placed

For each entry of the struct's `elements`, in order (defaults: `just`
left top, `zoff` 0, `rot` 0, `alpha` 1, `pos_off` (0, 0)):

- Entries with `parent_container` are containers. Parent: `element_parent`
  + `<p>` if given (falling back to the `p1` one when the `<p>` one does
  not exist), else `HUD_2D_Container<p>`. Position: the struct's value
  named by `pos_type` (for player 2 the `_p2` name; for player 1 in a
  2-player game the `_p1` name), plus the struct's
  `offscreen_note_streak_bar_off` (or its `_p1` / `_p2` form) for the
  `note_streak_bar` container, plus `pos_off`; rotation `rot` (`rot_p2`
  for player 2). No z_priority is given to containers.
- Entries with `container` (the rock meter tubes): a sprite under
  `element_parent<p>` at `pos_off` (`pos_off_p2` for player 2), size
  `element_dims` x `small_bulb_scale` (entries flagged `small_bulb`) or x
  `big_bulb_scale`, colour white (the entry's `rgba` is not used). When
  the entry has `initial_pos` the sprite starts there (player 2:
  `initial_pos_p2`) and remembers `pos_off` as its final position.
- Other entries: a sprite under `element_parent<p>` at `pos_off` (or
  `initial_pos`; for player 2 `initial_pos_p2`, else `pos_off_p2`); for
  `battle_pos` entries the position is the struct's `pos_type` value with
  `_p1` / `_p2`. Size: `dims` if given, else the texture's size; then x
  the entry's `scale` if given. Colour: the entry's `rgba`, else white.
  `flags` `flip_v` / `flip_h` apply to the players they name (`p1` /
  `p2`).
- `tube` and `full` sub-entries add child sprites `<id><p>tube` (centre
  bottom anchored, at `pos_off` + the tube's `pos_off`) and `<id><p>full`
  with their own texture, z and alpha.
- Entries with `create_once` are built for player 1 only (shared).

Then (not in `p2_battle` or boss battles) the score text and the 4
note-streak digits are added (5.3 rows `HUD2D_Score_Text`,
`HUD2D_Note_Streak_Text_<n>`): score font `num_a9`, scale 1.1, `just`
[right, right], z 20, white, glyph spacing 5, at (222, 70) or (226, 85)
in `p2_coop` / `p2_quickplay`; digits font `num_a7`, text "0", centre
anchored, z 25, no shadow, at (222 - 37 n, 78) for n = 1..4, digit 1
rgba (15, 15, 70, 200), digits 2-4 (230, 230, 230, 200).

Text messages (`hud_screen_elements`, one set per player, font `text_a6`,
`just` left top unless given, scale 1 unless given, rgba (210, 210, 210,
250), z 80): with 2 players each x becomes x x 0.4 + (player - 1) x 640
and y becomes y - `yoff`. Entries: `star_power_ready_text` (Text "Star Power Ready", pos (640, 230), alpha 0, just [center, top], yoff 0, shadow, shadow_offs (2, 2), shadow_rgba [0, 0, 0, 255]); `double_notes_text` (Text "Double Notes!", pos (640, 300), scale 0.7, just [center, top], yoff 0); `difficulty_up_text` (Text "Difficulty Up!", pos (640, 300), scale 0.7, just [center, top], yoff 0); `lefty_notes_text` (Text "Lefty Notes!", pos (640, 300), scale 0.7, just [center, top], yoff 0); `broken_string_text` (Text "Broken String!", pos (640, 300), scale 0.7, just [center, top], yoff 0); `whammy_attack_text` (Text "Whammy!", pos (640, 300), scale 0.7, just [center, top], yoff 0); `lightning_text` (Text "Amp Overload!", pos (640, 300), scale 0.7, just [center, top], yoff 0); `steal_text` (Text "JACKED!", pos (640, 300), scale 0.7, just [center, top], yoff 0); `steal1_text` (Text "THIEF!", pos (640, 300), scale 0.7, just [center, top], yoff 0); `steal2_text` (Text "Nothing to steal...", pos (640, 300), scale 0.7, just [center, top], yoff 0); `coop_raise_axe` (Text "Tilt guitar to trigger", pos (640, 300), scale 0.7, just [center, top], yoff 0, shadow, shadow_offs (2, 2), shadow_rgba [0, 0, 0, 255]); `coop_raise_axe_cont` (Text "Star Power", pos (640, 300), scale 1.1, just [center, top], yoff 0, shadow, shadow_offs (2, 2), shadow_rgba [0, 0, 0, 255]).

### 5.3 Element tables

Positions are in the parent's space (1.2); screen position of a
container = its `pos` x the struct `scale`. "texture size" = the
texture's own size (given next to its name). "starts at" = the sprite's
position until star power moves it to its final position (5.5).

#### `career_hud_2d_elements`

Struct values: offscreen_rock_pos (2000, 610); offscreen_score_pos (-500, 560); rock_pos (1260, 692); score_pos (300, 650); counter_pos (330, 810); offscreen_rock_pos_p1 (-500, 100); offscreen_score_pos_p1 (-500, 40); rock_pos_p1 (550, 100); score_pos_p1 (250, 40); counter_pos_p1 (-2000, 200); offscreen_rock_pos_p2 (2000, 100); offscreen_score_pos_p2 (2000, 40); rock_pos_p2 (1200, 100); score_pos_p2 (900, 40); counter_pos_p2 (-2000, 200); offscreen_note_streak_bar_off (0, 800); scale 0.7; small_bulb_scale 0.7; big_bulb_scale 1; z 0; score_frame_width 175; offscreen_gamertag_pos (0, -400); final_gamertag_pos (0, 0)

Player `p1` (1 player, `p1_quickplay`):

| id | kind | parent | texture (size) | pos | dims | just | z | alpha | rgba | other |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| HUD2D_rock_containerp1 | container | HUD_2D_Containerp1 |  | (2000, 610) |  |  | (none) |  |  |  |
| HUD2D_rock_glowp1 | sprite | HUD2D_rock_containerp1 | Char_Select_Hilite1 (64x64) | (-50, -100) | (350, 350) | [left, top] | -10 | 0 | [95, 205, 255, 255] |  |
| HUD2D_rock_bodyp1 | sprite | HUD2D_rock_containerp1 | HUD_rock_body (256x256) | (0, 0) | texture size | [left, top] | 20 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_bg_greenp1 | sprite | HUD2D_rock_bodyp1 | HUD_rock_BG_green (256x256) | (0, 0) | texture size | [left, top] | 16 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_bg_redp1 | sprite | HUD2D_rock_bodyp1 | HUD_rock_BG_red (256x256) | (0, 0) | texture size | [left, top] | 14 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_bg_yellowp1 | sprite | HUD2D_rock_bodyp1 | HUD_rock_BG_yellow (256x256) | (0, 0) | texture size | [left, top] | 15 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_lights_allp1 | sprite | HUD2D_rock_bodyp1 | HUD_rock_lights_all (256x128) | (0, 0) | texture size | [left, top] | 17 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_greenp1 | sprite | HUD2D_rock_bodyp1 | HUD_rock_lights_green (128x128) | (128, 0) | texture size | [left, top] | 18 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_redp1 | sprite | HUD2D_rock_bodyp1 | HUD_rock_lights_red (128x128) | (0, 0) | texture size | [left, top] | 18 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_yellowp1 | sprite | HUD2D_rock_bodyp1 | HUD_rock_lights_yellow (128x128) | (128, 0) | texture size | [center, top] | 18 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_needlep1 | sprite | HUD2D_rock_bodyp1 | HUD_rock_needle (16x128) | (132, 165) | texture size | [0.5, 0.8] | 19 | 1 | [255, 255, 255, 255] |  |
| HUD2D_bulb_container_1p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot -47.5 |
| HUD2D_rock_tube_1p1 | sprite | HUD2D_bulb_container_1p1 | HUD_rock_tube (64x128) | (0, -160) | (44.8, 89.6) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_1p1tube | sprite | HUD2D_bulb_container_1p1 | HUD_rock_tube_glow_fill (64x16) | (0, -120) | (44.8, 11.2) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_1p1full | sprite | HUD2D_bulb_container_1p1 | HUD_rock_tube_glow_full (64x128) | (0, -160) | (44.8, 89.6) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_bulb_container_2p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot -33 |
| HUD2D_rock_tube_2p1 | sprite | HUD2D_bulb_container_2p1 | HUD_rock_tube (64x128) | (0, -160) | (44.8, 89.6) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p1tube | sprite | HUD2D_bulb_container_2p1 | HUD_rock_tube_glow_fill (64x16) | (0, -120) | (44.8, 11.2) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p1full | sprite | HUD2D_bulb_container_2p1 | HUD_rock_tube_glow_full (64x128) | (0, -160) | (44.8, 89.6) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_bulb_container_3p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot -18.5 |
| HUD2D_rock_tube_3p1 | sprite | HUD2D_bulb_container_3p1 | HUD_rock_tube (64x128) | (0, -160) | (44.8, 89.6) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p1tube | sprite | HUD2D_bulb_container_3p1 | HUD_rock_tube_glow_fill (64x16) | (0, -120) | (44.8, 11.2) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p1full | sprite | HUD2D_bulb_container_3p1 | HUD_rock_tube_glow_full (64x128) | (0, -160) | (44.8, 89.6) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_bulb_container_4p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  |  |
| HUD2D_rock_tube_4p1 | sprite | HUD2D_bulb_container_4p1 | HUD_rock_tube (64x128) | (0, -170) | (64, 128) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_rock_tube_4p1tube | sprite | HUD2D_bulb_container_4p1 | HUD_rock_tube_glow_fill (64x16) | (0, -138) | (64, 16) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (0, 32) |
| HUD2D_rock_tube_4p1full | sprite | HUD2D_bulb_container_4p1 | HUD_rock_tube_glow_full (64x128) | (0, -170) | (64, 128) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_bulb_container_5p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot 21 |
| HUD2D_rock_tube_5p1 | sprite | HUD2D_bulb_container_5p1 | HUD_rock_tube (64x128) | (0, -170) | (64, 128) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_rock_tube_5p1tube | sprite | HUD2D_bulb_container_5p1 | HUD_rock_tube_glow_fill (64x16) | (0, -138) | (64, 16) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (0, 32) |
| HUD2D_rock_tube_5p1full | sprite | HUD2D_bulb_container_5p1 | HUD_rock_tube_glow_full (64x128) | (0, -170) | (64, 128) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_bulb_container_6p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot 42 |
| HUD2D_rock_tube_6p1 | sprite | HUD2D_bulb_container_6p1 | HUD_rock_tube (64x128) | (0, -170) | (64, 128) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_rock_tube_6p1tube | sprite | HUD2D_bulb_container_6p1 | HUD_rock_tube_glow_fill (64x16) | (0, -138) | (64, 16) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (0, 32) |
| HUD2D_rock_tube_6p1full | sprite | HUD2D_bulb_container_6p1 | HUD_rock_tube_glow_full (64x128) | (0, -170) | (64, 128) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_score_containerp1 | container | HUD_2D_Containerp1 |  | (-500, 560) |  |  | (none) |  |  |  |
| HUD2D_score_bodyp1 | sprite | HUD2D_score_containerp1 | HUD_score_body (256x256) | (0, 0) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_note_containerp1 | container | HUD_2D_Containerp1 |  | (330, 1610) |  |  | (none) |  |  |  |
| HUD2D_counter_bodyp1 | sprite | HUD2D_note_containerp1 | HUD_counter_body (256x128) | (-2, 0) | texture size | [left, top] | 9 | 1 | [255, 255, 255, 255] |  |
| HUD_counter_drump1 | sprite | HUD2D_note_containerp1 | HUD_counter_drum (256x64) | (4, 40) | texture size | [left, top] | 8 | 1 | [255, 255, 255, 255] |  |
| HUD2D_counter_drum_iconp1 | sprite | HUD2D_note_containerp1 | HUD_counter_drum_icon (64x64) | (44, 40) | texture size | [left, top] | 26 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_unlit_1p1 | sprite | HUD2D_score_containerp1 | hud_score_light_0 (32x32) | (0, 200) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_unlit_2p1 | sprite | HUD2D_score_containerp1 | hud_score_light_0 (32x32) | (0, 170) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_unlit_3p1 | sprite | HUD2D_score_containerp1 | hud_score_light_0 (32x32) | (0, 140) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_unlit_4p1 | sprite | HUD2D_score_containerp1 | hud_score_light_0 (32x32) | (0, 110) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_unlit_5p1 | sprite | HUD2D_score_containerp1 | hud_score_light_0 (32x32) | (0, 80) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_1p1 | sprite | HUD2D_score_containerp1 | hud_score_light_1 (32x32) | (0, 200) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_2p1 | sprite | HUD2D_score_containerp1 | hud_score_light_1 (32x32) | (0, 170) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_3p1 | sprite | HUD2D_score_containerp1 | hud_score_light_1 (32x32) | (0, 140) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_4p1 | sprite | HUD2D_score_containerp1 | hud_score_light_1 (32x32) | (0, 110) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_5p1 | sprite | HUD2D_score_containerp1 | hud_score_light_1 (32x32) | (0, 80) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_1p1 | sprite | HUD2D_score_containerp1 | hud_score_light_2 (32x32) | (0, 200) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_2p1 | sprite | HUD2D_score_containerp1 | hud_score_light_2 (32x32) | (0, 170) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_3p1 | sprite | HUD2D_score_containerp1 | hud_score_light_2 (32x32) | (0, 140) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_4p1 | sprite | HUD2D_score_containerp1 | hud_score_light_2 (32x32) | (0, 110) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_5p1 | sprite | HUD2D_score_containerp1 | hud_score_light_2 (32x32) | (0, 80) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_1ap1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_1a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_2ap1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_2a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_2bp1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_2b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_3ap1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_3a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_4ap1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_4a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_4bp1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_4b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_6bp1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_6b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_8bp1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_8b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_flashp1 | sprite | HUD2D_score_containerp1 | HUD_score_flash (128x128) | (128, 128) | texture size | [center, center] | 20 | 0 | [255, 255, 255, 255] |  |
| HUD2D_Score_Textp1 | text num_a9, scale (1.1, 1.1), font_spacing 5 | HUD2D_score_containerp1 |  | (222, 70) |  | [right, right] | 20 |  | [255, 255, 255, 255] |  |
| HUD2D_Note_Streak_Text_1p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (185, 78) |  | [center, center] | 25 |  | [15, 15, 70, 200] |  |
| HUD2D_Note_Streak_Text_2p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (148, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_3p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (111, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_4p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (74, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |

#### `coop_career_hud_2d_elements`

Struct values: offscreen_rock_pos (730, -440); offscreen_score_pos (730, -3000); rock_pos (730, 440); score_pos (730, 13); counter_pos (750, 73); offscreen_note_streak_bar_off (0, -600); scale 0.75; small_bulb_scale 0.7; big_bulb_scale 1; z 0; score_frame_width 200; offscreen_gamertag_pos (0, -400); final_gamertag_pos (0, 0)

Player `p1` (2 players, `p2_coop`):

| id | kind | parent | texture (size) | pos | dims | just | z | alpha | rgba | other |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| HUD2D_rock_containerp1 | container | HUD_2D_Containerp1 |  | UNKNOWN (no offscreen_rock_pos_p1 in the struct) |  |  | (none) |  |  |  |
| HUD2D_2p_c_rock_shadowp1 | sprite | HUD2D_rock_containerp1 | HUD_2p_c_rock_shadow (128x128) | (0, 0) | texture size | [left, top] | -1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_bodyp1 | sprite | HUD2D_rock_containerp1 | HUD_2p_c_rock_body (256x256) | (0, 0) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_lights_allp1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_lights_all (256x128) | (0, 0) | texture size | [left, top] | 1 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_greenp1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_light_green (128x128) | (128, 32) | texture size | [left, top] | 2 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_redp1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_light_red (128x128) | (0, 32) | texture size | [left, top] | 2 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_yellowp1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_light_yellow (128x64) | (128, 32) | texture size | [center, top] | 2 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_needlep1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_needle (16x128) | (132, 145) | texture size | [0.5, 0.7] | 3 | 1 | [255, 255, 255, 255] |  |
| HUD2D_bulb_container_1p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot -47.5 |
| HUD2D_rock_tube_1p1 | sprite | HUD2D_bulb_container_1p1 | HUD_rock_tube (64x128) | (0, -155) | (44.8, 89.6) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_1p1tube | sprite | HUD2D_bulb_container_1p1 | HUD_rock_tube_glow_fill (64x16) | (0, -115) | (44.8, 11.2) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_1p1full | sprite | HUD2D_bulb_container_1p1 | HUD_rock_tube_glow_full (64x128) | (0, -155) | (44.8, 89.6) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_bulb_container_2p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot -33 |
| HUD2D_rock_tube_2p1 | sprite | HUD2D_bulb_container_2p1 | HUD_rock_tube (64x128) | (0, -155) | (44.8, 89.6) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p1tube | sprite | HUD2D_bulb_container_2p1 | HUD_rock_tube_glow_fill (64x16) | (0, -115) | (44.8, 11.2) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p1full | sprite | HUD2D_bulb_container_2p1 | HUD_rock_tube_glow_full (64x128) | (0, -155) | (44.8, 89.6) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_bulb_container_3p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot -18.5 |
| HUD2D_rock_tube_3p1 | sprite | HUD2D_bulb_container_3p1 | HUD_rock_tube (64x128) | (0, -155) | (44.8, 89.6) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p1tube | sprite | HUD2D_bulb_container_3p1 | HUD_rock_tube_glow_fill (64x16) | (0, -115) | (44.8, 11.2) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p1full | sprite | HUD2D_bulb_container_3p1 | HUD_rock_tube_glow_full (64x128) | (0, -155) | (44.8, 89.6) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_bulb_container_4p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  |  |
| HUD2D_rock_tube_4p1 | sprite | HUD2D_bulb_container_4p1 | HUD_rock_tube (64x128) | (0, -170) | (64, 128) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_rock_tube_4p1tube | sprite | HUD2D_bulb_container_4p1 | HUD_rock_tube_glow_fill (64x16) | (0, -138) | (64, 16) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (0, 32) |
| HUD2D_rock_tube_4p1full | sprite | HUD2D_bulb_container_4p1 | HUD_rock_tube_glow_full (64x128) | (0, -170) | (64, 128) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_bulb_container_5p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot 21 |
| HUD2D_rock_tube_5p1 | sprite | HUD2D_bulb_container_5p1 | HUD_rock_tube (64x128) | (0, -170) | (64, 128) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_rock_tube_5p1tube | sprite | HUD2D_bulb_container_5p1 | HUD_rock_tube_glow_fill (64x16) | (0, -138) | (64, 16) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (0, 32) |
| HUD2D_rock_tube_5p1full | sprite | HUD2D_bulb_container_5p1 | HUD_rock_tube_glow_full (64x128) | (0, -170) | (64, 128) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_bulb_container_6p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot 42 |
| HUD2D_rock_tube_6p1 | sprite | HUD2D_bulb_container_6p1 | HUD_rock_tube (64x128) | (0, -170) | (64, 128) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_rock_tube_6p1tube | sprite | HUD2D_bulb_container_6p1 | HUD_rock_tube_glow_fill (64x16) | (0, -138) | (64, 16) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (0, 32) |
| HUD2D_rock_tube_6p1full | sprite | HUD2D_bulb_container_6p1 | HUD_rock_tube_glow_full (64x128) | (0, -170) | (64, 128) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (0, 0) |
| HUD2D_score_containerp1 | container | HUD_2D_Containerp1 |  | UNKNOWN (no offscreen_score_pos_p1 in the struct) |  |  | (none) |  |  |  |
| HUD2D_score_bodyp1 | sprite | HUD2D_score_containerp1 | HUD_2p_c_score_body (256x128) | (0, 0) | texture size | [left, top] | 19 | 1 | [255, 255, 255, 255] |  |
| HUD2D_light_container_1p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot 223 |
| HUD2D_score_light_unlit_1p1 | sprite | HUD2D_light_container_1p1 | hud_score_light_0 (32x32) | (0, -80) | texture size | [center, center] | 0 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_light_container_2p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot 202 |
| HUD2D_score_light_unlit_2p1 | sprite | HUD2D_light_container_2p1 | hud_score_light_0 (32x32) | (0, -80) | texture size | [center, center] | 0 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_light_container_3p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot 181 |
| HUD2D_score_light_unlit_3p1 | sprite | HUD2D_light_container_3p1 | hud_score_light_0 (32x32) | (0, -80) | texture size | [center, center] | 0 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_light_container_4p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot 160 |
| HUD2D_score_light_unlit_4p1 | sprite | HUD2D_light_container_4p1 | hud_score_light_0 (32x32) | (0, -80) | texture size | [center, center] | 0 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_light_container_5p1 | container | HUD2D_rock_containerp1 |  | (128, 128) |  |  | (none) |  |  | rot 139 |
| HUD2D_score_light_unlit_5p1 | sprite | HUD2D_light_container_5p1 | hud_score_light_0 (32x32) | (0, -80) | texture size | [center, center] | 0 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_halflit_1p1 | sprite | HUD2D_light_container_1p1 | hud_score_light_1 (32x32) | (0, -80) | texture size | [center, center] | 1 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_halflit_2p1 | sprite | HUD2D_light_container_2p1 | hud_score_light_1 (32x32) | (0, -80) | texture size | [center, center] | 1 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_halflit_3p1 | sprite | HUD2D_light_container_3p1 | hud_score_light_1 (32x32) | (0, -80) | texture size | [center, center] | 1 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_halflit_4p1 | sprite | HUD2D_light_container_4p1 | hud_score_light_1 (32x32) | (0, -80) | texture size | [center, center] | 1 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_halflit_5p1 | sprite | HUD2D_light_container_5p1 | hud_score_light_1 (32x32) | (0, -80) | texture size | [center, center] | 1 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_allwaylit_1p1 | sprite | HUD2D_light_container_1p1 | hud_score_light_2 (32x32) | (0, -80) | texture size | [center, center] | 2 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_allwaylit_2p1 | sprite | HUD2D_light_container_2p1 | hud_score_light_2 (32x32) | (0, -80) | texture size | [center, center] | 2 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_allwaylit_3p1 | sprite | HUD2D_light_container_3p1 | hud_score_light_2 (32x32) | (0, -80) | texture size | [center, center] | 2 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_allwaylit_4p1 | sprite | HUD2D_light_container_4p1 | hud_score_light_2 (32x32) | (0, -80) | texture size | [center, center] | 2 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_light_allwaylit_5p1 | sprite | HUD2D_light_container_5p1 | hud_score_light_2 (32x32) | (0, -80) | texture size | [center, center] | 2 | 1 | [255, 255, 255, 255] | rot 90; flip_h |
| HUD2D_score_nixie_1ap1 | sprite | HUD2D_rock_containerp1 | HUD_score_nixie_1a (128x128) | (70, 70) | (115.2, 115.2) | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_2ap1 | sprite | HUD2D_rock_containerp1 | HUD_score_nixie_2a (128x128) | (70, 70) | (115.2, 115.2) | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_2bp1 | sprite | HUD2D_rock_containerp1 | HUD_score_nixie_2b (128x128) | (70, 70) | (115.2, 115.2) | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_3ap1 | sprite | HUD2D_rock_containerp1 | HUD_score_nixie_3a (128x128) | (70, 70) | (115.2, 115.2) | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_4ap1 | sprite | HUD2D_rock_containerp1 | HUD_score_nixie_4a (128x128) | (70, 70) | (115.2, 115.2) | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_4bp1 | sprite | HUD2D_rock_containerp1 | HUD_score_nixie_4b (128x128) | (70, 70) | (115.2, 115.2) | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_6bp1 | sprite | HUD2D_rock_containerp1 | HUD_score_nixie_6b (128x128) | (70, 70) | (115.2, 115.2) | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_8bp1 | sprite | HUD2D_rock_containerp1 | HUD_score_nixie_8b (128x128) | (70, 70) | (115.2, 115.2) | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_flashp1 | sprite | HUD2D_rock_containerp1 | HUD_score_flash (128x128) | (128, 128) | texture size | [center, center] | 20 | 0 | [255, 255, 255, 255] |  |
| HUD2D_note_containerp1 | container | HUD_2D_Containerp1 |  | UNKNOWN (no counter_pos_p1 in the struct) + (0, -600) |  |  | (none) |  |  |  |
| HUD2D_counter_bodyp1 | sprite | HUD2D_note_containerp1 | HUD_counter_body (256x128) | (-2, 0) | texture size | [left, top] | 22 | 1 | [255, 255, 255, 255] |  |
| HUD_counter_drump1 | sprite | HUD2D_note_containerp1 | HUD_counter_drum (256x64) | (4, 40) | texture size | [left, top] | 21 | 1 | [255, 255, 255, 255] |  |
| HUD2D_counter_drum_iconp1 | sprite | HUD2D_note_containerp1 | HUD_counter_drum_icon (64x64) | (44, 40) | texture size | [left, top] | 26 | 1 | [255, 255, 255, 255] |  |
| HUD2D_Score_Textp1 | text num_a9, scale (1.1, 1.1), font_spacing 5 | HUD2D_score_containerp1 |  | (226, 85) |  | [right, right] | 20 |  | [255, 255, 255, 255] |  |
| HUD2D_Note_Streak_Text_1p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (185, 78) |  | [center, center] | 25 |  | [15, 15, 70, 200] |  |
| HUD2D_Note_Streak_Text_2p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (148, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_3p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (111, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_4p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (74, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |

Player `p2` (2 players, `p2_coop`):

| id | kind | parent | texture (size) | pos | dims | just | z | alpha | rgba | other |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| HUD2D_Score_Textp2 | text num_a9, scale (1.1, 1.1), font_spacing 5 | HUD2D_score_containerp2 |  | (226, 85) |  | [right, right] | 20 |  | [255, 255, 255, 255] |  |
| HUD2D_Note_Streak_Text_1p2 | text num_a7 '0', no shadow | HUD2D_note_containerp2 |  | (185, 78) |  | [center, center] | 25 |  | [15, 15, 70, 200] |  |
| HUD2D_Note_Streak_Text_2p2 | text num_a7 '0', no shadow | HUD2D_note_containerp2 |  | (148, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_3p2 | text num_a7 '0', no shadow | HUD2D_note_containerp2 |  | (111, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_4p2 | text num_a7 '0', no shadow | HUD2D_note_containerp2 |  | (74, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |

#### `faceoff_hud_2d_elements`

Struct values: offscreen_rock_pos (1024, -400); offscreen_score_pos_p1 (-500, 480); rock_pos (1024, 620); score_pos_p1 (450, 480); counter_pos_p1 (470, 650); offscreen_score_pos_p2 (2800, 480); score_pos_p2 (1850, 480); counter_pos_p2 (1830, 650); offscreen_note_streak_bar_off_p1 (-1000, 0); offscreen_note_streak_bar_off_p2 (1000, 0); use_note_streak_morph_pos 1; offscreen_gamertag_pos (0, -400); final_gamertag_pos (0, 0); scale 0.5; small_bulb_scale 0.6; big_bulb_scale 0.9; z 0; score_frame_width 175

Player `p1` (2 players, `p2_faceoff`):

| id | kind | parent | texture (size) | pos | dims | just | z | alpha | rgba | other |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| HUD2D_rock_containerp1 | container | HUD_2D_Containerp1 |  | UNKNOWN (no offscreen_rock_pos_p1 in the struct) |  |  | (none) |  |  |  |
| HUD2D_rock_bodyp1 | sprite | HUD2D_rock_containerp1 | HUD_2p_c_rock_frame (256x256) | (0, 0) | (512, 512) | [left, top] | 20 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_BG_p1p1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_BG_p1 (256x128) | (0, 0) | texture size | [left, top] | 16 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_BG_p2p1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_BG_p2 (256x128) | (0, 0) | texture size | [left, top] | 16 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_BG_offp1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_BG_off (256x128) | (0, 0) | texture size | [left, top] | 15 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_needlep1 | sprite | HUD2D_rock_bodyp1 | HUD_rock_needle (16x128) | (132, 145) | (16, 100) | [0.5, 0.75] | 19 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_crystal_p1p1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_crystal_p1 (128x128) | (64, 64) | texture size | [left, top] | 21 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_crystal_p2p1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_crystal_p2 (128x128) | (64, 64) | texture size | [left, top] | 21 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_crystal_offp1 | sprite | HUD2D_rock_bodyp1 | HUD_2p_c_rock_crystal_off (128x128) | (64, 64) | texture size | [left, top] | 20 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_containerp1 | container | HUD_2D_Containerp1 |  | (-500, 480) |  |  | (none) |  |  |  |
| HUD2D_score_bodyp1 | sprite | HUD2D_score_containerp1 | HUD_score_body (256x256) | (0, 0) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_bulb_containerp1 | container | HUD2D_score_containerp1 |  | (0, 0) |  |  | (none) |  |  | rot 90 |
| HUD2D_rock_tube_1p1 | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube (64x128) | (218, -260) | (38.4, 76.8) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_1p1tube | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_fill (64x16) | (218, -220) | (38.4, 9.6) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_1p1full | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_full (64x128) | (218, -260) | (38.4, 76.8) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p1 | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube (64x128) | (191, -260) | (38.4, 76.8) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p1tube | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_fill (64x16) | (191, -220) | (38.4, 9.6) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p1full | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_full (64x128) | (191, -260) | (38.4, 76.8) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p1 | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube (64x128) | (164, -260) | (38.4, 76.8) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p1tube | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_fill (64x16) | (164, -220) | (38.4, 9.6) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p1full | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_full (64x128) | (164, -260) | (38.4, 76.8) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_4p1 | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube (64x128) | (132, -270) | (57.6, 115.2) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (132, -100) |
| HUD2D_rock_tube_4p1tube | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_fill (64x16) | (132, -238) | (57.6, 14.4) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (132, -68) |
| HUD2D_rock_tube_4p1full | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_full (64x128) | (132, -270) | (57.6, 115.2) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (132, -100) |
| HUD2D_rock_tube_5p1 | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube (64x128) | (92, -270) | (57.6, 115.2) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (92, -100) |
| HUD2D_rock_tube_5p1tube | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_fill (64x16) | (92, -238) | (57.6, 14.4) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (92, -68) |
| HUD2D_rock_tube_5p1full | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_full (64x128) | (92, -270) | (57.6, 115.2) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (92, -100) |
| HUD2D_rock_tube_6p1 | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube (64x128) | (52, -270) | (57.6, 115.2) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (52, -100) |
| HUD2D_rock_tube_6p1tube | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_fill (64x16) | (52, -238) | (57.6, 14.4) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (52, -68) |
| HUD2D_rock_tube_6p1full | sprite | HUD2D_bulb_containerp1 | HUD_rock_tube_glow_full (64x128) | (52, -270) | (57.6, 115.2) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (52, -100) |
| HUD2D_score_lights_containerp1 | container | HUD2D_score_containerp1 |  | (0, 0) |  |  | (none) |  |  |  |
| HUD2D_score_light_unlit_1p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_0 (32x32) | (0, 200) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_unlit_2p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_0 (32x32) | (0, 170) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_unlit_3p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_0 (32x32) | (0, 140) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_unlit_4p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_0 (32x32) | (0, 110) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_unlit_5p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_0 (32x32) | (0, 80) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_1p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_1 (32x32) | (0, 200) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_2p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_1 (32x32) | (0, 170) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_3p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_1 (32x32) | (0, 140) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_4p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_1 (32x32) | (0, 110) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_halflit_5p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_1 (32x32) | (0, 80) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_1p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_2 (32x32) | (0, 200) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_2p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_2 (32x32) | (0, 170) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_3p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_2 (32x32) | (0, 140) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_4p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_2 (32x32) | (0, 110) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_light_allwaylit_5p1 | sprite | HUD2D_score_lights_containerp1 | hud_score_light_2 (32x32) | (0, 80) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_1ap1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_1a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_2ap1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_2a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_2bp1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_2b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_3ap1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_3a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_4ap1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_4a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_4bp1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_4b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_6bp1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_6b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_8bp1 | sprite | HUD2D_score_containerp1 | HUD_score_nixie_8b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_note_containerp1 | container | HUD_2D_Containerp1 |  | (-530, 650) |  |  | (none) |  |  |  |
| HUD2D_counter_bodyp1 | sprite | HUD2D_note_containerp1 | HUD_counter_body (256x128) | (0, 0) | texture size | [left, top] | 9 | 1 | [255, 255, 255, 255] |  |
| HUD_counter_drump1 | sprite | HUD2D_note_containerp1 | HUD_counter_drum (256x64) | (4, 40) | texture size | [left, top] | 8 | 1 | [255, 255, 255, 255] |  |
| HUD2D_counter_drum_iconp1 | sprite | HUD2D_note_containerp1 | HUD_counter_drum_icon (64x64) | (44, 40) | texture size | [left, top] | 26 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_flashp1 | sprite | HUD2D_score_containerp1 | HUD_score_flash (128x128) | (128, 128) | texture size | [center, center] | 20 | 0 | [255, 255, 255, 255] |  |
| HUD2D_Score_Textp1 | text num_a9, scale (1.1, 1.1), font_spacing 5 | HUD2D_score_containerp1 |  | (222, 70) |  | [right, right] | 20 |  | [255, 255, 255, 255] |  |
| HUD2D_Note_Streak_Text_1p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (185, 78) |  | [center, center] | 25 |  | [15, 15, 70, 200] |  |
| HUD2D_Note_Streak_Text_2p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (148, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_3p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (111, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_4p1 | text num_a7 '0', no shadow | HUD2D_note_containerp1 |  | (74, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |

Player `p2` (2 players, `p2_faceoff`):

| id | kind | parent | texture (size) | pos | dims | just | z | alpha | rgba | other |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| HUD2D_score_containerp2 | container | HUD_2D_Containerp2 |  | (2800, 480) |  |  | (none) |  |  |  |
| HUD2D_score_bodyp2 | sprite | HUD2D_score_containerp2 | HUD_score_body (256x256) | (0, 0) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_bulb_containerp2 | container | HUD2D_score_containerp2 |  | (0, 0) |  |  | (none) |  |  | rot 270 |
| HUD2D_rock_tube_1p2 | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube (64x128) | (-218, 10) | (38.4, 76.8) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_1p2tube | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_fill (64x16) | (-218, 50) | (38.4, 9.6) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_1p2full | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_full (64x128) | (-218, 10) | (38.4, 76.8) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p2 | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube (64x128) | (-191, 10) | (38.4, 76.8) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p2tube | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_fill (64x16) | (-191, 50) | (38.4, 9.6) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_2p2full | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_full (64x128) | (-191, 10) | (38.4, 76.8) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p2 | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube (64x128) | (-164, 10) | (38.4, 76.8) | [center, center] | 0 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p2tube | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_fill (64x16) | (-164, 50) | (38.4, 9.6) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_3p2full | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_full (64x128) | (-164, 10) | (38.4, 76.8) | [center, center] | 0.2 | 0 | [255, 255, 255, 255] |  |
| HUD2D_rock_tube_4p2 | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube (64x128) | (-132, 0) | (57.6, 115.2) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (-132, 100) |
| HUD2D_rock_tube_4p2tube | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_fill (64x16) | (-132, 32) | (57.6, 14.4) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (132, -68) |
| HUD2D_rock_tube_4p2full | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_full (64x128) | (-132, 0) | (57.6, 115.2) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (132, -100) |
| HUD2D_rock_tube_5p2 | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube (64x128) | (-92, 0) | (57.6, 115.2) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (-92, 100) |
| HUD2D_rock_tube_5p2tube | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_fill (64x16) | (-92, 32) | (57.6, 14.4) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (92, -68) |
| HUD2D_rock_tube_5p2full | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_full (64x128) | (-92, 0) | (57.6, 115.2) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (92, -100) |
| HUD2D_rock_tube_6p2 | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube (64x128) | (-52, 0) | (57.6, 115.2) | [center, center] | 0 | 1 | [255, 255, 255, 255] | starts at (-52, 100) |
| HUD2D_rock_tube_6p2tube | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_fill (64x16) | (-52, 32) | (57.6, 14.4) | [center, bottom] | 0.1 | 1 | [255, 255, 255, 255] | starts at (52, -68) |
| HUD2D_rock_tube_6p2full | sprite | HUD2D_bulb_containerp2 | HUD_rock_tube_glow_full (64x128) | (-52, 0) | (57.6, 115.2) | [center, center] | 0.2 | 1 | [255, 255, 255, 255] | starts at (52, -100) |
| HUD2D_score_lights_containerp2 | container | HUD2D_score_containerp2 |  | (0, 0) |  |  | (none) |  |  | rot 180 |
| HUD2D_score_light_unlit_1p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_0 (32x32) | (-268, -232) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_unlit_2p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_0 (32x32) | (-268, -202) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_unlit_3p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_0 (32x32) | (-268, -172) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_unlit_4p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_0 (32x32) | (-268, -142) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_unlit_5p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_0 (32x32) | (-268, -112) | texture size | [left, top] | 5 | 1 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_halflit_1p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_1 (32x32) | (-268, -232) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_halflit_2p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_1 (32x32) | (-268, -202) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_halflit_3p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_1 (32x32) | (-268, -172) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_halflit_4p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_1 (32x32) | (-268, -142) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_halflit_5p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_1 (32x32) | (-268, -112) | texture size | [left, top] | 5.1 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_allwaylit_1p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_2 (32x32) | (-268, -232) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_allwaylit_2p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_2 (32x32) | (-268, -202) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_allwaylit_3p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_2 (32x32) | (-268, -172) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_allwaylit_4p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_2 (32x32) | (-268, -142) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_light_allwaylit_5p2 | sprite | HUD2D_score_lights_containerp2 | hud_score_light_2 (32x32) | (-268, -112) | texture size | [left, top] | 5.2 | 0 | [255, 255, 255, 255] | flip_h |
| HUD2D_score_nixie_1ap2 | sprite | HUD2D_score_containerp2 | HUD_score_nixie_1a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_2ap2 | sprite | HUD2D_score_containerp2 | HUD_score_nixie_2a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_2bp2 | sprite | HUD2D_score_containerp2 | HUD_score_nixie_2b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_3ap2 | sprite | HUD2D_score_containerp2 | HUD_score_nixie_3a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_4ap2 | sprite | HUD2D_score_containerp2 | HUD_score_nixie_4a (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_4bp2 | sprite | HUD2D_score_containerp2 | HUD_score_nixie_4b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_6bp2 | sprite | HUD2D_score_containerp2 | HUD_score_nixie_6b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_score_nixie_8bp2 | sprite | HUD2D_score_containerp2 | HUD_score_nixie_8b (128x128) | (70, 90) | texture size | [left, top] | 4 | 0 | [255, 255, 255, 255] |  |
| HUD2D_note_containerp2 | container | HUD_2D_Containerp2 |  | (2830, 650) |  |  | (none) |  |  |  |
| HUD2D_counter_bodyp2 | sprite | HUD2D_note_containerp2 | HUD_counter_body (256x128) | (0, 0) | texture size | [left, top] | 9 | 1 | [255, 255, 255, 255] |  |
| HUD_counter_drump2 | sprite | HUD2D_note_containerp2 | HUD_counter_drum (256x64) | (4, 40) | texture size | [left, top] | 8 | 1 | [255, 255, 255, 255] |  |
| HUD2D_counter_drum_iconp2 | sprite | HUD2D_note_containerp2 | HUD_counter_drum_icon (64x64) | (44, 40) | texture size | [left, top] | 26 | 1 | [255, 255, 255, 255] |  |
| HUD2D_score_flashp2 | sprite | HUD2D_score_containerp2 | HUD_score_flash (128x128) | (128, 128) | texture size | [center, center] | 20 | 0 | [255, 255, 255, 255] |  |
| HUD2D_Score_Textp2 | text num_a9, scale (1.1, 1.1), font_spacing 5 | HUD2D_score_containerp2 |  | (222, 70) |  | [right, right] | 20 |  | [255, 255, 255, 255] |  |
| HUD2D_Note_Streak_Text_1p2 | text num_a7 '0', no shadow | HUD2D_note_containerp2 |  | (185, 78) |  | [center, center] | 25 |  | [15, 15, 70, 200] |  |
| HUD2D_Note_Streak_Text_2p2 | text num_a7 '0', no shadow | HUD2D_note_containerp2 |  | (148, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_3p2 | text num_a7 '0', no shadow | HUD2D_note_containerp2 |  | (111, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |
| HUD2D_Note_Streak_Text_4p2 | text num_a7 '0', no shadow | HUD2D_note_containerp2 |  | (74, 78) |  | [center, center] | 25 |  | [230, 230, 230, 200] |  |

#### `battle_hud_2d_elements`

Struct values: offscreen_rock_pos_p1 (-220, 100); offscreen_rock_pos_p2 (1680, 100); rock_pos_p1 (280, 100); card_1_off_p1 (26, 114); card_2_off_p1 (-44, 11); card_3_off_p1 (-53, 37); card_default_2_p1 (72, 196); card_default_3_p1 (60, 234); rock_pos_p2 (1180, 100); card_1_off_p2 (-200, 114); card_2_off_p2 (44, 11); card_3_off_p2 (53, 37); card_default_2_p2 (184, 196); card_default_3_p2 (200, 234); scale 0.75; z 0; buttons_p2_offset (510, 0); string_offset (100, 0); green_button_pos (185, 620); lefty_green_button_pos (585, 620); attack_ready_text_pos_p1 (347, 224); attack_ready_text_pos_p2 (941, 224); whammy_bottom_bar_pos_p1 (640, 643); whammy_bottom_bar_pos_p2 (635, 643); offscreen_gamertag_pos (0, -400); final_gamertag_pos (0, 0)

Player `p1` (2 players, `p2_battle`):

| id | kind | parent | texture (size) | pos | dims | just | z | alpha | rgba | other |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| HUD2D_rock_containerp1 | container | HUD_2D_Containerp1 |  | (-220, 100) |  |  | (none) |  |  |  |
| HUD2D_rock_bodyp1 | sprite | HUD2D_rock_containerp1 | HUD_2p_battle_frame (256x256) | (0, 10) | texture size | [left, top] | 20 | 1 | [255, 255, 255, 255] | flip_v |
| hud2d_rock_bg_greenp1 | sprite | HUD2D_rock_containerp1 | HUD_rock_BG_green (256x256) | (0, 0) | texture size | [left, top] | 16 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_bg_redp1 | sprite | HUD2D_rock_containerp1 | HUD_rock_BG_red (256x256) | (0, 0) | texture size | [left, top] | 14 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_bg_yellowp1 | sprite | HUD2D_rock_containerp1 | HUD_rock_BG_yellow (256x256) | (0, 0) | texture size | [left, top] | 15 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_lights_allp1 | sprite | HUD2D_rock_containerp1 | HUD_rock_lights_all (256x128) | (0, 0) | texture size | [left, top] | 17 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_greenp1 | sprite | HUD2D_rock_containerp1 | HUD_rock_lights_green (128x128) | (128, 0) | texture size | [left, top] | 18 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_redp1 | sprite | HUD2D_rock_containerp1 | HUD_rock_lights_red (128x128) | (0, 0) | texture size | [left, top] | 18 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_yellowp1 | sprite | HUD2D_rock_containerp1 | HUD_rock_lights_yellow (128x128) | (128, 0) | texture size | [center, top] | 18 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_needlep1 | sprite | HUD2D_rock_containerp1 | HUD_rock_needle (16x128) | (132, 165) | texture size | [0.5, 0.8] | 18.5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_battle_default_icon2_1p1 | sprite | HUD2D_rock_containerp1 | icon_attack_default2 (64x64) | (90, 150) | (74, 74) | [left, top] | 18.9 | 1 | [255, 255, 255, 255] |  |
| HUD2D_battle_default_icon2_2p1 | sprite | HUD2D_rock_containerp1 | icon_attack_default2 (64x64) | (72, 196) | (48, 48) | [center, center] | 18.9 | 1 | [255, 255, 255, 255] |  |
| HUD2D_battle_default_icon2_3p1 | sprite | HUD2D_rock_containerp1 | icon_attack_default2 (64x64) | (60, 234) | (28, 28) | [center, center] | 18.9 | 1 | [255, 255, 255, 255] |  |

Player `p2` (2 players, `p2_battle`):

| id | kind | parent | texture (size) | pos | dims | just | z | alpha | rgba | other |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| HUD2D_rock_containerp2 | container | HUD_2D_Containerp2 |  | (1680, 100) |  |  | (none) |  |  |  |
| HUD2D_rock_bodyp2 | sprite | HUD2D_rock_containerp2 | HUD_2p_battle_frame (256x256) | (0, 10) | texture size | [left, top] | 20 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_bg_greenp2 | sprite | HUD2D_rock_containerp2 | HUD_rock_BG_green (256x256) | (0, 0) | texture size | [left, top] | 16 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_bg_redp2 | sprite | HUD2D_rock_containerp2 | HUD_rock_BG_red (256x256) | (0, 0) | texture size | [left, top] | 14 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_bg_yellowp2 | sprite | HUD2D_rock_containerp2 | HUD_rock_BG_yellow (256x256) | (0, 0) | texture size | [left, top] | 15 | 1 | [255, 255, 255, 255] |  |
| HUD2D_rock_lights_allp2 | sprite | HUD2D_rock_containerp2 | HUD_rock_lights_all (256x128) | (0, 0) | texture size | [left, top] | 17 | 1 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_greenp2 | sprite | HUD2D_rock_containerp2 | HUD_rock_lights_green (128x128) | (128, 0) | texture size | [left, top] | 18 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_redp2 | sprite | HUD2D_rock_containerp2 | HUD_rock_lights_red (128x128) | (0, 0) | texture size | [left, top] | 18 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_lights_yellowp2 | sprite | HUD2D_rock_containerp2 | HUD_rock_lights_yellow (128x128) | (128, 0) | texture size | [center, top] | 18 | 0 | [255, 255, 255, 255] |  |
| hud2d_rock_needlep2 | sprite | HUD2D_rock_containerp2 | HUD_rock_needle (16x128) | (132, 165) | texture size | [0.5, 0.8] | 18.5 | 1 | [255, 255, 255, 255] |  |
| HUD2D_battle_default_icon2_1p2 | sprite | HUD2D_rock_containerp2 | icon_attack_default2 (64x64) | (90, 150) | (74, 74) | [left, top] | 18.9 | 1 | [255, 255, 255, 255] |  |
| HUD2D_battle_default_icon2_2p2 | sprite | HUD2D_rock_containerp2 | icon_attack_default2 (64x64) | (184, 196) | (48, 48) | [center, center] | 18.9 | 1 | [255, 255, 255, 255] |  |
| HUD2D_battle_default_icon2_3p2 | sprite | HUD2D_rock_containerp2 | icon_attack_default2 (64x64) | (200, 234) | (28, 28) | [center, center] | 18.9 | 1 | [255, 255, 255, 255] |  |

### 5.4 HUD entry move (song start)

`move_hud_to_default` with time T s (T = `hud_move_time` / 1000, 0.2 s
for the normal and fast intros; 0.5 s from training lesson 1.6): every
frame, d = (song time - song time at the start) / (T x 1000), at most 1;
the rock container is placed at (1 - d) x start + d x final and the score
container likewise. Start / final positions:

| Mode | Rock: start -> final | Score: start -> final |
| --- | --- | --- |
| 1 player | `offscreen_rock_pos` -> `rock_pos` | `offscreen_score_pos` -> `score_pos` |
| `p2_coop`, `p2_quickplay` | `offscreen_rock_pos` -> `rock_pos` | `offscreen_score_pos` -> `score_pos` |
| `p2_faceoff`, `p2_pro_faceoff` | `offscreen_rock_pos` -> `rock_pos` | `offscreen_score_pos_p1` -> `score_pos_p1` (player 2: `_p2`) |
| `p2_battle` | `offscreen_rock_pos_p1` -> `rock_pos_p1` (player 2: `_p2`) | none |

When d reaches 1, a bounce of three morphs (the values are offsets
o and rotations r applied to the final positions: rock at final - o (+ a
drop (0, y) in face-off), score at final + o; player 2's rock at final +
o): o = (50, 0), r = -5 over 0.1 s (face-off drop (0, 50)); then o =
(-25, 0), r = 5 over 0.125 s (drop (0, -25)); then o = 0, r = 0 over 0.1
s. Not with the performance-mode cheat; the rock container is not moved
in training or in the end credits; player 2's containers not when
`devil_finish` is set.

### 5.5 HUD animations

All times in seconds. "Morph" = 1.3.

- Star power deploy (`hud_activated_star_power`, time 0.2): one frame
  later the bulb pulsing stops; `HUD2D_score_flash<p>` morphs to alpha 1,
  scale 5 over 0.2, then to alpha 0, scale 1 over 0.1; then the score
  nixie digits are updated.
- Star power ready (`rock_meter_star_power_on`, player 1's status in
  `p2_quickplay`): the meter shakes (below), the bulbs and glow pulse
  (below), and for tubes 1-6: each tube that has a final position morphs
  there over 0.4 (tube, its `tube` and `full` children; 0.2 wait after
  each such tube), and the `tube` / `full` children switch to the entry's
  `star_texture`.
- Shake (`rock_back_and_forth_star_meter`, step 0.15): 1 player, co-op,
  `p2_quickplay`: the rock container; face-off: the score container. Up
  and down (rock): to pos - (0, 50), scale 1.5, rot 10 (ease_in); to pos +
  (0, 75), scale 0.5, rot -15 (ease_in); back to pos, scale 1, rot 0
  (default motion). Face-off: the same with x offsets -50 / +75 and the
  last step ease_out.
- Bulb pulse (`pulsate_star_power_bulb`, each tube, repeating): time t =
  0.1 (weight 1) or 0.5 (weight 2) from a random choice (1.3 of
  `formats.md` 5.1: draw rule `UNKNOWN`); `tube` and `full` to alpha 0.3
  over t (ease_in), wait t; new t; back to their stored alpha over t
  (ease_out), wait t.
- Big glow (`pulsate_big_glow`, repeating): `HUD2D_rock_glow<p>` to alpha
  0, rgba (95, 205, 255, 255) over 1 (ease_in), then alpha 1, rgba (255,
  255, 255, 255) over 1 (ease_out).
- Star power end (`rock_meter_star_power_off`, not in battle): tubes 6
  down to 1: a tube with a final position morphs to final x 1.1 over 0.1,
  wait 0.1, to its start position over 0.4, wait 0.1; its `tube` / `full`
  children get their normal textures back and jump to the start position.
- Red warning (`hud_flash_red_bg_p1` / `_p2`, step 0.2): repeats until
  stopped (stopping sets rgba (225, 225, 225, 255) at once). Player 1 in
  `p2_coop` / `p2_quickplay`: `hud2d_rock_lights_redp1` with step 0.15:
  rgba to (0, 0, 0, 255) over a step, wait a step, to (225, 225, 225,
  255) over a step, wait a step. Otherwise (`hud2d_rock_bg_red<p>`): black
  over a step, wait, white, wait, black, wait, white, then a wait of 2.5
  steps.
- Note streak counter in / out (`hud_move_note_scorebar`, time 0.5; not
  in battle, boss battle, end credits, for co-op player 2, with the
  performance cheat, or when the struct has no streak bar offset): in:
  to `counter_pos` - m over 0.5 (ease_out), wait 0.5, to `counter_pos`
  over 0.1667 (ease_in), then e relative over 0.1 (ease_out) and -e over
  0.1 (ease_in). Out (1 player, co-op, `p2_quickplay`): to
  `counter_pos` - m over 0.25 (ease_out), to `counter_pos` + m over 0.25
  (ease_in), wait 0.5, to `counter_pos` + the streak bar offset over 0.5.
  m = (0, 60), e = (0, 10) with 1 player / co-op; with 2 players (not
  co-op) the `_p1` / `_p2` positions, m = (60, 0) / (-60, 0), e = (10, 0)
  / (-10, 0).
- Note streak message (`hud_show_note_streak_combo`): waits while the
  player's "star power ready" message shows; text "<n> Note Streak!",
  font `text_a6`, rgba (223, 223, 223, 255), centre top, z 50, shadow
  (2, 2) black, starts at scale 3 x b and alpha 0. Position and b: 1
  player (640, 211), b 1; `p2_quickplay` (640, 170), b 1; otherwise player
  1 (415, 170), player 2 (865, 170), b 0.8, wobble s 0.35 (s 0.8 for the
  b 1 cases). Morphs: scale b, alpha 1 over 0.2 (ease_in); the glow burst
  starts; then scale b + s, rgba (245, 255, 160, 255), rot 3 over 0.4
  (ease_out); b, (245, 255, 120, 255), rot 2 over 0.4 (ease_in); b +
  s / 1.5, rot -2, 0.3 (ease_out); b, rot -1, 0.3 (ease_in); b + s / 2,
  rot 2, 0.2; b, rot 1, 0.2; b + s / 2.5, rot -1, 0.1; b, rot 1, 0.1
  (alternating colours as above, ease_out / ease_in); rot 0 (motion
  `gentle`); then up 230 px and scale 0.8 b over 0.35 (ease_in); removed.
- Lightning and glow burst behind messages (`hud_lightning_alert`,
  `hud_glowburst_alert`) and every other HUD script: values in
  `screens-elements.md` under `guitar_hud_2d.qb`, `guitar_hud.qb`,
  `guitar_hud_2d_battle.qb`, `guitar_hud_2d_faceoff.qb`,
  `guitar_battle_hud_icons.qb`.

How the rock needle, the rock meter lights and the score lights /
nixie digits follow the game values (rock meter, multiplier, score) is
engine work driven by the struct's elements (needle `hud2d_rock_needle`,
lights `hud2d_rock_lights_*`, `HUD2D_score_light_*`, `HUD2D_score_nixie_*`):
`UNKNOWN` here (request L-U3).

## 6. Open items and requests

- **L-U1** Morph curves: answered from the binary (1.3).
- **L-U2** Captures: the 1-player set is taken (3.2). Still open: venue
  select, song ended, credits, the 2-player menus, and the HUD in
  co-op, face-off and battle. These need a second controller; one
  virtual pad works in the emulator, a second one connected but its
  input did not reach the game.
- **L-U3** HUD value display: with the 1-player HUD, at rock meter
  values 0.25, 0.5, 0.6666, 1.0, 1.3333, 1.75, 2.0 and multipliers 1-4
  (and 2-8 in star power), capture the needle angle, which meter light
  shows, the score lights and the nixie digits.
- Still `UNKNOWN`: the `font_spacing` unit, what a text with the
  `dialog` / `small` names draws (1.4), relative morphs, and the order
  of two elements with equal drawn z.
- Co-op player 1 container start positions (5.3: the co-op struct has no
  `_p1` names): `UNKNOWN`; the entry move (5.4) overwrites them on the
  first frame.

## 7. UI physics ("You Rock!" explosion)

`create_exploding_text` (`ui_exploding_text.qb`) builds the text as one
`physicselement` per character and, the first time, 100
(`num_exploding_particles`) particle `physicselement`s; `do_text_slam`
zooms the text in and then (with `explode` = 1) starts the explosion.
All values below are from the executable and the disc data.

### 7.1 A physics element

Data it takes (at creation or through `SetScreenElementProps`): `mass`,
`elasticity`, `center` (x, y), `radius`, `initial_force` (x, y),
`linear_momentum` (x, y), `linear_velocity` (x, y), and the flags
`apply_gravity`, `apply_drag`, `check_screen_collision`. Its state:
position (its `pos`, in its parent's space), momentum p, velocity v,
force sum F (all (x, y) float32), mass m, inverse mass 1 / m, elasticity
e, and a step limit of 0.02 s.

- `mass` m: sets m and 1 / m; m = 0 is stored as -1 (and 1 / m = -1).
  An element moves only while m > 0.
- `initial_force` f: added to F when the element is created (so it acts
  like one `applyforce` f, 7.2).
- `linear_momentum`, `linear_velocity`: set p, v.
- The flags turn on gravity, drag and the automatic screen collision.

### 7.2 One update (each frame the element is updated)

In this order:

1. If `check_screen_collision` is on: collision test and response (7.3)
   against the box (0, 0)-(1279, 719).
2. If `apply_gravity` is on: F.y = F.y + m x `g_gravity` (1000.0; y grows
   downwards, so gravity pulls down). `g_gravity` is read every update.
3. If `apply_drag` is on: F = F + `g_drag_force` x v (`g_drag_force` =
   -20.0, read every update; v is the velocity from the last step).
4. Step, only when m > 0: dt = the frame's delta time (`boot.md` 4.6,
   after the slow-motion factor), but at most 0.02 s. p = p + F x dt;
   v = p x (1 / m); position = position + v x dt (explicit Euler, one step
   per update, float32). Then F is set to v (not to 0: the velocity
   just computed becomes the force sum the next update starts from, and
   gravity, drag and any `applyforce` add to it).

`applyforce force = f`: F = F + f at once; it changes the momentum by
f x dt in the next step (a force over one step, not an impulse).
`clearphysicsdata`: p = 0, v = 0; the value F gets: `UNKNOWN`.

### 7.3 Collision with a box (`circleaabbcollisioncheck tl br`)

Circle centre c = position + `center`; radius r = `radius`. Box corners
a0 = (tl.x, tl.y), a1 = (br.x, tl.y), a2 = (br.x, br.y), a3 = (tl.x,
br.y); edges 1-4 are a0-a1 (top), a1-a2 (right), a2-a3 (bottom), a3-a0
(left), tested in that order:

- For edge k from a to b: t = ((c - a) . (b - a)) / |b - a|^2; q = a +
  t (b - a); d = |c - q|. The edge is hit when -0.000001 <= t <= 1.000001
  and d + 0.000001 <= r. Only the first hit edge is used; no hit: result
  0, nothing changes.
- On a hit: n = (c - q) / d (points from the edge to the centre);
  position = position + n x (r - d) (the circle is pushed out to touch
  the edge).
- Response (the wall has no mass and elasticity 1.0): u = -(v . n). If
  u < 0 (moving away) nothing more. Else J = (1 + (e + 1.0) x 0.5) x m x
  u, and (when m > 0) p = p + J n. The new velocity along n follows on the
  next step's v = p / m; the effective restitution is (e + 1) / 2 (0.65
  for the letters, e 0.3; 0.875 for the particles, e 0.75).
- Result returned to the script as `collision`: the edge number 1-4, or 0.

The explosion does not set `check_screen_collision`: the script
`check_screen_collisions` (run on each element) calls
`circleaabbcollisioncheck` once per frame (`Wait 1 gameframe`, script
time) with tl = (`left`, `top` + top_offset), br = (`right`, `bottom` +
bottom_offset) from `ui_physics_struct`. `check_screen_for_physics`
sets that box from the display settings: widescreen (0, 0)-(1280, 720),
otherwise (184, 36)-(1096, 684). Offsets: letters top -100, bottom
+300; particles top -100, bottom +200 (so they fall out of the bottom of
the screen). Whether the script check runs before or after the elements'
update in a frame: `UNKNOWN` (`boot.md` 4.5 does not place the screen
element update).

### 7.4 The explosion's data

- Letters (`split_text_into_physics_array_elements`): font
  `text_a10_large`, rgba (250, 240, 220, 255), z 95, plus two copies
  behind (z 94 rgba (184, 134, 11, 255) scale x (1.15, 1.1); z 93 black
  scale x (1.3, 1.2)); `center` (640, 290), `radius` 85.5, `elasticity`
  0.3, mass = character width x 2 when the width is over 50, else 100;
  container `you_rock_physics` at `g_ui_exploding_text_top_pos` (640,
  240) (bottom placement: (640, 380) and the y rule in
  `screens-elements.md`); pitch and fit scale (0.625 to 1.6) from the
  text width (fit box 640 x 120).
- Explosion of the letters (`do_exploding_text_physics`): gravity and
  drag on; F0 direction = normalised (position + container position -
  (640, 680) + (x, 0)) with x = `random_range (-300, 300)`; `applyforce`
  F0 x 5,000,000; rotation morph to +-720 x `random_range (0.5, 2.0)`
  degrees (sign: + when F0.x >= 0) over `GetRandomValue 3..7` s,
  ease_out.
- Particles (`create_exploding_particles`): at (x, y) with x =
  `GetRandomValue 280..980`, y = `GetRandomValue 200..400`; `mass` 125,
  `center` (2, 2), `radius` 2.83, `elasticity` 0.75, alpha 0; a 5 x 5
  `particle_red_32` sprite, additive, z 30, colour by a random choice of
  weight 1 each among (255, 255, 255), (200, 100, 100), (255, 215, 100),
  (255, 250, 200), (255, 165, 75) (alpha 255).
- Explosion of the particles (`do_exploding_text_particle_physics`):
  alpha to 1 over 0.5 s, scale x 3 over 1.0 s, gravity on (no drag);
  `applyforce` normalised(position - (640, 680)) x 7,000,000; after 1 s,
  each fades to alpha 0 over `GetRandomValue 0.1..3.0` s.
- With the explosion: a white full-screen sprite (z 1000) fading out over
  0.1 s, the `You_Rock_Explosion` sound and a 2D spark system
  (`do_extra_exploding_particles`, values in `screens-elements.md`).
- The random draws are generator A (`stage.md` 2.2), in script order.
