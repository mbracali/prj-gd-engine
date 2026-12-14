# gd06 screen elements, generated (Guitar Hero: Aerosmith, Xbox 360)

Companion of `screens.md` (section 3). For every script of the disc's
`qb.pak` that builds or animates screen elements (debug and viewer
scripts left out), in file order: each element created (`element` =
`CreateScreenElement`, `sprite` = `displaySprite`, `text` =
`displayText`, `menu` = `new_menu`, `backdrop` = `create_menu_backdrop`)
and each change (`DoScreenElementMorph`, `DoMorph`, `SetScreenElementProps`,
`RunScriptOnScreenElement`) with the values the data gives. Numbers are
the data's float32 values in shortest form. A value the script computes
from data is shown as the computed number; a value depending on the
running game is shown as its data expression, with `name (= value)` for
each named part whose value is known and `<name>` for an argument of the
script. Text is shown in double quotes. Generated from the disc data;
every row is a data value, none is a measurement.

### buttonscripts.qb


#### `userselecttriangle`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id center_tri; Text Text (= "ScreenShot Unpaused") |

#### `show_analog_options`

| Call | Values |
| --- | --- |
| element | Type containerelement; id viewer_options_anchor; parent root_window; pos (0, 0); z_priority 6000 |
| element | Type SpriteElement; id viewer_options_bg; parent viewer_options_anchor; pos (0, 20); dims (1280, 160); just [left, top]; rgba [0, 0, 0, 255]; alpha 0.3 |
| element | Type containerelement; id left_anchor; parent viewer_options_anchor; pos (256, 96); scale 1; just [left, top] |
| element | Type TextElement; id analog_l_l; parent left_anchor; font text_a1; Text <all_text>; pos (0, 0); scale 0.8; just [right, center]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_l_r; parent left_anchor; font text_a1; Text <alr_text>; pos (0, 0); scale 0.8; just [left, center]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_l_t_button; parent left_anchor; font text_a1; Text '\\b7'; pos (0, 0); scale 0.8; just [center, bottom]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_l_t; parent left_anchor; font text_a1; Text <alu_text>; pos (0, -28); scale 0.8; just [center, bottom]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_l_b_button; parent left_anchor; font text_a1; Text '\\b4'; pos (0, 0); scale 0.8; just [center, top]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_l_b; parent left_anchor; font text_a1; Text <ald_text>; pos (0, 32); scale 0.8; just [center, top]; rgba [100, 100, 100, 255] |
| element | Type containerelement; id right_anchor; parent viewer_options_anchor; pos (1024, 96); scale 1; just [left, top] |
| element | Type TextElement; id analog_r_l; parent right_anchor; font text_a1; Text <arl_text>; pos (0, 0); scale 0.8; just [right, center]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_r_r; parent right_anchor; font text_a1; Text <arr_text>; pos (0, 0); scale 0.8; just [left, center]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_r_t_button; parent right_anchor; font text_a1; Text '\\b7'; pos (0, 0); scale 0.8; just [center, bottom]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_r_t; parent right_anchor; font text_a1; Text <aru_text>; pos (0, -28); scale 0.8; just [center, bottom]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_r_b_button; parent right_anchor; font text_a1; Text '\\b4'; pos (0, 0); scale 0.8; just [center, top]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id analog_r_b; parent right_anchor; font text_a1; Text <ard_text>; pos (0, 32); scale 0.8; just [center, top]; rgba [100, 100, 100, 255] |
| element | Type containerelement; id center_anchor; parent viewer_options_anchor; pos (640, 96); scale 1; just [left, top] |
| element | Type TextElement; id center_square; parent center_anchor; font text_a1; Text 'Screen\\b1'; pos (-16, 0); scale 0.8; just [right, center]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id center_circle; parent center_anchor; font text_a1; Text '\\b2Drop'; pos (16, 0); scale 0.8; just [left, center]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id center_tri_button; parent center_anchor; font text_a1; Text '\\b0'; pos (0, 0); scale 0.8; just [center, bottom]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id center_tri; parent center_anchor; font text_a1; Text Text (= "ScreenShot Paused"); pos (0, -16); scale 0.8; just [center, bottom]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id center_x_button; parent center_anchor; font text_a1; Text '\\b3'; pos (0, 0); scale 0.8; just [center, top]; rgba [100, 100, 100, 255] |
| element | Type TextElement; id center_x; parent center_anchor; font text_a1; Text 'Viewer'; pos (0, 32); scale 0.8; just [center, top]; rgba [100, 100, 100, 255] |

#### `ToggleViewMode`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id hud_destroygroup_windowp1; alpha 0 |
| DoScreenElementMorph | id hud_destroygroup_windowp1; alpha 1 |

#### `wireframe_style`

| Call | Values |
| --- | --- |
| DoMorph | scale (1, 1); time 0 |
| DoMorph | scale (1, 1); time 3 |
| DoMorph | alpha 0; time 1 |

### camera.qb


#### `fake_letterboxing_elements`

| Call | Values |
| --- | --- |
| element | Type containerelement; id letterbox_anchor; parent root_window; just [center, center]; internal_just [left, top]; z_priority 999 |
| element | Type SpriteElement; parent letterbox_anchor; texture white2; pos (0, -20); scale (100, 9.5); just [left, top]; rgba [0, 0, 0, 128]; z_priority 15 |
| element | Type SpriteElement; parent letterbox_anchor; texture white2; pos (0, 392); scale (100, 12); just [left, top]; rgba [0, 0, 0, 128]; z_priority 15 |

### controller_pulling.qb


#### `controller_reconnected`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id dialog_box_anchor; alpha 1 |

### dialogbox.qb


#### `create_snazzy_dialog_box`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <anchor_id>; parent root_window; pos <pos>; dims (640, 480); just [center, center]; z_priority <z_priority>; priority <priority>; exclusive_device <exclusive_device> |
| element | Type containerelement; id <container_id>; parent <anchor_id>; pos <pos>; dims (640, 480); just [center, center]; z_priority <z_priority>; priority <priority> |
| element | Type containerelement; parent <anchor_id>; pos (320, 240); dims (640, 480); just [center, center]; z_priority <z_priority> |
| element | Type vmenu; id <vmenu_id>; parent <container_id>; pos pos (= <forced_pos>); scale <scale>; just [center, top]; internal_just [center, top]; z_priority <z_priority>; padding_scale 0.8; exclusive_device <exclusive_device> |
| element | Type TextElement; parent <vmenu_id>; font <title_font>; Text <Title>; scale <title_scale>; just [center, top]; rgba <title_rgba>; z_priority z_priority (= z_priority (= z_priority (= z_priority (= <z_priority>)))) not_focusable; local_id dbox_title; padding_scale 0.55 |
| element | Type SpriteElement; parent { <vmenu_id> child = dbox_title }; texture dialog_frame; pos (85, -20); scale (2.125, 1); just [center, top]; rgba [0, 10, 20, 255]; z_priority ( z_priority (= z_priority (= z_priority (= z_priority (= <z_priority>)))) -1 ); flip_v |
| element | Type SpriteElement; parent { <vmenu_id> child = dbox_title }; texture dialog_middle; pos (85, 10); scale (2.125, 1.5); just [center, top]; rgba [0, 10, 20, 255]; z_priority ( z_priority (= z_priority (= z_priority (= z_priority (= <z_priority>)))) -1 ); flip_v |
| element | Type SpriteElement; parent { <vmenu_id> child = dbox_title }; texture dialog_frame_b; pos (85, 30); scale (2.125, 1); just [center, top]; rgba [0, 10, 20, 255]; z_priority ( z_priority (= z_priority (= z_priority (= z_priority (= <z_priority>)))) -1 ); flip_v |
| element | Type SpriteElement; parent { <vmenu_id> child = dbox_title }; texture menu_selection_white_02; pos (85, 50); scale (1.5, 1); just [center, top]; rgba [5, 15, 25, 70]; z_priority ( z_priority (= z_priority (= z_priority (= z_priority (= <z_priority>)))) -1 ) |
| element | Type SpriteElement; parent { <vmenu_id> child = dbox_title }; texture dialog_frame_b; pos (85, 103); scale (2.125, 0.25); just [center, top]; rgba [5, 15, 25, 100]; z_priority ( z_priority (= z_priority (= z_priority (= z_priority (= <z_priority>)))) -1 ) |
| element | Type textblockelement; parent <vmenu_id>; font <text_font>; Text <Text>; dims <text_dims>; scale <text_scale>; just [center, top]; rgba <text_rgba>; line_spacing <line_spacing> allow_expansion not_focusable; padding_scale 0.65000004 |
| element | Type containerelement; parent <vmenu_id>; dims ( <text_dims> + (50, 40) ); not_focusable |
| element | Type containerelement; parent <vmenu_id>; dims (0, 88); just [center, center] |
| element | Type SpriteElement; parent <id>; texture <logo>; scale (1.96, 1.82); just [center, top]; rgba [100, 100, 100, 255] |
| SetScreenElementProps | id <vmenu_id>; replace_handlers |
| SetScreenElementProps | id <vmenu_id> |
| element | Type SpriteElement; parent <vmenu_id>; texture <sub_logo>; scale (1.25, 1); just [center, center]; rgba [128, 128, 128, 88]; not_focusable |
| SetScreenElementProps | id <vmenu_id>; pos centered_pos (= ( (320, 0) + ( (0, 1) * ( 480 - <height> ) / 2 ) + <pos_tweak> )) |
| element | Type SpriteElement; parent <anchor_id>; texture dialog_frame; pos centered_pos (= <forced_pos>); scale (1.2, 1); just [center, bottom]; rgba bg_rgba (= [20, 30, 40, 80]); z_priority 38 |
| element | Type SpriteElement; parent <anchor_id>; texture dialog_middle; pos ( centered_pos (= <forced_pos>) - (0, 16) ); scale ( ( (1, 0) * bg_x_scale (= 1.2) ) + (0, 1) * ( <height> / 16 ) ); just [center, top]; rgba bg_rgba (= [20, 30, 40, 80]); z_priority 38 |
| element | Type SpriteElement; parent <anchor_id>; texture dialog_frame_b; pos ( centered_pos (= <forced_pos>) + (0, 1) * ( <height> ) + (0, 15) ); scale (1.2, 1); just [center, bottom]; rgba bg_rgba (= [20, 30, 40, 80]); z_priority 38 |
| RunScriptOnScreenElement | delay_input_time <delay_input_time> |
| RunScriptOnScreenElement | id <anchor_id> <style>; params <...> |
| RunScriptOnScreenElement | id <container_id> animate_dialog_box_in; params <...> |
| RunScriptOnScreenElement | id <anchor_id> animate_dialog_box_in; params <...> |

#### `special_dialog_style`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id left_star; parent dialog_box_container; texture PA_goals; pos ( <screenelementpos> + (40, 12) ); scale 1.8; rgba [128, 128, 128, 128]; flip_v |
| element | Type SpriteElement; id right_star; parent dialog_box_container; texture PA_goals; pos ( (1, 0) * <width> + <screenelementpos> + (-30, 12) ); scale 1.8; rgba [100, 100, 100, 255]; rot_angle -10; flip_v |
| element | Type SpriteElement; id flash3; parent dialog_box_container; texture spec_B_M; pos ( (1, 0) * <width> + <screenelementpos> + (-275, 130) ); scale (7.3, 6); rgba [126, 2, 84, 58]; z_priority 11; flip_v |
| element | Type SpriteElement; id topline; parent dialog_box_container; texture white2; pos ( (1, 0) * <width> + <screenelementpos> + (-275, 22) ); scale (60, 0.2); rgba [13, 121, 4, 128]; z_priority 11; flip_v |
| element | Type SpriteElement; id topline2; parent dialog_box_container; texture white2; pos ( (1, 0) * <width> + <screenelementpos> + (-275, -5) ); scale (60, 0.2); rgba [13, 121, 4, 128]; z_priority 11; flip_v |
| RunScriptOnScreenElement | id left_star spin_star; params { dir = cw } |
| RunScriptOnScreenElement | id right_star spin_star; params { dir = ccw } |
| RunScriptOnScreenElement | id dialog_box_container animate_special_dialog_box_in; params <...> |

#### `animate_special_dialog_box_in`

| Call | Values |
| --- | --- |
| DoMorph | pos (1000, 260); scale 0; alpha 0; rot_angle -220; time 0 |
| DoMorph | pos (320, 260); scale 1; alpha 1; rot_angle 0; time 0.3 |

#### `burst_star`

| Call | Values |
| --- | --- |
| DoMorph | scale 0; alpha 0; time 0 |
| DoMorph | scale (7.5, 3.8); alpha 0.6; time 0.4 |

#### `pulse_dialog_title`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; scale (1.8, 2); rgba [13, 121, 4, 128]; time 0.2 |
| DoScreenElementMorph | id <id>; scale (1.5, 1.5); rgba [13, 121, 4, 128]; time 0.2 |

#### `theme_dialog_background`

| Call | Values |
| --- | --- |
| element | Type vmenu; id dialog_box_bg_vmenu; parent <parent>; font text_a1; pos <pos>; just [left, top]; internal_just [center, center]; padding_scale 1; internal_scale 1 |

#### `build_theme_dialog_top`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent <parent>; dims (0, 32) |
| element | Type SpriteElement; parent anchor_id (= <id>); texture snaz_T_M; pos (0, 0); scale ( (1, 0) * <width> + (0, 1) * <height> ); just [center, top]; rgba <dialog_bg_rgba>; z_priority <z_priority> |
| element | Type SpriteElement; parent anchor_id (= <id>); texture snaz_T_L; pos left_pos (= ( (-0.5, 0) * <width> )); scale ( (1, 0) + (0, 1) * top_height (= <height>) ); just [right, top]; rgba <dialog_bg_rgba>; z_priority <z_priority> |
| element | Type SpriteElement; parent anchor_id (= <id>); texture snaz_T_R; pos right_pos (= ( (0.5, 0) * <width> )); scale ( (1, 0) + (0, 1) * top_height (= <height>) ); just [left, top]; rgba <dialog_bg_rgba>; z_priority <z_priority> |

#### `build_theme_dialog_middle`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent <parent>; dims (0, 32) |
| element | Type SpriteElement; parent anchor_id (= <id>); texture snaz_M_M; pos (0, 0); scale ( (1, 0) * <width> + <scale_height> * (0, 1) ); just [center, top]; rgba <dialog_bg_rgba>; z_priority <z_priority> |
| element | Type SpriteElement; parent anchor_id (= <id>); texture snaz_M_L; pos left_pos (= ( (-0.5, 0) * <width> )); scale side_scale (= ( (1, 0) * 1 + <scale_height> * (0, 1) )); just [right, top]; rgba <dialog_bg_rgba>; z_priority <z_priority> |
| element | Type SpriteElement; parent anchor_id (= <id>); texture snaz_M_R; pos right_pos (= ( (0.5, 0) * <width> )); scale side_scale (= ( (1, 0) * 1 + <scale_height> * (0, 1) )); just [left, top]; rgba <dialog_bg_rgba>; z_priority <z_priority> |

#### `build_theme_dialog_bottom`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent <parent>; dims (0, 32) |
| element | Type SpriteElement; parent anchor_id (= <id>); texture snaz_B_M; pos pos (= ( (0, -1) * ( 32 - ( <scale_height> * 32 ) ) )); scale ( (1, 0) * <width> + (0, 1) ); just [center, top]; rgba <dialog_bg_rgba>; z_priority <z_priority> |
| element | Type SpriteElement; parent anchor_id (= <id>); texture snaz_B_L; pos left_pos (= ( (-0.5, 0) * <width> + pos (= ( (0, -1) * ( 32 - ( <scale_height> * 32 ) ) )) )); scale (1, 1); just [right, top]; rgba <dialog_bg_rgba>; z_priority <z_priority> |
| element | Type SpriteElement; parent anchor_id (= <id>); texture snaz_B_R; pos right_pos (= ( (0.5, 0) * <width> + pos (= ( (0, -1) * ( 32 - ( <scale_height> * 32 ) ) )) )); scale (1, 1); just [left, top]; rgba <dialog_bg_rgba>; z_priority <z_priority> |
| element | Type SpriteElement; parent anchor_id (= <id>); texture <theme_icon>; pos ( (0, 10) + pos (= ( (0, -1) * ( 32 - ( <scale_height> * 32 ) ) )) ); scale (1.3, 1.3); just [center, center]; rgba loading_color (= [90, 90, 90, 70]); alpha 0.7; z_priority ( <z_priority> + 1 ) |
| RunScriptOnScreenElement | id <id> spin_dialog_icon |

#### `spin_dialog_icon`

| Call | Values |
| --- | --- |
| DoMorph | rot_angle 0 |

#### `create_dialog_button`

| Call | Values |
| --- | --- |
| element | Type containerelement; id id (= no_button); parent <parent>; dims <button_dims>; just [center, center] |
| element | Type TextElement; parent anchor_id (= id (= no_button)); font <font>; Text <Text>; pos (0, 0); scale <button_text_scale>; just [center, center]; rgba <text_color>; z_priority <z_priority> |
| element | Type SpriteElement; parent anchor_id (= id (= no_button)); texture menu_selection_white_01; scale (0.6, 0.5); rgba [86, 88, 90, 155]; alpha 0 random:((1, 1, 1), (8, 14, 20)) flip_h jump:10 flip_v jump:0; z_priority ( <z_priority> -1 ); local_id highlight_bar |

#### `create_speech_box_guts`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <anchor_id>; parent <parent>; pos <pos>; scale <scale>; just [center, bottom]; z_priority <z_priority> |
| SetScreenElementProps | id <anchor_id>; replace_handlers |
| SetScreenElementProps | id <anchor_id>; replace_handlers |
| SetScreenElementProps | id <anchor_id>; replace_handlers |
| SetScreenElementProps | id <anchor_id>; replace_handlers |
| SetScreenElementProps | id <anchor_id>; replace_handlers |
| SetScreenElementProps | id <anchor_id>; replace_handlers |
| SetScreenElementProps | id <anchor_id>; replace_handlers |
| SetScreenElementProps | id <anchor_id>; replace_handlers |
| SetScreenElementProps | id root_window; replace_handlers |
| element | Type textblockelement; parent <anchor_id>; font font (= text_a1); Text <Text>; dims (540, 0); scale (0.5, 1.05); just [center, bottom]; rgba <text_rgba>; allow_expansion |
| element | Type SpriteElement; parent <anchor_id>; texture dialog_frame_b; scale ( (1, 0) * <bg_x_scale> + (0, 1) ); just [center, top]; rgba <bg_rgba> |
| element | Type SpriteElement; parent <anchor_id>; texture dialog_frame; pos ( (0, -1) * speech_text_height (= <height>) ); scale ( (1, 0) * <bg_x_scale> + (0, 1) ); just [center, bottom]; rgba <bg_rgba> |
| element | Type SpriteElement; parent <anchor_id>; texture dialog_middle; scale ( ( (1, 0) * <bg_x_scale> ) + ( (0, 1) * ( speech_text_height (= <height>) / 16 ) ) ); just [center, bottom]; rgba <bg_rgba> |
| RunScriptOnScreenElement | id <anchor_id> <style>; params <...> |

#### `speech_box_style`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id <speech_text> hide_speech_text; params <...> |
| DoMorph | scale (1, 1); alpha 1; time 0 |
| DoMorph | scale (1, 1); alpha 1; time 0.2 |
| RunScriptOnScreenElement | id <speech_text> speech_box_style_scale_text; params <...> |

#### `hide_speech_text`

| Call | Values |
| --- | --- |
| DoMorph | scale 0; time 0 |

#### `speech_box_style_scale_text`

| Call | Values |
| --- | --- |
| DoMorph | scale (1, 1); alpha 0; time 0 |
| DoMorph | scale (1, 1); alpha 1; time 0.5 |

#### `animate_dialog_box_in`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <bg_anchor_id> hide |
| DoMorph | scale (0, 0); alpha 0.1; time 0 |
| DoMorph | scale (1, 0); alpha 0.4; time 0.15 |
| DoMorph | scale (1, 1); alpha 1; time 0.15 |
| SetScreenElementProps | id <bg_anchor_id> Unhide |

### helper_text.qb


#### `create_helper_text`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <anchor_id>; parent <parent>; pos (640, 360); dims (1280, 720); just [center, center]; rot_angle 0 |
| element | Type SpriteElement; parent <anchor_id>; texture white2; pos <helper_pos>; scale (160, 4); just [center, bottom]; rgba [0, 0, 0, 255]; z_priority ( <z_priority> -1 ); rot_angle -0.125 |
| element | Type hmenu; parent <anchor_id>; pos ( <helper_pos> - (0, 4) ); scale <scale>; just [center, bottom]; internal_just [center, center]; spacing_between <spacing_between>; padding_scale 1.1 |

#### `helper_text_update_element`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; Text <Text> |
| element | Type TextElement; id <id>; parent <menu_id>; font <font>; Text <uppercasestring>; scale 0.4; rgba [90, 90, 90, 255]; z_priority <z_priority> not_focusable |

### panelmessage.qb


#### `hide_panel_messages`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id panel_message_layer; alpha 0 |

#### `show_panel_messages`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id panel_message_layer; alpha 1 |

#### `create_panel_message_layer_if_needed`

| Call | Values |
| --- | --- |
| element | Type containerelement; id panel_message_layer; parent root_window |

#### `create_panel_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id <id>; parent <parent>; font font_face (= text_a1); Text <Text>; pos <pos>; scale <scale>; just <just>; rgba <rgba>; z_priority <z_priority> shadow; shadow_offs (2, 2); shadow_rgba [0, 0, 0, 255]; font_spacing 2; not_focusable |
| RunScriptOnScreenElement | id <id> <style>; params <params> |
| RunScriptOnScreenElement | id <id> <style>; params <...> |
| RunScriptOnScreenElement | time <time> |

#### `create_panel_sprite`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id <id> kill_panel_message |
| element | Type SpriteElement; id <id>; parent <parent>; texture <texture>; pos <pos>; scale <scale>; just <just>; rgba <rgba>; z_priority <z_priority>; blend <blend> |
| RunScriptOnScreenElement | id <id> <style>; params <params> |
| RunScriptOnScreenElement | id <id> <style>; params <...> |
| RunScriptOnScreenElement | time <time> |

#### `create_panel_block`

| Call | Values |
| --- | --- |
| element | Type textblockelement; id <id>; parent <parent>; font <font_face>; Text <Text>; pos <pos>; dims <dims>; scale <scale> shadow; just <just>; internal_just <internal_just>; rgba <rgba>; z_priority <z_priority>; shadow_offs UI_text_shadow_offset allow_expansion; shadow_rgba UI_text_shadow_color; line_spacing <line_spacing> |
| RunScriptOnScreenElement | id <id> <style>; params <params> |
| RunScriptOnScreenElement | id <id> <style>; params <...> |
| RunScriptOnScreenElement | time <time> |

#### `create_intro_panel_block`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <id>; parent <parent>; pos (0, 0) |
| element | Type textblockelement; parent the_id (= <id>); font <font_face>; Text <Text>; pos <pos>; dims <dims>; scale <scale> shadow; just <just>; internal_just <internal_just>; rgba <rgba>; z_priority ( <z_priority> + 3 ); shadow_offs UI_text_shadow_offset allow_expansion; shadow_rgba UI_text_shadow_color; line_spacing <line_spacing> |
| element | Type SpriteElement; parent the_id (= <id>); texture goal_grad; pos ( <pos> + (300, 0) ); scale (21, 10); just [center, center]; rgba grad_color (= [17, 67, 92, 255]); alpha 0.4; z_priority ( <z_priority> + 1 ) |
| element | Type SpriteElement; parent the_id (= <id>); texture goal_grad; pos ( <pos> + (300, -20) ); scale (21, 1); just [center, center]; rgba grad_color (= [17, 67, 92, 255]); alpha 0.6; z_priority ( <z_priority> + 1 ) |
| element | Type SpriteElement; parent the_id (= <id>); texture goal_grad; pos ( <pos> + (300, 20) ); scale (21, 1); just [center, center]; rgba grad_color (= [17, 67, 92, 255]); alpha 0.6; z_priority ( <z_priority> + 1 ); flip_v |
| element | Type SpriteElement; parent the_id (= <id>); texture roundbar_middle; pos ( <pos> + (320, 0) ); scale (13, 1); just [center, center]; rgba [128, 128, 128, 20]; z_priority ( <z_priority> + 2 ) |
| element | Type SpriteElement; parent the_id (= <id>); texture roundbar_tip_left; pos ( <screenelementpos> + (-16, 16) ); scale 1; just [center, center]; rgba [128, 128, 128, 20]; z_priority ( <z_priority> + 2 ) |
| element | Type SpriteElement; parent the_id (= <id>); texture roundbar_tip_right; pos ( <screenelementpos> + <width> * (1, 0) + (16, 16) ); scale 1; just [center, center]; rgba [128, 128, 128, 20]; z_priority ( <z_priority> + 2 ) |
| RunScriptOnScreenElement | id the_id (= <id>) <style>; params <params> |
| RunScriptOnScreenElement | id the_id (= <id>) <style>; params <...> |
| RunScriptOnScreenElement | time <time> |

#### `hide_panel_message`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id> hide |
| DoMorph | id <arg> id; alpha 0 |

#### `show_panel_message`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id> Unhide |
| DoMorph | id <arg> id; alpha 1 |

### sliderbar.qb


#### `sliderbar_add_item`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <anchor_id>; parent current_menu; dims <dims>; z_priority 300 |
| SetScreenElementProps | id parent_id (= <id>); tags { tag_grid_x = <index> } |
| element | Type TextElement; parent parent_id (= <id>); font text_a1; Text <Text>; pos <text_pos> shadow; scale 0.5; just <text_just>; rgba [128 , 128 , 128 , 255]; shadow_offs (1, 1) replace_handlers <not_focusable>; shadow_rgba UI_text_shadow_color |
| element | Type SpriteElement; parent parent_id (= <id>); texture DE_highlight_bar; pos (-25, -7); scale (1.9, 0.7); just [center, center]; rgba [0, 0, 0, 0]; z_priority ( 3 -1 ); rot_angle 0 |
| element | Type SpriteElement; parent parent_id (= <id>); texture roundbar_middle; pos pos (= <bar_pos>); scale (8, 0.75); rgba bar_rgba (= [100, 90, 80, 255]); z_priority 1 |
| DoScreenElementMorph | id <id>; alpha 0; time 0 |
| element | Type containerelement; parent <anchor_id>; pos <arrow_pos_down>; dims { 200 , 200 }; just [center, bottom] |
| element | Type SpriteElement; id <down_arrow_id>; parent <id>; texture <down_arrow_texture>; scale 0; rgba <arrow_rgba> |
| element | Type containerelement; parent <anchor_id>; pos <arrow_pos_up>; dims { 200 , 200 }; just [center, top] |
| element | Type SpriteElement; id <up_arrow_id>; parent <id>; texture <up_arrow_texture>; scale 0; rgba <arrow_rgba> |
| element | Type SpriteElement; id <icon_id>; parent parent_id (= <id>); texture <child_texture>; pos <icon_pos>; scale <icon_scale>; rgba <icon_rgba> |

#### `sliderbar_add_text_item`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent current_menu; dims (0, 20) |
| element | Type TextElement; parent parent_id (= <id>); font text_a1; Text <Text>; pos (-6, -6); scale 0.5; just [center, top]; rgba [128 , 128 , 128 , 255]; shadow_offs (1, 1); shadow_rgba UI_text_shadow_color; shadow |
| element | Type SpriteElement; parent parent_id (= <id>); texture roundbar_middle; pos (-34, 2); scale (8, 0.75); rgba bar_rgba (= [100, 90, 80, 255]); z_priority 1 |
| DoScreenElementMorph | id <id>; alpha 0; time 0 |

#### `sliderbar_focus_text_item`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { id (= <ObjID>) child = 0 }; rgba [90, 80, 70, 255]; shadow_rgba [0 , 0 , 0 , 0] |
| DoScreenElementMorph | id { id (= <ObjID>) child = 1 } |

#### `sliderbar_unfocus_text_item`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { id (= <ObjID>) child = 0 }; rgba [110, 110, 110, 255]; shadow_rgba UI_text_shadow_color |
| DoScreenElementMorph | id { id (= <ObjID>) child = 1 } |

### system_notifications.qb


#### `fade_overlay_on`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id pause_fader; parent root_window; texture black; pos (640, 360); dims (1280, 720); just [center, center]; rgba [0, 0, 0, 255]; alpha <alpha>; z_priority 509000 |

#### `notify_box`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <container_id>; parent root_window; pos <container_pos> |
| sprite | parent <container_id>; pos (640, 24); scale (3, 2); just [center, top]; z <menu_z>; tex Dialog_BG |
| sprite | parent <container_id>; pos (640, 120); scale (3, 2); just [center, top]; z <menu_z>; tex Dialog_BG flip_h |
| sprite | parent <container_id>; pos (640, 32); scale (3, 1.5); just [center, top]; z <menu_z>; tex Dialog_BG |
| sprite | parent <container_id>; pos (640, 112); scale (3, 1.5); just [center, top]; z <menu_z>; tex Dialog_BG flip_h |
| element | Type TextElement; parent <container_id>; font menu_font (= fontgrid_title_gh3); Text <line1>; pos (640, 80); scale <scale1>; just [center, top]; rgba [180, 50, 50, 255]; z_priority ( <menu_z> + 0.2 ) |
| element | Type TextElement; parent <container_id>; font menu_font (= fontgrid_title_gh3); Text <line2>; pos (640, 124); scale <scale2>; just [center, top]; rgba [0, 0, 0, 255]; z_priority ( <menu_z> + 0.2 ) |
| element | Type TextElement; parent <container_id>; font menu_font (= fontgrid_title_gh3); Text <line3>; pos (640, 160); scale <scale2>; just [center, top]; rgba [0, 0, 0, 255]; z_priority ( <menu_z> + 0.2 ) |

### env_fx.qb


#### `createlensflare`

| Call | Values |
| --- | --- |
| element | Type containerelement; id lens_flare_container; parent root_window; pos (0, 0); dims (640, 480); just [left, top]; alpha 0 |
| element | Type SpriteElement; id ( lens_flare_data [index (= 0)] . id ); parent lens_flare_container; texture ( lens_flare_data [index (= 0)] . texture ); pos (0, 0); scale ( lens_flare_data [index (= 0)] . scale ); rgba ( lens_flare_data [index (= 0)] . rgba ); blend add |

### igc_utils.qb


#### `fadetoblack`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <id>; parent <parent>; texture <texture>; pos <pos>; scale <scale>; just [center, center]; rgba <rgba>; alpha 0; z_priority <z_priority> no_zwrite |
| DoScreenElementMorph | id <id>; alpha <alpha>; time <time> |
| DoScreenElementMorph | id <id>; alpha 0; time <time> |
| RunScriptOnScreenElement | time <time> |

### gamemenu_helpers.qb


#### `do_actual_pause`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; tags { menu_state = ON } |

#### `do_actual_unpause`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; tags { menu_state = OFF } |

#### `set_sub_bg`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; parent <parent>; texture options_bg draw_behind_parent; pos <pos>; scale <scale>; just <just>; rgba [128, 128, 128, 128]; z_priority 1 |

#### `hide_everything`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id root_window; scale 0; time 0 |

#### `unhide_everything`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id root_window; scale 1; time 0 |

#### `hide_all_hud_sprites`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id console_message_vmenu; scale 0; time 0 |
| DoScreenElementMorph | id cutscene_camera_hud_anchor; alpha 0 |
| SetScreenElementProps | id the_time hide |
| SetScreenElementProps | id goal_viewport_parent hide |
| SetScreenElementProps | id digital_timer_anchor hide |
| SetScreenElementProps | id lightning_container hide |

#### `show_all_hud_sprites`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id cutscene_camera_hud_anchor; alpha 1 |
| SetScreenElementProps | id lightning_container Unhide |
| SetScreenElementProps | id the_time Unhide |
| SetScreenElementProps | id goal_viewport_parent Unhide |
| SetScreenElementProps | id digital_timer_anchor Unhide |
| DoScreenElementMorph | id console_message_vmenu; scale 1; time 0 |

#### `hide_speech_boxes`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id speech_box_anchor block_events |
| DoScreenElementMorph | id speech_box_anchor; scale 0; relative_scale |
| SetScreenElementProps | id goal_start_dialog block_events |
| DoScreenElementMorph | id goal_start_dialog; scale 0; relative_scale |
| SetScreenElementProps | id ped_speech_dialog block_events |
| DoScreenElementMorph | id ped_speech_dialog; scale 0; relative_scale |
| SetScreenElementProps | id goal_retry_anchor block_events |
| DoScreenElementMorph | id goal_retry_anchor; scale 0; relative_scale |
| SetScreenElementProps | id ped_hint_dialog block_events |
| DoScreenElementMorph | id ped_hint_dialog; scale 0; relative_scale |
| SetScreenElementProps | id <grid_control_speech_box> block_events |
| DoScreenElementMorph | id <grid_control_speech_box>; scale 0; relative_scale |

#### `unhide_speech_boxes`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id speech_box_anchor unblock_events |
| DoScreenElementMorph | id speech_box_anchor; scale 1; relative_scale |
| SetScreenElementProps | id goal_start_dialog unblock_events |
| DoScreenElementMorph | id goal_start_dialog; scale 1; relative_scale |
| SetScreenElementProps | id ped_speech_dialog unblock_events |
| DoScreenElementMorph | id ped_speech_dialog; scale 1; relative_scale |
| SetScreenElementProps | id goal_retry_anchor unblock_events |
| DoScreenElementMorph | id goal_retry_anchor; scale 1; relative_scale |
| SetScreenElementProps | id ped_hint_dialog block_events |
| DoScreenElementMorph | id ped_hint_dialog; scale 1; relative_scale |
| SetScreenElementProps | id <grid_control_speech_box> unblock_events |
| DoScreenElementMorph | id <grid_control_speech_box>; scale 1; relative_scale |

#### `hide_landing_msg`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id perfect; alpha 0; time 0 |
| DoScreenElementMorph | id perfect2; alpha 0; time 0 |

#### `unhide_landing_msg`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id perfect; alpha 0.5; time 0 |
| DoScreenElementMorph | id perfect2; alpha 0.5; time 0 |

#### `hide_3d_goal_arrow`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id DesignerCreated_3DArrowPointer; pos (320, -300) |
| DoScreenElementMorph | id race_arrow; pos (320, -300) |
| DoScreenElementMorph | id ctf_arrow; pos (320, -300) |

#### `unhide_3d_goal_arrow`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id DesignerCreated_3DArrowPointer; pos (320, 70) |
| DoScreenElementMorph | id race_arrow; pos (320, 70) |
| DoScreenElementMorph | id ctf_arrow; pos (320, 70) |

#### `hide_net_scores`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id net_score_1; scale 0; time 0 |
| DoScreenElementMorph | id net_score_2; scale 0; time 0 |
| DoScreenElementMorph | id net_score_3; scale 0; time 0 |
| DoScreenElementMorph | id net_score_4; scale 0; time 0 |
| DoScreenElementMorph | id net_score_5; scale 0; time 0 |
| DoScreenElementMorph | id net_score_6; scale 0; time 0 |
| DoScreenElementMorph | id net_score_7; scale 0; time 0 |
| DoScreenElementMorph | id net_score_8; scale 0; time 0 |

#### `unhide_net_scores`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id net_score_1; scale 1; time 0 |
| DoScreenElementMorph | id net_score_2; scale 1; time 0 |
| DoScreenElementMorph | id net_score_3; scale 1; time 0 |
| DoScreenElementMorph | id net_score_4; scale 1; time 0 |
| DoScreenElementMorph | id net_score_5; scale 1; time 0 |
| DoScreenElementMorph | id net_score_6; scale 1; time 0 |
| DoScreenElementMorph | id net_score_7; scale 1; time 0 |
| DoScreenElementMorph | id net_score_8; scale 1; time 0 |

#### `hide_current_goal`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id current_goal; scale 0; time 0 |
| DoScreenElementMorph | id mp_goal_text; scale 0; time 0 |
| DoScreenElementMorph | id sc_goal_text; scale 0; time 0 |
| DoScreenElementMorph | id Eric_score; scale 0; time 0 |

#### `hide_comp_text`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id id (= ( comp_texts [index (= 0)] )); scale 0; time 0 |

#### `unhide_comp_text`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id id (= ( comp_texts [index (= 0)] )); scale 1; time 0 |

#### `unhide_current_goal`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id current_goal; scale 0.83; time 0 |
| DoScreenElementMorph | id mp_goal_text; scale 0.83; time 0 |
| DoScreenElementMorph | id sc_goal_text; scale 0.83; time 0 |
| DoScreenElementMorph | id Eric_score; scale 0.83; time 0 |

#### `hide_death_msg`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id death_message; scale 0; time 0 |

#### `unhide_death_msg`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id death_message; scale 1; time 0 |

#### `hide_tips`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id skater_hint; pos (320, 11050); time 0 |

#### `unhide_tips`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id skater_hint; pos (320, 150); time 0 |

#### `animate_in`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; tags { menu_state = entering } |
| DoMorph | pos (40, 0); alpha 1; rot_angle 3; time 0.05 |
| DoMorph | pos (10, 0); rot_angle 0; time 0.01 |
| SetScreenElementProps | id root_window; tags { menu_state = ON } |

#### `menu_onscreen`

| Call | Values |
| --- | --- |
| DoMorph | scale 1; time 0 |
| DoMorph | pos <pos> |
| SetScreenElementProps | id root_window; tags { menu_state = ON } |

#### `animate_out`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; tags { menu_state = leaving } |
| DoMorph | scale 1; time 0 |
| DoMorph | alpha 0; time 0.3 |
| SetScreenElementProps | id root_window; tags { menu_state = OFF } |

#### `menu_offscreen`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; tags { menu_state = OFF } |

#### `hide_root_window`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window hide |

#### `unhide_root_window`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window Unhide |

#### `generic_menu_update_arrows`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <up_arrow_id>; rgba [128, 128, 128, 0] |
| SetScreenElementProps | id <up_arrow_id>; rgba [128, 128, 128, 128] |
| SetScreenElementProps | id <down_arrow_id>; rgba [128, 128, 128, 0] |
| SetScreenElementProps | id <down_arrow_id>; rgba [128, 128, 128, 128] |

#### `generic_menu_animate_in`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <menu>; pos ( screenelementpos (= <pos>) + (640, 0) ); time 0 |
| DoScreenElementMorph | id <menu>; pos screenelementpos (= <pos>); time 0.15 |

#### `generic_menu_animate_out`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <menu>; pos ( screenelementpos (= <pos>) + (640, 0) ); time 0.15 |

#### `RunScriptOnScreenElement_script`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | <...> |

### tiled_background.qb


#### `TileSprite`

| Call | Values |
| --- | --- |
| element | Type <container_type>; parent <parent>; pos <pos>; dims <tile_dims>; just [left, top]; child_anchor [left, top] <container_props> |
| element | Type SpriteElement; parent <parent>; texture <texture> |
| element | Type SpriteElement; parent container_id (= <id>); texture <texture>; pos ( ( (1, 0) * x (= 0) ) + ( (0, 1) * y (= 0) ) ) <sprite_props> flip (= { flip (= { flip_h }) flip_v }); dims <dims>; just [left, top] |

#### `TileSpriteLoop`

| Call | Values |
| --- | --- |
| DoMorph | pos { ( (-1, 0) * width (= ( <width> * 2 )) ) relative } |
| DoMorph | pos { ( (1, 0) * width (= ( <width> * 2 )) ) relative } |
| DoMorph | pos { ( (0, -1) * height (= ( <height> * 2 )) ) relative } |
| DoMorph | pos { ( (0, 1) * height (= ( <height> * 2 )) ) relative } |
| DoMorph | pos ( ( (1, 0) * ( ( <pos> [0] ) + x (= ( width (= ( <width> * 2 )) + x (= ( x (= ( x (= 0) + <move_x> )) - width (= ( <width> * 2 )) )) )) ) ) + ( (0, 1) * ( ( <pos> [1] ) + y (= ( height (= ( <height> * 2 )) + y (= ( y (= ( y (= 0) + <move_y> )) - height (= ( <height> * 2 )) )) )) ) ) ); time 0.1 |

### movie_subtitle.qb


#### `start_subtitles`

| Call | Values |
| --- | --- |
| element | Type textblockelement; id subtitle_text; parent root_window; font fontgrid_title_gh3; Text ""; pos (640, 640); dims (768, 0); just [center, bottom]; internal_just [center, bottom]; rgba [200, 200, 200, 255] allow_expansion <text_params>; z_priority 100000; shadow_offs (2, 2); shadow_rgba [0, 0, 0, 255]; line_spacing 0.8; internal_scale 1; shadow |
| RunScriptOnScreenElement | array ( <subtitle> ) |

### movie_text.qb


#### `PlaySubtitledMovie`

| Call | Values |
| --- | --- |
| element | Type containerelement; id play_subtitled_movie_main_container; parent root_window; pos (0, 0); dims (1280, 702); just [left, top] |
| SetScreenElementProps | id play_subtitled_movie_main_container |
| element | Type TextElement; id play_subtitled_skip_helper; parent play_subtitled_movie_main_container; font text_a1; Text "skip movie \m0"; pos (1150, 620); scale (0.8, 0.8) skip_helper_params (= ( <SubbedMovie> . skip_helper_params )); just [right, center]; rgba [128, 128, 128, 255]; alpha 1; z_priority 1010; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type containerelement; id play_subtitled_movie_container; parent play_subtitled_movie_main_container; container_params (= ( <SubbedMovie> . container_params )) |
| element | Type TextElement; id play_subtitled_movie_helper; parent play_subtitled_movie_container; font text_a1; Text "press \m1 to continue"; scale (0.8, 0.8) helper_params (= ( <SubbedMovie> . helper_params )); just [center, center]; alpha 0; z_priority 1010; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| RunScriptOnScreenElement | movie_params ( <SubbedMovie> . movie_params ); events ( <SubbedMovie> . events ) |

#### `SubtitleMovie`

| Call | Values |
| --- | --- |
| element | Type movieelement; id play_subtitled_movie; parent play_subtitled_movie_container; scale (1280, 720) <movie_params>; z_priority 1000; movie movie (= ( <movie_params> . movie_ps3x )); textureslot 0; start_frame ( <movie_params> . start_frame ); loop_start ( <movie_params> . start_frame ); loop_end ( <movie_params> . end_frame ) |
| RunScriptOnScreenElement | default_fade_out_params <default_fade_out_params>; fade_out_params fade_out_params (= ( <element> . fade_out_params )) |
| RunScriptOnScreenElement | id <curr_element> DestroySubtitledMovieElement |
| element | parent play_subtitled_movie_container; z_priority 1005; <default_create_element> create_element (= ( <element> . create_element_ps3 )) |
| DoScreenElementMorph | id curr_element (= <id>); <default_fade_in_params> ( <element> . fade_in_params ) |
| RunScriptOnScreenElement | id play_subtitled_movie_container ( <element> . event_script ); params event_script_params (= ( <element> . event_script_params )) |
| DoScreenElementMorph | id play_subtitled_movie_helper; alpha 1; time 0.5 |
| SetScreenElementProps | id play_subtitled_movie_main_container; replace_handlers |
| DoScreenElementMorph | id play_subtitled_movie_helper; alpha 0; time 0.5 |
| SetScreenElementProps | id play_subtitled_movie_main_container; replace_handlers |

#### `DestroySubtitledMovieElement`

| Call | Values |
| --- | --- |
| DoMorph | <default_fade_out_params> <fade_out_params> |

### guitar_net.qb


#### `net_check_buttons`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id button_lip_name (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . name )); z_priority 4.9 |
| SetScreenElementProps | id button_mid_name (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . name )); z_priority 4.6 |
| SetScreenElementProps | id button_neck_name (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . name )); scale neck_scale (= ( ( ( playline_scale (= now_scale (= ( ( nowbar_scale_x * (1, 0) ) + ( nowbar_scale_y * (0, 1) ) ))) . (1, 0) ) * (1, 0) ) + ( y_scale (= ( ( pixels (= ( <pixel_array> [array_count (= 0)] )) + neck_lip_add ) / neck_sprite_size )) * (0, 1) ) )); z_priority 4.7 |
| SetScreenElementProps | id button_head_name (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . name )); pos head_pos (= ( pos2d (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . pos_2d )) - ( pixels (= ( <pixel_array> [array_count (= 0)] )) * (0, 1) ) )); z_priority 4.8 |

#### `network_player_buttons`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id button_head_name (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . name )) |
| SetScreenElementProps | id button_head_name (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . name )) |

#### `online_menu_init`

| Call | Values |
| --- | --- |
| backdrop | texture Online_Background |

#### `createjoinrefuseddialog`

| Call | Values |
| --- | --- |
| element | Type containerelement; id net_popup_container; parent root_window; pos (0, 0); just [center, center] |
| element | Type vscrollingmenu; id connection_dialog_scroller; parent net_popup_container; pos (640, 400); dims (400, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id connection_dialog_vmenu; parent connection_dialog_scroller; pos (0, 0); dims (400, 480); just [left, top]; internal_just [center, top]; exclusive_device 0 |
| sprite | id connect_message_top; parent net_popup_container; pos (640, 200); dims (448, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 200; tex window_frame_cap |
| sprite | id connect_message_top_fill; parent net_popup_container; pos (640, 200); dims (448, 64); just [center, top]; rgba [0, 0, 0, 255]; z 200; tex window_fill_cap |
| sprite | id connect_message_body; parent net_popup_container; pos (640, 264); dims (448, 128); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 200; tex window_frame_body_tall; flip_h |
| sprite | id connect_message_body_fill; parent net_popup_container; pos (640, 264); dims (448, 128); just [center, top]; rgba [0, 0, 0, 255]; z 200; tex window_fill_body_large; flip_h |
| sprite | id connect_message_bottom; parent net_popup_container; pos (640, 392); dims (448, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 200; tex window_frame_cap; flip_h |
| sprite | id connect_message_bottom_fill; parent net_popup_container; pos (640, 392); dims (448, 64); just [center, top]; rgba [0, 0, 0, 255]; z 200; tex window_fill_cap; flip_h |
| element | Type textblockelement; parent net_popup_container; font fontgrid_title_gh3; Text connection_msg (= "THIS SERVER IS NOW FULL"); pos (640, 300); dims (375, 200); scale 1; just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 200 |

#### `create_net_popup`

| Call | Values |
| --- | --- |
| element | Type containerelement; id net_popup_container; parent <parent>; pos (0, 0); just [center, center] |
| element | Type textblockelement; id net_popup_text; parent net_popup_container; font fontgrid_title_gh3; Text <popup_text>; pos ( <pos> + (0, 5) ); dims (425, 200); scale 0.65000004; just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 200.1 |
| RunScriptOnScreenElement | id net_popup_text; Text <popup_text> |

#### `create_timeout_dialog`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id connection_dialog_scroller; parent root_window; pos (640, 400); dims (400, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id connection_dialog_vmenu; parent connection_dialog_scroller; pos (0, 0); dims (400, 480); just [left, top]; internal_just [center, top]; exclusive_device 0 |
| element | Type containerelement; id net_popup_container; parent root_window; pos (0, 0); just [center, center] |
| sprite | id connect_message_top; parent net_popup_container; pos (640, 200); dims (448, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 200; tex window_frame_cap |
| sprite | id connect_message_top_fill; parent net_popup_container; pos (640, 200); dims (448, 64); just [center, top]; rgba [0, 0, 0, 255]; z 200; tex window_fill_cap |
| sprite | id connect_message_body; parent net_popup_container; pos (640, 264); dims (448, 128); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 200; tex window_frame_body_tall; flip_h |
| sprite | id connect_message_body_fill; parent net_popup_container; pos (640, 264); dims (448, 128); just [center, top]; rgba [0, 0, 0, 255]; z 200; tex window_fill_body_large; flip_h |
| sprite | id connect_message_bottom; parent net_popup_container; pos (640, 392); dims (448, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 200; tex window_frame_cap; flip_h |
| sprite | id connect_message_bottom_fill; parent net_popup_container; pos (640, 392); dims (448, 64); just [center, top]; rgba [0, 0, 0, 255]; z 200; tex window_fill_cap; flip_h |
| element | Type textblockelement; parent net_popup_container; font fontgrid_title_gh3; Text "CONNECTION TIMED OUT"; pos (640, 300); dims (375, 200); scale 1; just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 200 |

#### `create_failed_connection_dialog`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id connection_dialog_scroller; parent root_window; pos (640, 400); dims (400, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id connection_dialog_vmenu; parent connection_dialog_scroller; pos (0, 0); dims (400, 480); just [left, top]; internal_just [center, top]; exclusive_device 0 |
| element | Type containerelement; id net_popup_container; parent root_window; pos (0, 0); just [center, center] |
| sprite | id connect_message_top; parent net_popup_container; pos (640, 200); dims (448, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 200; tex window_frame_cap |
| sprite | id connect_message_top_fill; parent net_popup_container; pos (640, 200); dims (448, 64); just [center, top]; rgba [0, 0, 0, 255]; z 200; tex window_fill_cap |
| sprite | id connect_message_body; parent net_popup_container; pos (640, 264); dims (448, 128); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 200; tex window_frame_body_tall; flip_h |
| sprite | id connect_message_body_fill; parent net_popup_container; pos (640, 264); dims (448, 128); just [center, top]; rgba [0, 0, 0, 255]; z 200; tex window_fill_body_large; flip_h |
| sprite | id connect_message_bottom; parent net_popup_container; pos (640, 392); dims (448, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 200; tex window_frame_cap; flip_h |
| sprite | id connect_message_bottom_fill; parent net_popup_container; pos (640, 392); dims (448, 64); just [center, top]; rgba [0, 0, 0, 255]; z 200; tex window_fill_cap; flip_h |
| element | Type textblockelement; parent net_popup_container; font fontgrid_title_gh3; Text "FAILED TO CONNECT TO GAME"; pos (640, 315); dims (375, 200); scale 1; just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 200 |

#### `xbox360_live_not_allowed`

| Call | Values |
| --- | --- |
| backdrop | texture Online_Background |

#### `scale_element_to_size`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; scale ( xScale (= ( target_width (= orig_width (= <width>)) / ( orig_width (= <width>) * 1 ) )) * (1, 0) + yScale (= ( target_height (= orig_height (= <height>)) / ( orig_height (= <height>) * 1 ) )) * (0, 1) ); time <time> |

#### `translate_screen_element`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; pos new_position (= <pos>); time <time> |

#### `ui_print_gamertag`

| Call | Values |
| --- | --- |
| element | Type containerelement; id gamertag_container; parent root_window; pos (0, -400); just [center, center]; z_priority <z> |
| element | Type containerelement; id gamertag_container; parent root_window; pos (0, 0); just [center, center]; z_priority <z> |
| SetScreenElementProps | id gamertag_icon_container; alpha 1 |
| element | Type TextElement; id <gamertag_text_px>; parent gamertag_container; font fontgrid_title_gh3; Text name (= <display_name>); pos ( start_pos (= gt_player1_pos color = ( player1_color ) player = 1 dims = (450, 35) z = 60 offscreen = 0) + (0, 3) ); scale 0.6; just <just>; rgba <color>; z_priority ( <z> + 1 ); shadow_offs (2, 2); shadow_rgba [0, 0, 0, 200]; shadow |
| element | Type containerelement; id gamertag_icon_container; parent gamertag_container; pos ( <pos> + ( <height> * (0, 1) ) + ( tag_width (= ( <width> * 0.5 )) * (1, 0) ) + (6, -75) ) |
| text | parent gamertag_icon_container; font user_control_text_font (= fontgrid_title_gh3); Text "GAMER CARD"; pos (0, 5); scale 0.5; just [right, top]; rgba [0, 0, 0, 255]; z ( <z> + 200 ); noshadow |
| text | parent gamertag_icon_container; font gh3_button_font (= buttonsxenon); Text "\ba"; pos ( text_begin (= ( (-30, 0) - ( <width> * (1, 0) ) )) + (23, -1) ); scale 0.5; just [right, top]; z ( <z> + 200 ) |
| sprite | parent gamertag_icon_container; pos (11, 15); dims (16, 32); just [right, center]; rgba [180, 180, 180, 255]; z ( <z> + 100 ); tex Control_pill_end |
| sprite | parent gamertag_icon_container; pos (0, 15); dims ( (32, 32) + <width> * (1, 0) ); just [right, center]; rgba [180, 180, 180, 255]; z ( <z> + 100 ); tex Control_pill_body |
| sprite | parent gamertag_icon_container; pos ( (0, -1) - <width> * (1, 0) - (32, 0) ); dims (16, 32); just [right, top]; rgba [180, 180, 180, 255]; z ( <z> + 100 ); tex Control_pill_end; flip_v |

#### `morph_gamertags`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id gamertag_container; pos move_gamertag_pos (= ( ( 1 - <delta> ) * ( ( g_hud_2d_struct_used ) . offscreen_gamertag_pos ) + ( <delta> * ( ( ( g_hud_2d_struct_used ) . final_gamertag_pos ) + <off_set> ) ) )); time <time_to_move> |
| SetScreenElementProps | id gamertag_icon_container; alpha 0 |

#### `add_searching_menu_item`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent <vmenu_id>; pos (0, 0); dims (210, 35); just [center, top]; internal_just [center, top] |
| element | Type TextElement; parent container_element (= <id>); font fontgrid_title_gh3; Text <Text>; pos (105, 0); scale 0.65000004; just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority <z>; local_id text_string |
| element | Type SpriteElement; parent container_element (= <id>); texture hilite_bar_01; pos (106, -3); dims (250, 35); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority <z>; local_id highlight_bar |
| element | Type SpriteElement; parent container_element (= <id>); texture character_hub_hilite_bookend; pos (-36, -3); dims (35, 35); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority <z>; local_id left_bookend; flip_v |
| element | Type SpriteElement; parent container_element (= <id>); texture character_hub_hilite_bookend; pos (248, -3); dims (35, 35); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority <z>; local_id right_bookend |

#### `searching_menu_focus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id { <ObjID> child = text_string } |
| DoScreenElementMorph | id { <ObjID> child = highlight_bar } |
| DoScreenElementMorph | id { <ObjID> child = left_bookend } |
| DoScreenElementMorph | id { <ObjID> child = right_bookend } |

#### `searching_menu_unfocus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id { <ObjID> child = text_string } |
| DoScreenElementMorph | id { <ObjID> child = highlight_bar } |
| DoScreenElementMorph | id { <ObjID> child = left_bookend } |
| DoScreenElementMorph | id { <ObjID> child = right_bookend } |

#### `host_wait_for_client`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id vmenu_character_select_p1 |

#### `scale_element_width_to_size`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; scale ( (1, 0) + (0, 1) * ( <text_scale> . (0, 1) ) ) |

#### `net_dl_content_compatabilty_warning_fade_out`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; alpha 0; time 1 |

#### `net_dl_content_compatabilty_warning`

| Call | Values |
| --- | --- |
| element | Type containerelement; id dl_content_warning; parent <parent>; pos <pos> |
| element | Type SpriteElement; parent menu_anchor (= <id>); texture window_frame_cap; pos (0, 0); dims (128, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); alpha 1; z_priority <z>; rot_angle -90 |
| element | Type SpriteElement; parent menu_anchor (= <id>); texture window_fill_cap; pos (0, 0); dims (128, 64); just [center, top]; rgba online_trans_grey (= [0, 0, 0, 200]); alpha 1; z_priority <z>; rot_angle -90 |
| element | Type SpriteElement; parent menu_anchor (= <id>); texture window_frame_body_tall; pos (64, 0); dims (128, 512); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); alpha 1; z_priority <z>; rot_angle -90 |
| element | Type SpriteElement; parent menu_anchor (= <id>); texture window_fill_body_large; pos (64, 0); dims (128, 512); just [center, top]; rgba online_trans_grey (= [0, 0, 0, 200]); alpha 1; z_priority <z>; rot_angle -90 |
| element | Type SpriteElement; parent menu_anchor (= <id>); texture window_frame_cap; pos (576, 0); dims (128, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); alpha 1; z_priority <z>; rot_angle -90; flip_h |
| element | Type SpriteElement; parent menu_anchor (= <id>); texture window_fill_cap; pos (576, 0); dims (128, 64); just [center, top]; rgba online_trans_grey (= [0, 0, 0, 200]); alpha 1; z_priority <z>; rot_angle -90; flip_h |
| element | Type textblockelement; parent menu_anchor (= <id>); font text_a4; Text Text (= "Both players need to have the same Downloaded Songs in order to use them in PLAYSTATION®Network multiplayer games."); pos (320, -55); dims (830, 185); scale (0.7, 0.55); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority ( <z> + 0.1 ); allow_expansion |

#### `fit_text_into_menu_item`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; scale 1 |

#### `hacktocreategamequickmatchdialog`

| Call | Values |
| --- | --- |
| backdrop | texture Online_Background |
| element | Type containerelement; id search_results_container; parent root_window; pos (0, 0) |
| sprite | id online_frame_crown; parent search_results_container; pos (640, 42); dims (256, 105); just [center, top]; z 2.1; tex online_frame_crown |
| element | Type vscrollingmenu; id server_list_create_match_dialog_menu; parent search_results_container; pos (328, 450); dims (625, 300); just [left, top]; z_priority 2.1 |
| element | Type vmenu; id server_list_create_match_dialog_vmenu; parent server_list_create_match_dialog_menu; pos (0, 0); dims (625, 300); just [left, top]; internal_just [center, top] |
| element | Type containerelement; id create_match_dialog_container; parent search_results_container; pos (0, 0) |
| element | Type textblockelement; parent create_match_dialog_container; font fontgrid_title_gh3; Text "No sessions are available. / Would you like to / create a match?"; pos (640, 275); dims (600, 370); scale (0.65000004, 0.65000004); just [center, top]; internal_just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |

### menu_net_choose_part.qb


#### `net_choose_part_screen_elements`

| Call | Values |
| --- | --- |
| element | Type vmenu; id si_vmenu_p1; parent si_scrolling_menu; exclusive_device <player1_device> |
| element | Type vmenu; id si_vmenu_p2; parent si_scrolling_menu |

#### `force_instrument_highlight`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id si_hilite_p1; pos <g_si_hilitep1_pos> |
| SetScreenElementProps | id si_hilite_bookend_p1a; pos (665, 76) |
| SetScreenElementProps | id si_hilite_p1; pos (665, 116) |
| SetScreenElementProps | id si_hilite_bookend_p1a; pos (665, 126) |
| SetScreenElementProps | id si_hilite_p2; pos <g_si_hilitep2_pos> flip_h |
| SetScreenElementProps | id si_hilite_bookend_p2a; pos (410, 514) |
| SetScreenElementProps | id si_hilite_p2; pos (410, 544); flip_h |
| SetScreenElementProps | id si_hilite_bookend_p2a; pos (410, 564) |

### menu_net_custom_create.qb


#### `create_custom_create_menu`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id <menu_id>; parent root_window; pos (640, 290); dims (500, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (205, 0); dims (500, 480); just [center, top]; internal_just [left, top]; exclusive_device 0 |
| backdrop | texture Online_Background |
| element | Type containerelement; id custom_search_container; parent root_window; pos (0, 0) |
| sprite | id online_frame_crown; parent custom_search_container; pos (640, 42); dims (256, 105); just [center, top]; z 3; tex online_frame_crown |
| element | Type TextElement; parent custom_search_container; font fontgrid_title_gh3; Text "CUSTOM MATCH"; pos (640, 153); scale 0.85; just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 100 |
| element | Type TextElement; id match_type (= player); parent <vmenu_id>; font fontgrid_title_gh3; Text "MATCH TYPE:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type vmenu; id match_type_vmenu_id (= match_type_selection); parent match_type (= player); pos (550, 0); just [left, top]; internal_just [left, top] |
| element | Type TextElement; id match_type_text_id (= match_type_selection_text); parent match_type_vmenu_id (= match_type_selection); font fontgrid_title_gh3; Text ( FilterTypes . Type . values [( SearchMatchTypeValue )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type TextElement; id game_mode (= p1_quickplay); parent <vmenu_id>; font fontgrid_title_gh3; Text "GAME MODE:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type vmenu; id game_mode_vmenu_id (= game_mode_selection); parent game_mode (= p1_quickplay); pos (550, 0); just [left, top]; internal_just [left, top] |
| element | Type TextElement; id game_mode_text_id (= game_mode_selection_text); parent game_mode_vmenu_id (= game_mode_selection); font fontgrid_title_gh3; Text ( FilterTypes . mode . values [( SearchGameModeValue )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type TextElement; id difficulty; parent <vmenu_id>; font fontgrid_title_gh3; Text "DIFFICULTY:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type vmenu; id difficulty_vmenu_id (= difficulty_selection); parent difficulty; pos (550, 0); just [left, top]; internal_just [left, top] |
| element | Type TextElement; id difficulty_text_id (= difficulty_selection_text); parent difficulty_vmenu_id (= difficulty_selection); font fontgrid_title_gh3; Text ( FilterTypes . diff . values [( SearchDifficultyValue )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type TextElement; id number_of_songs; parent <vmenu_id>; font fontgrid_title_gh3; Text "NUMBER OF SONGS:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type vmenu; id num_songs_vmenu_id (= number_of_songs_selection); parent number_of_songs; pos (550, 0); just [left, top]; internal_just [left, top] |
| element | Type TextElement; id num_songs_text_id (= number_of_songs_selection_text); parent num_songs_vmenu_id (= number_of_songs_selection); font fontgrid_title_gh3; Text ( FilterTypes . num_songs . values [( SearchNumSongsValue )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type TextElement; id submit_selection; parent <vmenu_id>; font fontgrid_title_gh3; Text "DONE"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |

#### `net_custom_ui_change_focus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id arrow_down; alpha 1; time 0.1 |
| DoScreenElementMorph | id arrow_up; alpha 1; time 0.1 |
| DoMorph | id highlight_over; pos ( <pos> + (480, 0) ); time 0.1 |

#### `net_custom_ui_change_unfocus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id arrow_down; alpha 0; time 0.1 |
| DoScreenElementMorph | id arrow_up; alpha 0; time 0.1 |
| DoMorph | id highlight_over; pos ( <pos> + (-480, 0) ); time 0.1 |

#### `net_custom_ui_focus`

| Call | Values |
| --- | --- |
| sprite | id highlight_over; parent <this_id>; pos (-25, -10); dims (480, 63); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z 4; tex hilite_bar_01 |
| sprite | id bookend1_over; parent <this_id>; pos (-86, 20); dims (60, 62); just [left, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 4; tex character_hub_hilite_bookend; flip_v |
| sprite | id bookend2_over; parent <this_id>; pos (454, 20); dims (60, 62); just [left, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 4; tex character_hub_hilite_bookend |
| sprite | id highlight_under; parent <this_id>; pos (-25, -10); dims (960, 63); just [left, top]; rgba online_light_purple (= [190, 180, 205, 250]); z 3; tex hilite_bar_01 |
| sprite | id bookend1_under; parent <this_id>; pos (-86, 20); dims (60, 62); just [left, center]; rgba online_light_purple (= [190, 180, 205, 250]); z 3; tex character_hub_hilite_bookend; flip_v |
| sprite | id bookend2_under; parent <this_id>; pos (932, 20); dims (60, 62); just [left, center]; rgba online_light_purple (= [190, 180, 205, 250]); z 3; tex character_hub_hilite_bookend |
| sprite | id highlight_over; parent <this_id>; pos (-25, -10); dims (480, 63); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z 4; tex hilite_bar_01 |
| sprite | id bookend1_over; parent <this_id>; pos (-86, 20); dims (60, 62); just [left, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 4; tex character_hub_hilite_bookend; flip_v |
| sprite | id bookend2_over; parent <this_id>; pos (932, 20); dims (60, 62); just [left, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 4; tex character_hub_hilite_bookend |
| sprite | id arrow_down; parent <this_id>; pos (490, 40); dims (44, 32); just [center, center]; rgba online_dark_purple (= [70, 40, 70, 250]); z 5; tex Online_Arrow |
| sprite | id arrow_up; parent <this_id>; pos (490, 0); dims (44, 32); just [center, center]; rgba online_dark_purple (= [70, 40, 70, 250]); z 5; tex Online_Arrow; flip_h |

#### `animate_helper_arrows`

| Call | Values |
| --- | --- |
| DoMorph | id arrow_up; scale (1.8, 1.5); time 0.1 |
| DoMorph | id arrow_up; scale (1.375, 1); time 0.1 |
| DoMorph | id arrow_down; scale (1.8, 1.5); time 0.1 |
| DoMorph | id arrow_down; scale (1.375, 1); time 0.1 |

### menu_net_final_setlist.qb


#### `create_final_set_list_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (675, 100); scrollid menu_id (= online_final_setlist_menu); vmenuid vmenu_id (= online_final_setlist_vmenu); use_backdrop 1 |
| element | Type TextElement; id <item_id>; parent vmenu_id (= online_final_setlist_vmenu); font text_a1; Text newtext (= <song_title>); scale 0.75; just [left, top]; rgba [210, 210, 210, 250] |
| element | Type TextElement; parent vmenu_id (= online_final_setlist_vmenu); font text_a1; Text "Press A when the final song is selected"; scale 0.75; just [left, top]; rgba [210, 210, 210, 250] |

### menu_net_joining_server.qb


#### `create_join_server_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id joining_screen_container; parent root_window; pos (0, 0) |
| backdrop | texture Online_Background |
| sprite | id online_frame_crown; parent joining_screen_container; pos (640, 42); dims (256, 105); just [center, top]; z 2.1; tex online_frame_crown |
| element | Type TextElement; parent joining_screen_container; font fontgrid_title_gh3; Text title_text (= "CUSTOM MATCH"); pos (640, 153); scale 0.85; just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 2.1 |
| element | Type TextElement; parent joining_screen_container; font fontgrid_title_gh3; Text "JOINING GAME"; pos (640, 340); scale 1; just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1; rot_angle 0 |
| element | Type TextElement; id dots_text; parent <id>; font fontgrid_title_gh3; Text ""; pos ( <width> * (1, 0) + (5, 15) ); scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |
| RunScriptOnScreenElement | id dots_text animate_dots; params { id = dots_text } |

#### `create_joining_screen`

| Call | Values |
| --- | --- |
| element | Type containerelement; id joining_screen_container; parent root_window; pos (0, 0) |
| backdrop | texture Venue_BG |
| element | Type TextElement; parent joining_screen_container; font fontgrid_title_gh3; Text 'JOINING GAME'; pos (640, 340); scale 2; just [center, center]; rgba [210, 210, 210, 250]; z_priority 2; rot_angle 0; shadow_offs (5, 5); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; id joining_dots_text; parent joining_screen_container; font text_a5; Text ''; pos (640, 450); scale 2; just [left, top]; rgba [210, 210, 210, 250]; z_priority 2; shadow_offs (5, 5); shadow_rgba [0, 0, 0, 255]; shadow |
| RunScriptOnScreenElement | id joining_dots_text animate_dots; params { id = joining_dots_text } |

### menu_net_leaderboards.qb


#### `create_leaderboard_groups_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id online_menu_ui_container; parent root_window; pos (0, 0) |
| element | Type vscrollingmenu; id <menu_id>; parent online_menu_ui_container; pos (640, 217); dims (256, 350); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (128, 0); dims (256, 350); just [center, top]; internal_just [center, center]; padding_scale 1; exclusive_device 0 |
| backdrop | texture Online_Background |
| element | Type SpriteElement; id online_frame_crown; parent online_menu_ui_container; texture online_frame_crown; pos (642, 47); dims (192, 96); just [center, top]; z_priority 3 |
| element | Type SpriteElement; id online_title_bar; parent online_menu_ui_container; texture Char_Select_Frame_BG2; pos (640, 233); dims (268, 128); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 3 |
| sprite | id online_highlight; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (632, 0) ); dims (288, 40); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex hilite_bar_01 |
| sprite | id online_bookend1; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (502, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend; flip_v |
| sprite | id online_bookend2; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (774, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend |
| element | Type TextElement; parent online_menu_ui_container; font text_a4; Text <menu_title>; pos (640, 131); scale (0.65000004, 0.75); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z_priority 3 |
| element | Type TextElement; parent online_menu_ui_container; font fontgrid_title_gh3; Text <menu_subtitle>; pos (640, 215); scale (0.65000004, 0.8); just [center, top]; rgba online_dark_purple (= [70, 40, 70, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "INDIVIDUAL SONGS"; scale (0.63, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "SINGLE PLAYER"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "MULTIPLAYER"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |

#### `create_leaderboard_group_listing_menu`

| Call | Values |
| --- | --- |
| backdrop | texture Online_Background |
| element | Type containerelement; id leaderboard_group_cont; parent root_window; pos <pos>; just [left, top]; z_priority <z_priority> |
| sprite | id online_frame_crown; parent cont_id (= <id>); pos (300, -60); dims (192, 96); just [center, top]; z 3; tex online_frame_crown |
| element | Type TextElement; id joe_temp_id; parent cont_id (= <id>); font fontgrid_title_gh3; Text "LEADERBOARDS"; pos (300, 36); scale (0.85, 1); just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 3 |
| element | Type vscrollingmenu; id leaderboard_group_scrolling_menu; parent cont_id (= <id>); pos (20, 100); dims (20, 420); just [left, top] |
| element | Type vmenu; id leaderboard_group_vmenu; parent menu_id (= <id>); just [left, top]; internal_just [center, center]; exclusive_device 0 |

#### `leaderboard_group_add_item`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent <parent>; just [left, top]; exclusive_device 0 |
| element | Type TextElement; parent cont_id (= <id>); font text_a4; Text Text (= "null"); pos (20, 0); scale 0.6; just [left, top]; rgba color (= online_light_blue (= [180, 230, 250, 250])); local_id the_text |
| SetScreenElementProps | id <id>; pos ( ( ( <menu_width> - text_width (= <width>) ) / 2 ) * (1, 0) + (0, -7) ) |
| SetScreenElementProps | id cont_id (= <id>); dims ( ( entry_height (= <height>) ) * (0, 1) + (10, 0) ) |
| element | Type SpriteElement; parent cont_id (= <id>); texture hilite_bar_01; just [left, top]; rgba bg_color (= [0, 0, 0, 255]); alpha 1; local_id bar |
| element | Type SpriteElement; parent cont_id (= <id>); texture character_hub_hilite_bookend; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; local_id bar_left; flip_v |
| SetScreenElementProps | id id (= id (= <id>)); pos ( bar_pos (= <pos>) - (1, 0) * end_width (= <width>) + back_nudge (= (0, 0)) ); preserve_flip |
| element | Type SpriteElement; parent cont_id (= <id>); texture character_hub_hilite_bookend; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; local_id bar_right |
| SetScreenElementProps | id id (= id (= id (= <id>))); pos ( bar_pos (= <pos>) + (1, 0) * <menu_width> - (0, 0) ) |

#### `leaderboard_group_item_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { <ObjID> child = the_text }; rgba online_dark_purple (= [70, 40, 70, 250]) |
| SetScreenElementProps | id { <ObjID> child = bar }; rgba online_light_blue (= [180, 230, 250, 250]) |
| SetScreenElementProps | id { <ObjID> child = bar_left }; alpha 1; preserve_flip |
| SetScreenElementProps | id { <ObjID> child = bar_right }; alpha 1 |

#### `leaderboard_group_item_unfocus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { <ObjID> child = the_text }; rgba online_light_blue (= [180, 230, 250, 250]) |
| SetScreenElementProps | id { <ObjID> child = bar }; rgba <orig_bg_color> |
| SetScreenElementProps | id { <ObjID> child = bar_left }; alpha 0; preserve_flip |
| SetScreenElementProps | id { <ObjID> child = bar_right }; alpha 0 |

#### `create_leaderboard_menu`

| Call | Values |
| --- | --- |
| backdrop | texture Online_Background |

#### `create_leaderboard_loading_bar`

| Call | Values |
| --- | --- |
| element | Type containerelement; id net_leaderboards_loading_cont; parent root_window; pos (570, 280); just [left, top]; z_priority 1500 |
| element | Type TextElement; id leaderboard_loading_text_id; parent cont_id (= <id>); font text_a4; Text "Loading"; just [left, top]; rgba online_medium_blue (= [35, 130, 175, 250]); alpha 0 |
| RunScriptOnScreenElement | id leaderboard_loading_text_id leaderboard_loading_bar_animate |
| RunScriptOnScreenElement | id cont_id (= <id>) leaderbaord_loading_timeout_script |

#### `add_leaderboard_rows_to_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id arrow_down; rgba online_light_blue (= [180, 230, 250, 250]) |
| SetScreenElementProps | id arrow_up; rgba online_light_blue (= [180, 230, 250, 250]); flip_h |
| SetScreenElementProps | id { <leaderboard_entry> child = the_text }; Text "-" |

#### `new_leaderboard_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id leaderboard_container; parent root_window; pos (-10, 0); just [left, top] |
| element | Type TextElement; parent anchor_id (= <id>); font fontgrid_title_gh3; Text <header_text>; pos (650, 88); scale (0.8, 1); just [center, top]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 10; override_encoded_alpha |
| element | Type containerelement; parent anchor_id (= <id>); pos (270, 270); dims (200, 200); just [left, top] |
| element | Type SpriteElement; id net_leaderboard_icon; parent my_rank_cont (= <id>); texture online_icon_player; pos (100, 0); scale 1.5; just [center, top]; z_priority 10 |
| element | Type TextElement; id leaderboard_your_rank; parent my_rank_cont (= <id>); font text_a4; Text rank (= ( <my_data> [0] )); pos (100, 75); scale (0.5, 0.7); just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); alpha 1; z_priority 20 |
| element | Type TextElement; id leaderboard_your_gamertag; parent my_rank_cont (= <id>); font text_a4; Text <name>; pos (100, 142); scale (0.6, 0.8); just [center, right]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 20 |
| element | Type TextElement; id leaderboard_your_score; parent my_rank_cont (= <id>); font text_a4; Text score (= ( <my_data> [2] )); pos (100, 140); scale (0.5, 0.7); just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); alpha 1; z_priority 20; tags { degub_me } |
| element | Type SpriteElement; id arrow_up; parent anchor_id (= <id>); texture Online_Arrow; pos (750, 195); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 20 |
| element | Type SpriteElement; id arrow_down; parent anchor_id (= <id>); texture Online_Arrow; pos (750, 590); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 20 |
| element | Type vscrollingmenu; id gamertag_scrolling_menu; parent leaderboard_container; pos (580, 210); dims (400, 480); just [left, top]; internal_just [left, top] |
| element | Type vmenu; id gamertag_vmenu; parent gamertag_scrolling_menu; just [left, top]; internal_just [left, top]; exclusive_device 0; dont_allow_wrap |
| element | Type containerelement; id <leaderboard_entry>; parent gamertag_vmenu; dims (30, 35); exclusive_device 0 |
| element | Type TextElement; id <leaderboard_rank>; parent cont_id (= <id>); font text_a4; Text "-"; pos ( text_offset (= (-80, 0)) + (1, 0) * column_pos (= <column_pos>) [0] ); scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10; local_id rank |
| element | Type TextElement; id <leaderboard_name>; parent cont_id (= <id>); font text_a4; Text "-"; pos ( text_offset (= (-80, 0)) + (1, 0) * column_pos (= <column_pos>) [1] ); scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10; local_id the_text |
| element | Type TextElement; id <leaderboard_score>; parent cont_id (= <id>); font text_a4; Text "-"; pos ( text_offset (= (-80, 0)) + (1, 0) * column_pos (= <column_pos>) [2] ); scale 0.65000004; just [right, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10; local_id score; block_events |
| element | Type TextElement; id <leaderboard_difficulty>; parent cont_id (= <id>); font text_a4; Text "-"; pos ( text_offset (= (-80, 0)) + (1, 0) * column_pos (= <column_pos>) [3] ); scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10; local_id difficulty; block_events |
| element | Type SpriteElement; parent cont_id (= <id>); texture hilite_bar_01; pos (-85, 5); just [left, top]; rgba bg_color (= [128, 128, 128, 100]); z_priority 5; local_id bg_bar |
| element | Type SpriteElement; parent cont_id (= <id>); texture character_hub_hilite_bookend; pos (-120, 5); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 5; local_id bg_bar_left; flip_v |
| element | Type SpriteElement; parent cont_id (= <id>); texture character_hub_hilite_bookend; pos (410, 5); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 5; local_id bg_bar_right |

#### `create_leaderboard_headers`

| Call | Values |
| --- | --- |
| element | Type containerelement; id leaderboard_column_header_cont; parent <parent>; pos <pos>; just [left, top] |
| element | Type SpriteElement; id leaderboard_header_bg; parent cont_id (= <id>); texture store_frame_bottom_bg; pos (-55, -14); just [left, top]; rgba online_dark_purple (= [70, 40, 70, 250]) |
| element | Type TextElement; parent cont_id (= <id>); font text_a4; Text ( <headers> [0] ); pos ( (-35, 0) + (1, 0) * <column_pos> [0] ); scale <text_scale>; just [left, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 10 |
| element | Type TextElement; parent cont_id (= <id>); font text_a4; Text ( <headers> [1] ); pos ( (1, 0) * <column_pos> [1] ); scale <text_scale>; just [left, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 10 |
| element | Type TextElement; parent cont_id (= <id>); font text_a4; Text ( <headers> [2] ); pos ( (1, 0) * <column_pos> [2] ); scale <text_scale>; just [right, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 10 |

#### `leaderboard_custom_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { <ObjID> child = rank } |
| SetScreenElementProps | id { <ObjID> child = the_text } |
| SetScreenElementProps | id { <ObjID> child = score } |
| SetScreenElementProps | id { <ObjID> child = difficulty } |
| SetScreenElementProps | id { <ObjID> child = bg_bar } |
| SetScreenElementProps | id { <ObjID> child = bg_bar_right } |
| SetScreenElementProps | id { <ObjID> child = bg_bar_left } |

#### `leaderboard_custom_unfocus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { <ObjID> child = rank } |
| SetScreenElementProps | id { <ObjID> child = the_text } |
| SetScreenElementProps | id { <ObjID> child = score } |
| SetScreenElementProps | id { <ObjID> child = difficulty } |
| SetScreenElementProps | id { <ObjID> child = bg_bar } |
| SetScreenElementProps | id { <ObjID> child = bg_bar_right } |
| SetScreenElementProps | id { <ObjID> child = bg_bar_left } |

#### `leaderboard_scroll`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id arrow_down; rgba online_dark_purple (= [70, 40, 70, 250]) |
| SetScreenElementProps | id arrow_up; rgba online_dark_purple (= [70, 40, 70, 250]); flip_h |

#### `create_leaderboard_filter_dialog`

| Call | Values |
| --- | --- |
| element | Type containerelement; id leaderboard_filter_container; parent root_window; pos (0, 0) |
| element | Type vscrollingmenu; id <menu_id>; parent leaderboard_filter_container; pos (640, 290); dims (500, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (205, 0); dims (500, 480); just [center, top]; internal_just [left, top]; exclusive_device 0 |
| sprite | id leaderboard_filter_frame_crown; parent leaderboard_filter_container; pos (640, 42); dims (256, 105); just [center, top]; z 3; tex online_frame_crown |
| element | Type TextElement; parent leaderboard_filter_container; font fontgrid_title_gh3; Text "LEADERBOARD FILTERS"; pos (640, 153); scale 0.85; just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 100 |
| element | Type TextElement; id search; parent <vmenu_id>; font fontgrid_title_gh3; Text "SEARCH FOR:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100; exclusive_device 0 |
| element | Type vmenu; id search_vmenu_id (= leaderboard_search_filter); parent search; pos (550, 0); just [left, top]; internal_just [left, top]; exclusive_device 0 |
| element | Type TextElement; id search_text_id (= leaderboard_search_type); parent search_vmenu_id (= leaderboard_search_filter); font fontgrid_title_gh3; Text ( FilterTypes . search . values [( LeaderboardSearchValue )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type TextElement; id lb_difficulty; parent <vmenu_id>; font fontgrid_title_gh3; Text "DIFFICULTY:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100; exclusive_device 0 |
| element | Type vmenu; id difficulty_vmenu_id (= difficulty_selection); parent lb_difficulty; pos (550, 0); just [left, top]; internal_just [left, top]; exclusive_device 0 |
| element | Type TextElement; id difficulty_text_id (= lb_difficulty_selection_text); parent difficulty_vmenu_id (= difficulty_selection); font fontgrid_title_gh3; Text ( FilterTypes . lb_diff . values [( LeaderboardDiffValue )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type TextElement; id song_type; parent <vmenu_id>; font fontgrid_title_gh3; Text "SEARCH FOR:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100; exclusive_device 0 |
| element | Type vmenu; id song_vmenu_id (= song_selection); parent song_type; pos (550, 0); just [left, top]; internal_just [left, top]; exclusive_device 0 |
| element | Type TextElement; id song_text_id (= song_selection_text); parent song_vmenu_id (= song_selection); font fontgrid_title_gh3; Text ( FilterTypes . song_type . values [( LeaderboardSongTypeValue )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100 |
| element | Type TextElement; id submit_selection; parent <vmenu_id>; font fontgrid_title_gh3; Text "DONE"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100; exclusive_device 0 |

#### `create_blue_bg`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <id>; parent <parent>; pos <pos>; just [left, top]; z_priority <z_priority> |
| sprite | parent cont_id (= <id>); pos (0, 0); just [left, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z_priority base_z (= <z_priority>); tex window_frame_cap |
| sprite | parent cont_id (= <id>); pos (0, 0); just [left, top]; rgba <bg_fill_color>; z_priority base_z (= <z_priority>); tex window_fill_cap |
| sprite | parent cont_id (= <id>); pos middle_pos (= ( top_pos (= (0, 0)) + <height> * (0, 1) )); just [left, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z_priority base_z (= <z_priority>) flip_h; tex window_frame_body_tall |
| sprite | parent cont_id (= <id>); pos middle_pos (= ( top_pos (= (0, 0)) + <height> * (0, 1) )); just [left, top]; rgba <bg_fill_color>; z_priority base_z (= <z_priority>) flip_h; tex window_fill_body_large |
| sprite | parent cont_id (= <id>); pos bottom_pos (= ( middle_pos (= ( top_pos (= (0, 0)) + <height> * (0, 1) )) + <height> * (0, 1) )); just [left, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z_priority base_z (= <z_priority>) flip_h; tex window_frame_cap |
| sprite | parent cont_id (= <id>); pos bottom_pos (= ( middle_pos (= ( top_pos (= (0, 0)) + <height> * (0, 1) )) + <height> * (0, 1) )); just [left, top]; rgba <bg_fill_color>; z_priority base_z (= <z_priority>) flip_h; tex window_fill_cap |
| SetScreenElementProps | id cont_id (= <id>); dims cont_dims (= ( bottom_pos (= ( middle_pos (= ( top_pos (= (0, 0)) + <height> * (0, 1) )) + <height> * (0, 1) )) + (1, 0) * <width> + (0, 1) * <height> )) |

#### `hide_unhide_current_leaderboard`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id leaderboard_container; alpha 1 |

### menu_net_main.qb


#### `create_online_main_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id main_menu_anchor; parent root_window; pos (0, 0) |
| element | Type vscrollingmenu; id <menu_id>; parent main_menu_anchor; pos (470, 185); dims (400, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (47.5, 0); dims (400, 480); just [left, top]; internal_just [center, top]; exclusive_device 0 |
| element | Type containerelement; id online_main_menu_container; parent main_menu_anchor; pos (0, 0) |
| element | Type containerelement; id online_main_menu_text_container; parent online_main_menu_container; pos (0, 0) |
| element | Type containerelement; id online_info_pane_container; parent main_menu_anchor; pos (0, 0) |
| element | Type containerelement; id online_info_pane_text_container; parent online_info_pane_container; pos (0, 0) |
| backdrop | texture Online_Background |
| element | Type containerelement; id online_main_menu_frame_container; parent online_main_menu_container; pos (0, 0); alpha 0 |
| element | Type SpriteElement; id online_frame_crown; parent online_main_menu_frame_container; texture online_frame_crown; pos (640, 34); dims (256, 105); just [center, top]; z_priority 3 |
| element | Type containerelement; id online_info_pane_frame_container; parent online_info_pane_container; pos (0, 0) |
| element | Type TextElement; id online_title; parent online_main_menu_text_container; font fontgrid_title_gh3; Text <menu_title_xenon>; pos (470, 125); scale 1.2; just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 4; shadow_offs (5, 5); shadow |
| element | Type TextElement; id online_title; parent online_main_menu_text_container; font fontgrid_title_gh3; Text <menu_title_ps3>; pos (470, 125); scale 1.2; just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 4; shadow_offs (5, 5); shadow |
| SetScreenElementProps | id <id>; scale 1 |
| element | Type textblockelement; id help_info_text_block; parent online_info_pane_text_container; font text_a4; Text ( info_text [0] ); pos (910, 326); dims (320, 340); scale (0.75, 0.65000004); just [center, center]; internal_just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 6 |
| element | Type windowelement; id motd_ticker_window; parent main_menu_anchor; pos (0, 590); dims (1280, 40); just [left, top] |
| element | Type SpriteElement; parent motd_ticker_window; texture white; pos (0, 0); dims (1280, 40); just [left, top]; rgba g_menu_colors.online_fill_rgba (= [10, 0, 30, 170]) |
| element | Type textblockelement; id motd_ticker_text_block; parent motd_ticker_window; font text_a4; Text ""; pos (1280, 0); dims (1280, 64); scale (0.65000004, 0.55); just [left, top]; internal_just [left, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 100; line_spacing 1; allow_expansion |
| element | Type textblockelement; parent online_info_pane_container; font text_a4; Text "Chat is disabled on your PLAYSTATION®Network account due to parental control restrictions."; pos (640, 530); dims (1500, 120); scale (0.55, 0.55); just [center, top]; internal_just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 6 |

#### `scroll_motd_ticker`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent motd_ticker_window; font motd_font (= text_a4); Text " "; scale (0.65000004, 0.55) |
| element | Type TextElement; id <motd_ticker_text>; parent motd_ticker_window; font text_a4; Text <uppercasestring>; scale (0.65000004, 0.55); just [left, top]; internal_just [left, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 100; override_encoded_alpha |

#### `scroll_motd_each_line`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; pos <end_pos>; time <scroll_time> |

#### `online_menu_select_website`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id gh_link_container DoScreenElementMorph; params { id = gh_link_container alpha = 1 time = 0.2 } |

#### `online_menu_unselect_website`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id gh_link_container DoScreenElementMorph; params { id = gh_link_container alpha = 0 time = 0.2 } |

#### `create_link_text`

| Call | Values |
| --- | --- |
| element | Type containerelement; id gh_link_container; parent online_main_menu_container; pos (40, 42); scale 0.95 |
| element | Type vscrollingmenu; id ghlink; parent gh_link_container; pos (320, 200); dims (400, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id ghlink_vmenu; parent ghlink; pos (0, 0); dims (400, 480); just [left, top]; internal_just [center, top]; exclusive_device 0 |
| element | Type TextElement; id gh_link_title; parent gh_link_container; font fontgrid_title_gh3; Text "WWW.GUITARHERO.COM"; pos (630, 111); scale 1.05; just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 4 |
| element | Type textblockelement; parent gh_link_container; font text_a4; Text "Ready to Be a Guitar Hero? / Here's how to link your stats to the web community:"; pos (630, 160); dims (950, 200); scale (0.75, 0.75); just [center, top]; internal_just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 6 |
| element | Type textblockelement; parent gh_link_container; font text_a4; Text "- Go to www.guitarhero.com / - Create a New Account or Log in / - Click 'Link Account' / - Enter the following VIP Passcode"; pos (660, 240); dims (1010, 600); scale (0.75, 0.75); just [center, top]; internal_just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 6 |
| element | Type TextElement; parent gh_link_container; font text_a3; Text <vip_code>; pos (630, 410); scale 1.25; just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 6; font_spacing 5 |
| element | Type textblockelement; parent gh_link_container; font text_a4; Text "On the web you can personalize your profile, browse leaderboards, jam with an online band, collect groupies, and rock out in tournaments!"; pos (638, 460); dims (950, 600); scale (0.75, 0.75); just [center, top]; internal_just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 6 |
| RunScriptOnScreenElement | id gh_link_container DoScreenElementMorph; params { id = gh_link_container alpha = 0 } |

#### `online_menu_select_motd`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id motd_container DoScreenElementMorph; params { id = motd_container alpha = 1 time = 0.2 } |

#### `online_menu_unselect_motd`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id motd_container DoScreenElementMorph; params { id = motd_container alpha = 0 time = 0.2 } |

#### `create_motd_text`

| Call | Values |
| --- | --- |
| element | Type containerelement; id motd_container; parent online_info_pane_container; pos (0, 0) |
| element | Type vscrollingmenu; id motd_scroller; parent motd_container; pos (640, 0); dims (400, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id motd_vmenu; parent motd_scroller; pos (0, 0); dims (400, 480); just [left, top]; internal_just [center, top]; exclusive_device 0 |
| element | Type TextElement; id gh_link_title; parent motd_container; font fontgrid_title_gh3; Text "MESSAGE OF THE DAY"; pos (640, 160); scale 0.85; just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |
| element | Type windowelement; id motd_info_scroll_window; parent motd_container; pos (633, 220); dims (500, 300); just [center, top] |
| element | Type textblockelement; id motd_info_text_block; parent motd_info_scroll_window; font text_a4; Text message_of_the_day (= ); pos (245, 0); dims (670, 1500); scale (0.75, 0.55); just [center, top]; internal_just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 100; line_spacing 1 |

#### `scroll_motd_info`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id this_id (= <id>); pos (0, -1000); time <scroll_time> |
| SetScreenElementProps | id this_id (= <id>); pos <pos> |
| DoMorph | id <arg> this_id; alpha 0; time 0.2 |
| DoMorph | id <arg> this_id; alpha 1; time 0.2 |

#### `translate_and_scale_online_menu`

| Call | Values |
| --- | --- |
| DoMorph | id motd_ticker_window; alpha 0; time 0.3 |
| DoMorph | id ( mnm_frame_id ); alpha 1; time 0.3 |
| DoMorph | id ( mnm_frame_id ); alpha 0; time 0.3 |
| DoMorph | id motd_ticker_window; alpha 1; time 0.3 |

#### `hide_unhide_menu_elements`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id <id>; alpha 0; time <time> |
| RunScriptOnScreenElement | id <id>; alpha 1; time <time> |

#### `net_add_item_to_main_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent <vmenu>; dims (100, 50) |
| element | Type SpriteElement; parent menu_item_container (= <id>); texture hilite_bar_01; pos (0, 15); dims (450, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 3; local_id highlightbar |
| element | Type SpriteElement; parent menu_item_container (= <id>); texture character_hub_hilite_bookend; pos (-225, 15); dims (30, 40); just [right, center]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 3; local_id left_bookend; flip_v |
| element | Type SpriteElement; parent menu_item_container (= <id>); texture character_hub_hilite_bookend; pos (225, 15); dims (30, 40); just [left, center]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 3; local_id right_bookend |
| element | Type TextElement; parent menu_item_container (= <id>); font fontgrid_title_gh3; Text <Text>; scale 0.75; just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4; shadow_offs (2, 2); local_id Text; shadow |
| SetScreenElementProps | id <id>; scale 1 |

#### `net_main_menu_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { <ObjID> child = highlightbar }; alpha 1 |
| SetScreenElementProps | id { <ObjID> child = left_bookend }; alpha 1; preserve_flip |
| SetScreenElementProps | id { <ObjID> child = right_bookend }; alpha 1 |
| SetScreenElementProps | id { <ObjID> child = Text }; rgba online_dark_purple (= [70, 40, 70, 250]); shadow_rgba online_light_blue (= [180, 230, 250, 250]) |

#### `net_main_menu_unfocus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { <ObjID> child = highlightbar }; alpha 0 |
| SetScreenElementProps | id { <ObjID> child = left_bookend }; alpha 0; preserve_flip |
| SetScreenElementProps | id { <ObjID> child = right_bookend }; alpha 0 |
| SetScreenElementProps | id { <ObjID> child = Text }; rgba online_light_blue (= [180, 230, 250, 250]); shadow_rgba [0, 0, 0, 255] |

### menu_net_matchtype.qb


#### `create_mp_select_match_type_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id online_menu_ui_container; parent root_window; pos (0, 0) |
| element | Type vscrollingmenu; id <menu_id>; parent online_menu_ui_container; pos (640, 217); dims (256, 350); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (128, 0); dims (256, 350); just [center, top]; internal_just [center, center]; padding_scale 1; exclusive_device 0 |
| backdrop | texture Online_Background |
| element | Type SpriteElement; id online_frame_crown; parent online_menu_ui_container; texture online_frame_crown; pos (642, 47); dims (192, 96); just [center, top]; z_priority 3 |
| element | Type SpriteElement; id online_title_bar; parent online_menu_ui_container; texture Char_Select_Frame_BG2; pos (640, 233); dims (268, 128); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 3 |
| sprite | id online_highlight; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (632, 0) ); dims (288, 40); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex hilite_bar_01 |
| sprite | id online_bookend1; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (470, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend; flip_v |
| sprite | id online_bookend2; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (806, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend |
| element | Type TextElement; parent online_menu_ui_container; font text_a4; Text <menu_title>; pos (640, 131); scale (0.65000004, 0.75); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z_priority 3 |
| element | Type TextElement; parent online_menu_ui_container; font fontgrid_title_gh3; Text <menu_subtitle>; pos (640, 215); scale (0.65000004, 0.8); just [center, top]; rgba online_dark_purple (= [70, 40, 70, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "PLAYER MATCH"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "RANKED MATCH"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |

### menu_net_newspaper.qb


#### `np_net_create_options_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id newspaper_scroll; pos <pos> |
| text | id np_option_0; parent newspaper_container; font <menu_font> noshadow; Text "CONTINUE"; pos ( ( g_np_option_props [0] . pos ) + menu_offset (= (0, 0)) + (0, 13) ); scale (0.85, 0.7); rot ( g_np_option_props [0] . rot ) |
| SetScreenElementProps | id <id>; font_spacing 2; space_spacing 4 |
| sprite | id ss_menu_hilite_id; parent newspaper_container; pos ( ( g_np_option_props [0] . pos ) + ( g_np_option_props [0] . offset ) + menu_offset (= (0, 0)) ); dims (320, 40); rgba ss_hilite_color (= g_ss_metal_dk (= [44, 26, 14, 255])); z 1; rot_angle ( ( g_np_option_props [g_np_options_index] . rot ) + 0.5 ); tex Song_Summary_Menu_Hilite |
| sprite | id ss_menu_icon_id; parent newspaper_container; pos ( ( g_np_option_props [0] . pos ) + ( g_np_option_props [0] . offset ) + ( g_np_menu_icon_offset ) + menu_offset (= (0, 0)) ); dims (80, 80); z 3; rot_angle ( g_np_option_props [g_np_options_index] . rot ); tex ss_menu_icon (= Song_Summary_Menu_Icon_metalworld) |
| element | Type TextElement; parent newspaper_vmenu; font <menu_font> |

#### `net_np_ready_for_next_song`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | player <player> |

#### `net_np_create_timer`

| Call | Values |
| --- | --- |
| element | Type containerelement; id net_timer_container; parent root_window; pos (350, 210); just [left, top]; z_priority 3.1 |
| element | Type TextElement; id timer_text; parent net_timer_container; font text_a4; Text "20"; pos (640, 341); scale (1.75, 1.75); just [center, center]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z_priority 8.1 |
| RunScriptOnScreenElement | id text_id (= <id>) np_timer_countdown |

#### `do_tie_breaker_selection`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id tb_text; Text <final_song_text> |

### menu_net_num_songs.qb


#### `create_select_num_songs_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id online_menu_ui_container; parent root_window; pos (0, 0) |
| element | Type vscrollingmenu; id <menu_id>; parent online_menu_ui_container; pos (640, 257); dims (256, 350); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (128, 0); dims (256, 350); just [center, top]; internal_just [center, center]; padding_scale 1; exclusive_device 0 |
| backdrop | texture Online_Background |
| element | Type SpriteElement; id online_frame_crown; parent online_menu_ui_container; texture online_frame_crown; pos (642, 47); dims (192, 96); just [center, top]; z_priority 3 |
| element | Type SpriteElement; id online_title_bar; parent online_menu_ui_container; texture Char_Select_Frame_BG2; pos (640, 233); dims (268, 128); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 3 |
| sprite | id online_highlight; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (632, 0) ); dims (288, 40); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex hilite_bar_01 |
| sprite | id online_bookend1; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (502, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend; flip_v |
| sprite | id online_bookend2; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (774, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend |
| element | Type TextElement; parent online_menu_ui_container; font text_a4; Text <menu_title>; pos (640, 131); scale (0.65000004, 0.75); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z_priority 3 |
| element | Type TextElement; parent online_menu_ui_container; font fontgrid_title_gh3; Text <menu_subtitle>; pos (640, 215); scale (0.65000004, 0.8); just [center, top]; rgba online_dark_purple (= [70, 40, 70, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "1"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text <option_text_num3>; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text <option_text_num5>; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text <option_text_num7>; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |

### menu_net_options.qb


#### `create_online_options_menu`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id <menu_id>; parent root_window; pos (640, 257); dims (256, 350); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (120, 0); dims (256, 350); just [center, top]; internal_just [center, center]; padding_scale 1.5; exclusive_device 0 |
| backdrop | texture Online_Background |
| element | Type containerelement; id online_menu_ui_container; parent root_window; pos (0, 0) |
| sprite | id online_frame_crown; parent online_menu_ui_container; pos (640, 27); dims (192, 96); just [center, top]; z 3; tex online_frame_crown |
| sprite | id online_menu_box_top; parent online_menu_ui_container; pos (640, 75); dims (256, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 2; tex window_frame_cap |
| sprite | id online_menu_box_top_fill; parent online_menu_ui_container; pos (640, 75); dims (256, 64); just [center, top]; rgba [0, 0, 0, 200]; z 2; tex window_fill_cap |
| sprite | id online_menu_box_body; parent online_menu_ui_container; pos (640, 139); dims (256, 432); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 2; tex window_frame_body_tall; flip_h |
| sprite | id online_menu_box_body_fill; parent online_menu_ui_container; pos (640, 139); dims (256, 432); just [center, top]; rgba [0, 0, 0, 200]; z 2; tex window_fill_body_large; flip_h |
| sprite | id online_menu_box_bottom; parent online_menu_ui_container; pos (640, 571); dims (256, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 2; tex window_frame_cap; flip_h |
| sprite | id online_menu_box_bottom_fill; parent online_menu_ui_container; pos (640, 571); dims (256, 64); just [center, top]; rgba [0, 0, 0, 200]; z 2; tex window_fill_cap; flip_h |
| sprite | id online_title_bar; parent online_menu_ui_container; pos (640, 203); dims (256, 128); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex store_frame_bottom_bg |
| sprite | id online_highlight; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (632, 0) ); dims (256, 40); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex hilite_bar_01 |
| sprite | id online_bookend1; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (502, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend; flip_v |
| sprite | id online_bookend2; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (774, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend |
| element | Type TextElement; parent online_menu_ui_container; font text_a4; Text <menu_title>; pos (640, 107); scale (0.65000004, 0.75); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z_priority 3 |
| element | Type TextElement; parent online_menu_ui_container; font fontgrid_title_gh3; Text <menu_subtitle>; pos (640, 190); scale (0.7, 0.75); just [center, top]; rgba online_dark_purple (= [70, 40, 70, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "QUICK MATCH OPTIONS"; scale (0.5, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "GAME OPTIONS"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |

#### `create_online_quickmatch_prefs`

| Call | Values |
| --- | --- |
| element | Type containerelement; id quickmatch_options_container; parent root_window; pos (0, 0) |
| element | Type vscrollingmenu; id <menu_id>; parent quickmatch_options_container; pos (640, 300); dims (500, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (205, 0); dims (500, 480); just [center, top]; internal_just [left, top]; exclusive_device 0 |
| backdrop | texture Online_Background |
| sprite | id online_frame_crown; parent quickmatch_options_container; pos (640, 42); dims (256, 105); just [center, top]; z 3; tex online_frame_crown |
| element | Type TextElement; parent quickmatch_options_container; font fontgrid_title_gh3; Text Title (= "QUICK MATCH: RANKED"); pos (640, 153); scale 0.85; just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 10 |
| element | Type TextElement; id game_mode (= p1_quickplay); parent <vmenu_id>; font fontgrid_title_gh3; Text "GAME MODE:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |
| element | Type vmenu; id game_mode_vmenu_id (= game_mode_selection); parent game_mode (= p1_quickplay); pos (550, 0); just [left, top]; internal_just [left, top] |
| element | Type TextElement; id game_mode_text_id (= game_mode_selection_text); parent game_mode_vmenu_id (= game_mode_selection); font fontgrid_title_gh3; Text ( FilterTypes . mode . values [( game_mode_global (= OptionsGameModeRanked (= 0)) )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |
| element | Type TextElement; id difficulty; parent <vmenu_id>; font fontgrid_title_gh3; Text "DIFFICULTY:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |
| element | Type vmenu; id difficulty_vmenu_id (= difficulty_selection); parent difficulty; pos (550, 0); just [left, top]; internal_just [left, top] |
| element | Type TextElement; id difficulty_text_id (= difficulty_selection_text); parent difficulty_vmenu_id (= difficulty_selection); font fontgrid_title_gh3; Text ( FilterTypes . diff . values [( difficulty_global (= OptionsDifficultyRanked (= 0)) )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |
| element | Type TextElement; id number_of_songs; parent <vmenu_id>; font fontgrid_title_gh3; Text "NUMBER OF SONGS:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |
| element | Type vmenu; id num_songs_vmenu_id (= number_of_songs_selection); parent number_of_songs; pos (550, 0); just [left, top]; internal_just [left, top] |
| element | Type TextElement; id num_songs_text_id (= number_of_songs_selection_text); parent num_songs_vmenu_id (= number_of_songs_selection); font fontgrid_title_gh3; Text Text (= ( FilterTypes . num_songs . values [( num_songs_global (= OptionsNumSongsRanked (= 0)) )] )); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |
| element | Type TextElement; id submit_selection; parent <vmenu_id>; font fontgrid_title_gh3; Text "DONE"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |

#### `create_online_player_prefs`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id <menu_id>; parent root_window; pos (640, 330); dims (500, 480); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (250, 0); dims (500, 480); just [center, top]; internal_just [left, top]; exclusive_device 0 |
| backdrop | texture Online_Background |
| element | Type containerelement; id player_options_container; parent root_window; pos (0, 0) |
| sprite | id online_frame_crown; parent player_options_container; pos (640, 42); dims (256, 105); just [center, top]; z 3; tex online_frame_crown |
| element | Type TextElement; parent player_options_container; font fontgrid_title_gh3; Text "GAME OPTIONS"; pos (640, 153); scale 0.85; just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 10 |
| element | Type TextElement; id highway_layout; parent <vmenu_id>; font fontgrid_title_gh3; Text "HIGHWAY LAYOUT:"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |
| element | Type vmenu; id highway_layout_vmenu_id (= highway_layout_selection); parent highway_layout; pos (500, 0); just [left, top]; internal_just [left, top] |
| element | Type TextElement; id highway_layout_text_id (= highway_layout_selection_text); parent highway_layout_vmenu_id (= highway_layout_selection); font fontgrid_title_gh3; Text ( FilterTypes . vport . values [( OptionsHighwayValue )] ); scale 1; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |
| element | Type TextElement; id submit_selection; parent <vmenu_id>; font fontgrid_title_gh3; Text "DONE"; scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 10 |

### menu_net_privatematch.qb


#### `create_select_private_match_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id online_menu_ui_container; parent root_window; pos (0, 0) |
| element | Type vscrollingmenu; id <menu_id>; parent online_menu_ui_container; pos (640, 217); dims (256, 350); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (128, 0); dims (256, 350); just [center, top]; internal_just [center, center]; padding_scale 1; exclusive_device 0 |
| backdrop | texture Online_Background |
| element | Type SpriteElement; id online_frame_crown; parent online_menu_ui_container; texture online_frame_crown; pos (642, 47); dims (192, 96); just [center, top]; z_priority 3 |
| element | Type SpriteElement; id online_title_bar; parent online_menu_ui_container; texture Char_Select_Frame_BG2; pos (640, 233); dims (268, 128); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 3 |
| sprite | id online_highlight; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (632, 0) ); dims (288, 40); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex hilite_bar_01 |
| sprite | id online_bookend1; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (502, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend; flip_v |
| sprite | id online_bookend2; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (774, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend |
| element | Type TextElement; parent online_menu_ui_container; font text_a4; Text <menu_title>; pos (640, 131); scale (0.65000004, 0.75); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z_priority 3 |
| element | Type TextElement; parent online_menu_ui_container; font fontgrid_title_gh3; Text <menu_subtitle>; pos (640, 215); scale (0.65000004, 0.8); just [center, top]; rgba online_dark_purple (= [70, 40, 70, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "NO"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "YES"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |

### menu_net_quickmatch.qb


#### `create_quickmatch_searching_dialog`

| Call | Values |
| --- | --- |
| menu | menu_pos (275, 200); scrollid menu_id (= quickmatch_searching_dialog_menu); vmenuid vmenu_id (= quickmatch_searching_dialog_vmenu); use_backdrop 1 |
| element | Type TextElement; parent vmenu_id (= quickmatch_searching_dialog_vmenu); font text_a1; Text "Xbox LIVE"; scale 0.5; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100; block_events |
| element | Type TextElement; parent vmenu_id (= quickmatch_searching_dialog_vmenu); font text_a1; Text "PLAYSTATION®Network"; scale 0.5; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100; block_events |
| element | Type TextElement; parent vmenu_id (= quickmatch_searching_dialog_vmenu); font text_a1; Text "Finding sessions..."; scale 0.5; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100; block_events |
| element | Type TextElement; parent vmenu_id (= quickmatch_searching_dialog_vmenu); font text_a1; Text "CANCEL"; scale 0.5; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100 |

#### `create_quickmatch_create_match_dialog`

| Call | Values |
| --- | --- |
| menu | menu_pos (275, 200); scrollid menu_id (= quickmatch_create_match_dialog_menu); vmenuid vmenu_id (= quickmatch_create_match_dialog_vmenu); use_backdrop 1 |
| element | Type TextElement; parent vmenu_id (= quickmatch_create_match_dialog_vmenu); font text_a1; Text "Xbox LIVE"; scale 0.5; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100; block_events |
| element | Type TextElement; parent vmenu_id (= quickmatch_create_match_dialog_vmenu); font text_a1; Text "PLAYSTATION®Network"; scale 0.5; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100; block_events |
| element | Type TextElement; parent vmenu_id (= quickmatch_create_match_dialog_vmenu); font text_a1; Text "No sessions are available. Would you like to Create a Match?"; scale 0.5; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100; block_events |
| element | Type TextElement; parent vmenu_id (= quickmatch_create_match_dialog_vmenu); font text_a1; Text "CREATE MATCH"; scale 0.5; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100 |
| element | Type TextElement; parent vmenu_id (= quickmatch_create_match_dialog_vmenu); font text_a1; Text "CANCEL"; scale 0.5; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100 |

### menu_net_server_list.qb


#### `create_online_server_list`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id search_results_menu; parent root_window; pos (328, 272); dims (625, 300); just [left, top]; z_priority 1 |
| element | Type vmenu; id search_results_vmenu; parent search_results_menu; pos (0, 0); dims (625, 300); just [left, top]; internal_just [left, top] |
| backdrop | texture Online_Background |
| SetScreenElementProps | id search_results_vmenu disable_pad_handling |
| element | Type containerelement; id search_results_container; parent root_window; pos (0, 0) |
| sprite | id online_frame_crown; parent search_results_container; pos (640, 42); dims (256, 105); just [center, top]; z 2.1; tex online_frame_crown |
| element | Type TextElement; parent search_results_container; font fontgrid_title_gh3; Text title_text (= "QUICKMATCH"); pos (640, 153); scale 0.85; just [center, top]; rgba online_light_purple (= [190, 180, 205, 250]); z_priority 2.1 |
| sprite | id arrow_up; parent search_results_container; pos (640, 250); dims (44, 32); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 2.1; tex Online_Arrow; flip_h |
| sprite | id arrow_down; parent search_results_container; pos (640, 590); dims (44, 32); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 2.1; tex Online_Arrow |
| sprite | parent search_results_container; pos (325, 270); dims (625, 30); just [left, top]; rgba online_light_grey (= [75, 75, 75, 150]); z 2.1; tex white |
| sprite | parent search_results_container; pos (325, 330); dims (625, 30); just [left, top]; rgba online_light_grey (= [75, 75, 75, 150]); z 2.1; tex white |
| sprite | parent search_results_container; pos (325, 390); dims (625, 30); just [left, top]; rgba online_light_grey (= [75, 75, 75, 150]); z 2.1; tex white |
| sprite | parent search_results_container; pos (325, 450); dims (625, 30); just [left, top]; rgba online_light_grey (= [75, 75, 75, 150]); z 2.1; tex white |
| sprite | parent search_results_container; pos (325, 510); dims (625, 30); just [left, top]; rgba online_light_grey (= [75, 75, 75, 150]); z 2.1; tex white |
| element | Type TextElement; parent search_results_container; font fontgrid_title_gh3; Text "HOST"; pos (320, 210); scale (0.7, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |
| element | Type TextElement; parent search_results_container; font fontgrid_title_gh3; Text "NAME"; pos (320, 210); scale (0.7, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |
| element | Type TextElement; parent search_results_container; font fontgrid_title_gh3; Text "MODE"; pos (550, 210); scale (0.7, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |
| element | Type TextElement; parent search_results_container; font fontgrid_title_gh3; Text "SONGS"; pos (750, 210); scale (0.7, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |
| element | Type TextElement; parent search_results_container; font fontgrid_title_gh3; Text "SIGNAL"; pos (860, 210); scale (0.7, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |

#### `create_server_list_searching_dialog`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id <menu_id>; parent search_results_container; pos (328, 450); dims (625, 300); just [left, top]; z_priority 2.1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (0, 0); dims (625, 300); just [left, top]; internal_just [center, top] |
| element | Type containerelement; id searching_dialog_container; parent search_results_container; pos (0, 0) |
| sprite | id search_arrow_up; parent searching_dialog_container; pos (640, 424); dims (44, 32); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 2.1; tex Online_Arrow; flip_h |
| sprite | id search_ arrow_down; parent searching_dialog_container; pos (640, 545); dims (44, 32); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 2.1; tex Online_Arrow |
| element | Type TextElement; parent searching_dialog_container; font fontgrid_title_gh3; Text "Finding sessions"; pos (640, 300); scale 1; just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |
| element | Type TextElement; id dots_text; parent <id>; font fontgrid_title_gh3; Text ""; pos ( <width> * (1, 0) + (5, 15) ); scale 0.65000004; just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |
| RunScriptOnScreenElement | id dots_text animate_dots; params { id = dots_text } |

#### `create_server_list_create_match_dialog`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id <menu_id>; parent search_results_container; pos (328, 450); dims (625, 300); just [left, top]; z_priority 2.1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (0, 0); dims (625, 300); just [left, top]; internal_just [center, top] |
| element | Type containerelement; id create_match_dialog_container; parent search_results_container; pos (0, 0) |
| element | Type textblockelement; parent create_match_dialog_container; font fontgrid_title_gh3; Text "No sessions are available. / Would you like to / create a match?"; pos (640, 275); dims (600, 370); scale (0.65000004, 0.65000004); just [center, top]; internal_just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 2.1 |
| sprite | id search_arrow_up; parent create_match_dialog_container; pos (640, 424); dims (44, 32); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 2.1; tex Online_Arrow; flip_h |
| sprite | id search_ arrow_down; parent create_match_dialog_container; pos (640, 545); dims (44, 32); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 2.1; tex Online_Arrow |

### menu_net_setlist.qb


#### `create_setlist_popup_frames`

| Call | Values |
| --- | --- |
| element | Type containerelement; id net_setlist_popup_container; parent root_window; pos (0, 0) |
| element | Type TextElement; id <chosen_song_id>; parent net_setlist_popup_container; font text_a5; Text "..."; pos (390, 268); scale (1, 1); just [center, center]; internal_just [center, center]; rgba color (= player2_color (= [158, 126, 173, 255])); z_priority 54.3 |

### menu_net_signin.qb


#### `create_online_signin_splash`

| Call | Values |
| --- | --- |
| backdrop | texture Online_Background |

### menu_net_song_select.qb


#### `create_online_song_select_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (475, 100); scrollid menu_id (= online_song_select_menu); vmenuid vmenu_id (= online_song_select_vmenu); use_backdrop 1 |
| element | Type TextElement; id <temp_id>; parent vmenu_id (= online_song_select_vmenu); font text_a1; Text Title (= <song_title>); scale 0.75; just [left, top]; rgba [210, 210, 210, 250] |

### menu_net_tiebreaker.qb


#### `create_select_tie_breaker_menu`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id <menu_id>; parent root_window; pos (640, 257); dims (256, 350); just [center, top]; z_priority 1 |
| element | Type vmenu; id <vmenu_id>; parent <menu_id>; pos (120, 0); dims (256, 350); just [center, top]; internal_just [center, center]; padding_scale 1.5; exclusive_device 0 |
| backdrop | texture Online_Background |
| element | Type containerelement; id online_menu_ui_container; parent root_window; pos (0, 0) |
| sprite | id online_frame_crown; parent online_menu_ui_container; pos (640, 27); dims (192, 96); just [center, top]; z 3; tex online_frame_crown |
| sprite | id online_menu_box_top; parent online_menu_ui_container; pos (640, 75); dims (256, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 2; tex window_frame_cap |
| sprite | id online_menu_box_top_fill; parent online_menu_ui_container; pos (640, 75); dims (256, 64); just [center, top]; rgba [0, 0, 0, 200]; z 2; tex window_fill_cap |
| sprite | id online_menu_box_body; parent online_menu_ui_container; pos (640, 139); dims (256, 432); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 2; tex window_frame_body_tall; flip_h |
| sprite | id online_menu_box_body_fill; parent online_menu_ui_container; pos (640, 139); dims (256, 432); just [center, top]; rgba [0, 0, 0, 200]; z 2; tex window_fill_body_large; flip_h |
| sprite | id online_menu_box_bottom; parent online_menu_ui_container; pos (640, 571); dims (256, 64); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z 2; tex window_frame_cap; flip_h |
| sprite | id online_menu_box_bottom_fill; parent online_menu_ui_container; pos (640, 571); dims (256, 64); just [center, top]; rgba [0, 0, 0, 200]; z 2; tex window_fill_cap; flip_h |
| sprite | id online_title_bar; parent online_menu_ui_container; pos (640, 203); dims (256, 128); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex store_frame_bottom_bg |
| sprite | id online_highlight; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (632, 0) ); dims (256, 40); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex hilite_bar_01 |
| sprite | id online_bookend1; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (502, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend; flip_v |
| sprite | id online_bookend2; parent online_menu_ui_container; pos ( ( ( online_general_menu_hi_lite_ypos [0] ) * (0, 1) ) + (774, 20) ); dims (40, 40); just [center, center]; rgba online_light_blue (= [180, 230, 250, 250]); z 3; tex character_hub_hilite_bookend |
| element | Type TextElement; parent online_menu_ui_container; font text_a4; Text <menu_title>; pos (640, 107); scale (0.65000004, 0.75); just [center, top]; rgba online_medium_blue (= [35, 130, 175, 250]); z_priority 3 |
| element | Type TextElement; parent online_menu_ui_container; font fontgrid_title_gh3; Text <menu_subtitle>; pos (640, 190); scale (0.7, 0.75); just [center, top]; rgba online_dark_purple (= [70, 40, 70, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "HOST"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "CLIENT"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |
| element | Type TextElement; parent <vmenu_id>; font fontgrid_title_gh3; Text "RANDOM"; scale (0.65000004, 0.75); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); z_priority 4 |

### net_guitar_battle.qb


#### `animate_open_hand`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <steal_hand_open_checksum>; parent battlemode_container; texture battle_hud_steal_hand_open; pos ( <morph_to_pos> + <hand_y_offset> ); scale <hand_scale>; just [center, center]; rgba [255, 255, 255, 255]; alpha 0; z_priority 25 |
| DoScreenElementMorph | id <steal_hand_open_checksum>; pos ( <start_pos> + <hand_y_offset> - <hand_x_offset> ); alpha 1; time 0.5 |

#### `animate_stealing_hand`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <held_card_checksum>; parent battlemode_container; texture ( battlemode_powerups [<select>] . card_texture ); pos <start_pos>; dims (64, 64); just [center, center]; rgba [255, 255, 255, 255]; z_priority 19 |
| DoScreenElementMorph | id <held_card_checksum>; pos <morph_to_pos>; time 0.5 |
| element | Type SpriteElement; id <steal_hand_checksum>; parent battlemode_container; texture battle_hud_steal_hand; pos ( <start_pos> + <hand_y_offset> - <hand_x_offset> ); scale <hand_scale>; just [center, center]; rgba [255, 255, 255, 255]; alpha 1; z_priority 25 |
| DoScreenElementMorph | id <steal_hand_checksum>; texture battle_hud_steal_hand; pos ( <morph_to_pos> + <hand_y_offset> - <hand_x_offset> ); time 0.5 |
| DoScreenElementMorph | id <steal_hand_checksum>; alpha 0; time 0.1 |

### net_guitar_hud.qb


#### `net_setup_solo_hud`

| Call | Values |
| --- | --- |
| element | Type TextElement; id id (= ( hud_screen_elements [array_entry (= 0)] . id )); parent <hud_destroygroup>; font text_a6; pos pos (= ( px (= ( px (= ( pos (= ( hud_screen_elements [array_entry (= 0)] . pos )) . (1, 0) )) * 0.4 + 640 )) * (1, 0) + py (= ( py (= ( pos (= ( hud_screen_elements [array_entry (= 0)] . pos )) . (0, 1) )) - yoff (= ( hud_screen_elements [array_entry (= 0)] . yoff )) )) * (0, 1) )); scale 1; just [left, top]; rgba [210, 210, 210, 250]; z_priority 80 ( hud_screen_elements [array_entry (= 0)] ) |
| element | Type containerelement; id <new_2d_container>; parent root_window; pos (0, 0); scale ( ( g_hud_2d_struct_used ) . scale ); just [left, top] |
| element | Type containerelement; id <new_2d_container>; parent root_window; pos (0, 0); scale ( ( g_hud_2d_struct_used ) . scale ); just [left, top] |

### netoptions.qb


#### `launch_network_options_menu`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id current_menu_anchor menu_offscreen; callback create_network_options_menu |

#### `launch_load_net_config`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id current_menu_anchor menu_offscreen; callback _CreationOptionsLoadNetConfig |

#### `launch_hardware_setup_refused_dialog`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id current_menu_anchor menu_offscreen; callback create_hardware_setup_refused_dialog |

#### `launch_hardware_setup`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id current_menu_anchor menu_offscreen; callback create_hardware_setup_menu |

#### `launch_connection_settings`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | id current_menu_anchor menu_offscreen; callback create_connection_settings |

### xenon_net.qb


#### `xboxlive_menu_optimatch_results_wait_and_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id search_results_vmenu enable_pad_handling |

#### `xboxlive_menu_optimatch_results_item_add`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent search_results_vmenu; pos (0, 0); dims (210, 30); just [left, top] |
| element | Type SpriteElement; parent container_element (= <id>); texture hilite_bar_01; pos (-4, 0); dims (625, 30); just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 4; local_id highlight_bar |
| element | Type SpriteElement; parent container_element (= <id>); texture character_hub_hilite_bookend; pos (-5, -3); dims (35, 35); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 4; local_id bookend_left |
| element | Type SpriteElement; parent container_element (= <id>); texture character_hub_hilite_bookend; pos (632, -3); dims (35, 35); just [center, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 4; local_id bookend_right |
| element | Type TextElement; parent container_element (= <id>); font text_a5; Text host_text (= <server_name>); scale (0.75, 0.65000004); just [left, top]; internal_just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 10; local_id server_name |
| element | Type TextElement; parent container_element (= <id>); font text_a5; Text <game_mode_value>; pos (220, 0); scale (0.75, 0.65000004); just [left, top]; internal_just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 10; local_id mode |
| element | Type TextElement; parent container_element (= <id>); font text_a5; Text <num_songs_value>; pos (460, 0); scale (0.75, 0.65000004); just [left, top]; internal_just [left, top]; rgba online_light_blue (= [180, 230, 250, 250]); alpha 0; z_priority 10; local_id songs |
| element | Type SpriteElement; parent container_element (= <id>); texture white; pos (552, 26.5); dims (7.5, 5); just [left, bottom]; rgba <color>; alpha 0; z_priority 10; local_id signal_bar1 |
| element | Type SpriteElement; parent container_element (= <id>); texture white; pos (566, 26.5); dims (7.5, 10); just [left, bottom]; rgba <color>; alpha 0; z_priority 10; local_id signal_bar2 |
| element | Type SpriteElement; parent container_element (= <id>); texture white; pos (580, 26.5); dims (7.5, 15); just [left, bottom]; rgba <color>; alpha 0; z_priority 10; local_id signal_bar3 |
| element | Type SpriteElement; parent container_element (= <id>); texture white; pos (594, 26.5); dims (7.5, 20); just [left, bottom]; rgba <color>; alpha 0; z_priority 10; local_id signal_bar4 |
| element | Type SpriteElement; parent container_element (= <id>); texture white; pos (608, 26.5); dims (7.5, 25); just [left, bottom]; rgba <color>; alpha 0; z_priority 10; local_id signal_bar5 |

#### `serverlist_focus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id { <ObjID> child = server_name } |
| DoScreenElementMorph | id { <ObjID> child = mode } |
| DoScreenElementMorph | id { <ObjID> child = songs } |
| DoScreenElementMorph | id { <ObjID> child = highlight_bar } |
| DoScreenElementMorph | id { <ObjID> child = bookend_left } |
| DoScreenElementMorph | id { <ObjID> child = bookend_right } |

#### `serverlist_unfocus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id { <ObjID> child = server_name } |
| DoScreenElementMorph | id { <ObjID> child = mode } |
| DoScreenElementMorph | id { <ObjID> child = songs } |
| DoScreenElementMorph | id { <ObjID> child = highlight_bar } |
| DoScreenElementMorph | id { <ObjID> child = bookend_left } |
| DoScreenElementMorph | id { <ObjID> child = bookend_right } |

### ped.qb


#### `MaintainObjLabel`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id id (= ( <ObjID> + 5 )); Text <Text>; rgba [100, 0, 0, 128]; pos3d ( <pos> + vector:(0, 80, 0) ) |

#### `create_ped_label`

| Call | Values |
| --- | --- |
| element | Type textblockelement; id <id>; parent root_window; font text_a1; Text ""; pos (0, 0); dims (250, 0); scale 1; just [center, top]; rgba [0, 128, 0, 128]; allow_expansion |

### skutils.qb


#### `restore_start_key_binding`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |

#### `kill_start_key_binding`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |
| SetScreenElementProps | id root_window; replace_handlers |

### guitar.qb


#### `guitar_startup`

| Call | Values |
| --- | --- |
| element | Type containerelement; id dead_particle_container; parent root_window; pos (0, 0) |

### guitar_battle.qb


#### `battlemode_init`

| Call | Values |
| --- | --- |
| element | Type containerelement; id battlemode_container; parent root_window; pos (0, 0); just [left, top] |

#### `battlemode_ready`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <card_checksum>; parent battlemode_container; texture ( battlemode_powerups [select (= <battle_gem>)] . card_texture ); pos begin_pos (= ( begin_pos (= ( begin_pos (= ( ( button_up_models . color (= green) . pos_2d ) - (0, 90) )) - (225, 0) )) + (225, 0) )); dims (64, 64); just [center, center]; rgba [255, 255, 255, 255]; alpha 0.5; z_priority 19 |
| DoScreenElementMorph | id <card_checksum>; pos (980, 214); alpha 1; time 0 |
| DoScreenElementMorph | id <card_checksum>; pos (980, 214); alpha 1; time 0.3 |

#### `attack_ready_text`

| Call | Values |
| --- | --- |
| element | Type TextElement; id <text_checksum>; parent battlemode_container; font text_a4; Text attack_name (= ( battlemode_powerups [<select>] . alt_name_text )); pos (347, 224); scale 0.6; just [left, bottom]; rgba [255, 255, 255, 255]; z_priority 25 |
| element | Type TextElement; id <text_checksum>; parent battlemode_container; font text_a4; Text attack_name (= ( battlemode_powerups [<select>] . alt_name_text )); pos (941, 224); scale 0.6; just [right, bottom]; rgba [255, 255, 255, 255]; z_priority 25 |
| DoScreenElementMorph | id <text_checksum>; alpha 0; time 0.3 |

#### `update_battlecards_add`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <card_checksum>; pos (1024, 225); scale 0.55; time 0.3 |
| DoScreenElementMorph | id <card_checksum>; pos (1024, 225); scale 0.55; time 0.3 |
| DoScreenElementMorph | id <card_checksum>; pos (1033, 251); scale 0.4; time 0.3 |

#### `update_battlecards_remove`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <card_checksum>; pos (980, 214); scale 1; time 0.3 |
| DoScreenElementMorph | id <card_checksum>; pos (980, 214); scale 1; time 0.3 |
| DoScreenElementMorph | id <card_checksum>; pos (1024, 225); scale 0.55; time 0.3 |

#### `add_battle_text`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; pos (380, 35); alpha 1 |
| DoScreenElementMorph | id <id>; pos (890, 35); alpha 1 |
| DoScreenElementMorph | id battle_text_to_move (= ( current_battle_text_p2 [count (= 0)] )); pos ( <screenelementpos> + (0, 30) + ( x_offset (= ( <width> / 2 )) * (1, 0) ) ); just [center, top]; time 0.3 |

#### `remove_battle_text`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id ( current_battle_text_p1 [remove_text (= count (= 0))] ); alpha 0; time 0.3 |
| DoScreenElementMorph | id ( current_battle_text_p2 [remove_text (= count (= 0))] ); alpha 0; time 0.3 |
| DoScreenElementMorph | id battle_text_to_move (= ( current_battle_text_p2 [count (= 0)] )); pos ( <screenelementpos> - (0, 30) + ( x_offset (= ( <width> / 2 )) * (1, 0) ) ); just [center, top]; time 0.3 |

#### `attack_bolt`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <attack_bolt>; parent battlemode_container; pos (970, 230); scale (1, 1); just bolt_just (= [middle, top]); rgba [255, 255, 255, 255]; z_priority 10; rot_angle bolt_angle (= bolt_angle (= ( -1 * <bolt_angle> ))); material sys_Big_Bolt01_Red_sys_Big_Bolt01_Red |

#### `battle_death_lick`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <death_icon_checksum>; parent battlemode_container; texture deth_icon_texture (= icon_attack_deth_boss_morello); pos (310, 170); dims (128, 128); just [center, center]; rgba [255, 255, 255, 255]; alpha 1; z_priority 25 |
| DoScreenElementMorph | id <id>; pos (981, 170); scale 1.2; alpha 0.95; relative_scale |

#### `animate_death_icon`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; scale 1.1; alpha 0.1; time 0.1; relative_scale |
| DoScreenElementMorph | id <id>; scale 1.2; alpha 0.95; time 0.1; relative_scale |

#### `death_text`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <text_bg_checksum>; parent battlemode_container; texture battle_alert_death; pos (640, 430); scale 0.7; just [center, bottom]; rgba [255, 255, 255, 255]; alpha 0; z_priority 52 |
| element | Type SpriteElement; id <text_wing_r_checksum>; parent <text_bg_checksum>; texture battle_alert_death_wing; pos (205, 0); scale 0.8; just [left, top]; rgba [255, 255, 255, 255]; z_priority 52; rot_angle -20 |
| element | Type SpriteElement; id <text_wing_l_checksum>; parent <text_bg_checksum>; texture battle_alert_death_wing; pos (55, 0); scale (-0.8, 0.8); just [right, top]; rgba [255, 255, 255, 255]; z_priority 52; rot_angle 20 |
| element | Type TextElement; id <text_checksum>; parent <text_bg_checksum>; font text_a10; Text "DEATH"; pos (130, -53); scale 1; just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 53; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; id <text_checksum2>; parent <text_bg_checksum>; font text_a10; Text "DRAIN"; pos (130, 5); scale 1.6; just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 53; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| DoScreenElementMorph | id <text_bg_checksum>; scale 0.9; alpha 1; time 0.02 |

#### `death_text_wing_flap`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <text_bg_checksum>; pos new_pos (= ( <text_start_pos> + ( (0, 220) * player_health (= ( 1 - player_health (= ( <other_player_status> . current_health )) )) ) )); scale new_scale (= ( 0.9 + ( 0.3 * player_health (= ( 1 - player_health (= ( <other_player_status> . current_health )) )) ) )) |
| DoScreenElementMorph | id <text_bg_checksum>; rot_angle <random_rot>; time 0.02 |
| DoScreenElementMorph | id <text_wing_r_checksum>; rot_angle -40; time 0.02 |
| DoScreenElementMorph | id <text_wing_l_checksum>; rot_angle 40; time 0.02 |
| DoScreenElementMorph | id <text_wing_r_checksum>; rot_angle -10; time 0.02 |
| DoScreenElementMorph | id <text_wing_l_checksum>; rot_angle 10; time 0.02 |

#### `shake_highway`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) + (0, 8) ); just [center, bottom]; time 0.05 |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) - (0, 8) ); just [center, bottom]; time 0.05 |
| DoScreenElementMorph | id <container_id>; pos original_position (= <screenelementpos>); just [center, bottom] |

#### `shake_highway_death`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) + (7, 0) ); just [center, bottom]; time 0.05 |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) - (7, 0) ); just [center, bottom]; time 0.05 |

#### `hammer_highway`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) + push_pos (= <push_p2>) ); just [center, bottom]; time <time> |
| DoScreenElementMorph | id <container_id>; pos original_position (= <screenelementpos>); just [center, bottom]; time <time> |

#### `hammer_rock_meter`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) + push_pos (= (70, 50)) ); just [center, bottom]; time 0.1 |
| DoScreenElementMorph | id <container_id>; pos original_position (= <screenelementpos>); just [center, bottom]; time 0.1 |

#### `shake_rock_meter`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) + shake_ammount (= (3, 0)) ); just [center, bottom]; time 0.1 |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) - shake_ammount (= (3, 0)) ); just [center, bottom]; time 0.1 |

#### `animate_steal`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <steal_hand_open_checksum>; parent battlemode_container; texture battle_hud_steal_hand_open; pos ( <morph_to_pos> + hand_y_offset (= (0, -10)) ); scale (1, 1); just [center, center]; rgba [255, 255, 255, 255]; alpha 0; z_priority 25 |
| DoScreenElementMorph | id <steal_hand_open_checksum>; pos ( <start_pos> + hand_y_offset (= (0, -10)) - hand_x_offset (= (40, 0)) ); alpha 1; time 0.5 |
| element | Type SpriteElement; id <held_card_checksum>; parent battlemode_container; texture ( battlemode_powerups [select (= ( current_powerups_p2 [( <other_player_status> . current_num_powerups, - 1 )] ))] . card_texture ); pos <start_pos>; dims (64, 64); just [center, center]; rgba [255, 255, 255, 255]; z_priority 19 |
| DoScreenElementMorph | id <held_card_checksum>; pos <morph_to_pos>; time 0.5 |
| element | Type SpriteElement; id <steal_hand_checksum>; parent battlemode_container; texture battle_hud_steal_hand; pos ( <start_pos> + hand_y_offset (= (0, -10)) - hand_x_offset (= (40, 0)) ); scale (1, 1); just [center, center]; rgba [255, 255, 255, 255]; alpha 1; z_priority 25 |
| DoScreenElementMorph | id <steal_hand_checksum>; texture battle_hud_steal_hand; pos ( <morph_to_pos> + hand_y_offset (= (0, -10)) - hand_x_offset (= (40, 0)) ); time 0.5 |
| DoScreenElementMorph | id <steal_hand_checksum>; alpha 0; time 0.1 |

#### `break_string`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <name>; parent battlemode_container; pos ( begin_pos (= ( begin_pos (= ( begin_pos (= ( ( button_up_models . color (= ( gem_colors [<id>] )) . pos_2d ) + (0, 40) )) - (230, 0) )) + (230, 0) )) ); scale (1.3, 1.6); just [center, bottom]; rgba [200, 200, 200, 200]; z_priority 2; rot_angle -19; material sys_BM_Snap01_sys_BM_Snap01 |
| DoScreenElementMorph | id <name_string>; alpha 0 |

#### `repair_string`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <name_string>; alpha 1 |

#### `animate_lefty_flip`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <name_base>; pos ( bottom_bar_pos (= ( <screenelementpos> + bottom_bar_offset (= ( end_bottom_bar_pos (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . left_pos_2d )) - start_bottom_bar_pos (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . pos_2d )) )) - ( pixels (= ( <pixel_array> [array_count (= 0)] )) * (0, 1) ) )) ); just [center, center]; time 0.15 |
| DoScreenElementMorph | id <name_base>; pos (0, 0); just [center, center] |

#### `update_training_whammy_bar`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <training_whammy_checksum>; parent battlemode_container; texture battle_hud_whammy_bar; pos (1060, 700); scale 0.8; just [center, bottom]; rgba [255, 255, 255, 255]; alpha 1; z_priority 6; rot_angle -25 |
| element | Type TextElement; id <training_whammy_text_checksum>; parent <training_whammy_checksum>; font text_a4; Text "WHAMMY"; pos (120, 145); scale 1.2; just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 7; rot_angle 53 |

#### `animate_whammy_bar`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <name_base>; pos ( bottom_bar_pos (= ( original_bottom_bar_pos (= (0, 0)) - ( (0, 15) * ( <other_player_status> . whammy_attack ) ) )) + (0, 5) ); just [center, center]; alpha 0.5; time 0.15 |
| DoScreenElementMorph | id <name_base>; pos ( bottom_bar_pos (= ( original_bottom_bar_pos (= (0, 0)) - ( (0, 15) * ( <other_player_status> . whammy_attack ) ) )) - (0, 5) ); just [center, center]; alpha 0.5; time 0.15 |
| DoScreenElementMorph | id <name_base>; pos (0, 30); just [center, center]; alpha 1; time 0.15 |
| DoScreenElementMorph | id <id>; pos training_whammy_pos_new (= ( <training_whammy_pos> - ( (0, 15) * ( <other_player_status> . whammy_attack ) ) )); time 0.15 |
| DoScreenElementMorph | id <id>; just [center, bottom]; rot_angle ( <training_whammy_angle> - 20 ); time 0.15 |
| DoScreenElementMorph | id <id>; just [center, bottom]; rot_angle <training_whammy_angle>; time 0.15 |
| DoScreenElementMorph | id <id>; just [center, bottom]; alpha 0; rot_angle <training_whammy_angle>; time 0.3 |
| DoScreenElementMorph | id <name_base>; pos (0, 0); just [center, center]; alpha 1; time 0.1 |

#### `update_broken_string_arrows`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <arrow_checksum>; parent battlemode_container; texture battle_hud_arrow; pos start_pos (= arrow_pos (= ( arrow_pos (= ( arrow_pos (= ( ( button_up_models . color (= ( gem_colors [<id>] )) . pos_2d ) - (0, 30) )) - (225, 0) )) + (225, 0) ))); scale 0.3; just [center, bottom]; rgba [255, 255, 255, 255]; alpha 1; z_priority 7 |
| element | Type TextElement; id <text_checksum>; parent <arrow_checksum>; font text_a4; Text "PUSH"; pos ( (53, 150) + ( x_offset (= ( <width> / 2 )) * (1, 0) ) ); scale 2; just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 8 |

#### `animate_arrow`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <arrow_id>; pos ( animate_pos (= ( animate_pos (= ( animate_pos (= <lefty_arrow_pos>) - ( (0, 1) * up_pixels (= ( num_hammers (= ( <other_player_status> . broken_string_orange )) * 5 )) ) )) - ( (0, 15) * ( <other_player_status> . whammy_attack ) ) )) - (0, 10) ); just [center, bottom]; time 0.1 |
| DoScreenElementMorph | id <arrow_id>; pos animate_pos (= ( animate_pos (= ( animate_pos (= <lefty_arrow_pos>) - ( (0, 1) * up_pixels (= ( num_hammers (= ( <other_player_status> . broken_string_orange )) * 5 )) ) )) - ( (0, 15) * ( <other_player_status> . whammy_attack ) ) )); just [center, bottom]; time 0.1 |
| DoScreenElementMorph | id <arrow_id>; pos animate_pos (= ( animate_pos (= ( animate_pos (= <lefty_arrow_pos>) - ( (0, 1) * up_pixels (= ( num_hammers (= ( <other_player_status> . broken_string_orange )) * 5 )) ) )) - ( (0, 15) * ( <other_player_status> . whammy_attack ) ) )); just [center, bottom]; alpha 0; time 0.3 |

#### `create_battlemode_highway_effects`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <cont>; parent <container_id>; pos (0, 0); just [center, bottom]; z_priority 0; rot_angle 0 |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 0; material sys_Starpower_SDGLOW_sys_Starpower_SDGLOW |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, top]; rgba [0, 0, 128, 128]; z_priority 0; rot_angle 180; material sys_Big_Bolt01_sys_Big_Bolt01 |
| element | Type containerelement; id <cont>; parent <container_id>; pos (1280, 0); just [center, bottom]; z_priority 0; rot_angle 0 |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 0; material sys_Starpower_SDGLOW_sys_Starpower_SDGLOW |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, top]; rgba [0, 0, 128, 128]; z_priority 0; rot_angle 180; material sys_Big_Bolt01_sys_Big_Bolt01 |

### guitar_battle_hud_icons.qb


#### `create_battle_alert_frames`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <battle_alert_container_id>; parent battlemode_container; pos (865, -48); z_priority 49 |
| element | Type containerelement; id <new_container_id>; parent parent_container (= <id>); alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent parent_container (= <id>); texture battle_alert_frame_end; pos (-48, 0); dims (32, 72); just [right, center]; flip_v |
| element | Type SpriteElement; id <new_container_id>; parent parent_container (= <id>); texture battle_alert_frame_middle; pos (0, 0); dims (32, 72); just [center, center] |
| element | Type SpriteElement; id <new_container_id>; parent parent_container (= <id>); texture battle_alert_frame_end; pos (48, 0); dims (32, 72); just [left, center] |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture battle_alert_fill_single; pos (0, 0); dims (128, 40); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture battle_alert_fill_hard_double; pos (0, 0); dims (256, 40); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture battle_alert_fill_hard_lefty; pos (0, 0); dims (256, 40); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture battle_alert_fill_double_lefty; pos (0, 0); dims (256, 40); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture battle_alert_fill_triple; pos (0, 0); dims (256, 40); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture battle_alert_star_1; pos (0, -52); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture battle_alert_star_2; pos (0, -52); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture battle_alert_star_3; pos (0, -52); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture icon_attack_difficulty; dims (40, 40); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture icon_attack_addnote; dims (40, 40); just [center, center]; alpha 0 |
| element | Type SpriteElement; id <new_container_id>; parent <battle_alert_container_id>; texture icon_attack_leftyrighty; dims (40, 40); just [center, center]; alpha 0 |
| text | id <battle_alert_text_id>; parent <battle_alert_container_id>; font text_a6; Text <battle_text>; pos (1.5, 2.5); scale 0.5; just [center, center]; rgba [100, 0, 0, 255]; z 52; noshadow |

#### `scale_battle_alert_frame`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <new_id>; pos ( -1 * new_pos (= ( <new_scale> * (16, 0) )) ); time <time> |
| DoScreenElementMorph | id <new_id>; scale ( ( <new_scale> * (1, 0) ) + (0, 1) ); time <time> relative_scale |
| DoScreenElementMorph | id <new_id>; pos new_pos (= ( <new_scale> * (16, 0) )); time <time> |

#### `update_battle_alert_icon`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <battle_alert_text_id>; Text battle_text (= ( battle_text (= ( battle_text (= ( battle_text (= "HARD ") + "DOUBLE " )) + "RIGHTY" )) + "LEFTY" )); scale (0.32500002, 0.75) |
| DoScreenElementMorph | id <new_id>; alpha 0; time 0.3 |
| DoScreenElementMorph | id <new_id>; scale (1.2, 1); alpha 1; time 0.3; relative_scale |
| SetScreenElementProps | id <new_id>; rgba [55, 170, 130, 255] |
| SetScreenElementProps | id <new_id>; rgba [200, 115, 200, 255] |
| SetScreenElementProps | id <new_id>; rgba [210, 210, 210, 255] |
| DoScreenElementMorph | id <new_id>; alpha 0; time 0.3 |
| DoScreenElementMorph | id <new_id>; alpha 1; time 0.3 |

#### `change_battle_alert_icon`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <icon_id>; texture <tex>; pos ( <pos> ) |
| DoScreenElementMorph | id <icon_id>; alpha 1; time 0.3 |

#### `change_battle_alert_back`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <new_id>; scale <scale> relative_scale; alpha 1; time 0.3 |

#### `reset_all_battle_bgs`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <new_id>; alpha 0; time 0.3 |
| DoScreenElementMorph | id <new_id>; alpha 0; time 0.3 |
| DoScreenElementMorph | id <new_id>; alpha 0; time 0.3 |
| DoScreenElementMorph | id <new_id>; alpha 0; time 0.3 |
| DoScreenElementMorph | id <new_id>; alpha 0; time 0.3 |
| DoScreenElementMorph | id <new_id>; alpha 0; time 0.3 |
| DoScreenElementMorph | id <new_id>; alpha 0; time 0.3 |

#### `alpha_in_or_out_battle_hud`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <new_container_id>; alpha <alpha>; time 0.3 |

### guitar_boss.qb


#### `bossbattle_init`

| Call | Values |
| --- | --- |
| element | Type containerelement; id battlemode_container; parent root_window; pos (0, 0); just [left, top] |

#### `bossbattle_ready`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <card_checksum>; parent battlemode_container; texture ( battlemode_powerups [select (= <battle_gem>)] . card_texture ); pos begin_pos (= ( begin_pos (= ( begin_pos (= ( ( button_up_models . color (= green) . pos_2d ) - (0, 90) )) - (225, 0) )) + (225, 0) )); dims (64, 64); just [center, center]; rgba [255, 255, 255, 255]; alpha 0; z_priority 19 |
| DoScreenElementMorph | id <card_checksum>; pos (980, 264); time 0.3 |

#### `boss_battle_death_icon`

| Call | Values |
| --- | --- |
| sprite | parent root_window; pos (900, 150); just [center, center]; z 500; tex icon_attack_deth |
| DoScreenElementMorph | id <id>; pos (300, 183); scale 3.1; time 1; relative_scale |
| DoScreenElementMorph | id <id>; alpha 0; time 2 |

#### `create_battle_death_meter`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <death_meter>; parent battlemode_container; texture battle_death_meter; pos (648, 900); scale 1; just [center, center]; rgba [255, 255, 255, 255]; alpha 1; z_priority 0 |
| element | Type SpriteElement; id <death_meter_marker>; parent <death_meter>; texture battle_death_meter_marker; pos (29, 200); scale 0.9; just [center, center]; rgba [255, 255, 255, 255]; alpha 1; z_priority 1 |
| element | Type SpriteElement; id <battle_death_meter_wing_r>; parent <death_meter>; texture battle_alert_death_wing; pos (13, 7); scale 0.5; just [left, top]; rgba [255, 255, 255, 255]; z_priority 0; rot_angle 15 |
| element | Type SpriteElement; id <battle_death_meter_wing_l>; parent <death_meter>; texture battle_alert_death_wing; pos (39, 7); scale (-0.5, 0.5); just [right, top]; rgba [255, 255, 255, 255]; z_priority 0; rot_angle -15 |
| DoScreenElementMorph | id battle_death_meter; pos (648, 500); time 0.3 |

#### `update_battle_death_meter`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <death_meter_marker>; rgba [0, 255, 100, 255]; time 1 |
| DoScreenElementMorph | id <death_meter_marker>; rgba [255, 255, 255, 255]; time 1 |
| DoScreenElementMorph | id <death_meter_marker>; pos (29, 199); time 1.57966667 |

#### `update_battle_death_meter_wings`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <wing_r>; rot_angle 14; time 5.92375 |
| DoScreenElementMorph | id <wing_l>; rot_angle -14; time 5.92375 |

### guitar_crowd.qb


#### `create_crowd_models`

| Call | Values |
| --- | --- |
| element | Type viewportelement; id viewport (= ( <crowd_models> [array_count (= 0)] . id )); parent root_window; texture ( <crowd_models> [array_count (= 0)] . texture ); pos (2000, 200); dims (64, 64); just [center, center]; alpha 1; style style (= imposter_rendering_highres) |

### guitar_events.qb


#### `highway_pulse_black`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <highway>; rgba highway_pulse (= [0, 0, 0, 255]); time 0.1 |
| DoScreenElementMorph | id <highway>; rgba highway_normal (= [255, 255, 255, 255]); time 0.1 |

#### `GuitarEvent_StarPowerOff`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <cont>; alpha 0 |
| DoScreenElementMorph | id <cont>; alpha 0 |
| SetScreenElementProps | id <highway>; rgba highway_normal (= [255, 255, 255, 255]) |

#### `set_sidebar_flash`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <left>; rgba sidebar_starpower0 (= [255, 255, 255, 255]) |
| SetScreenElementProps | id <right>; rgba sidebar_starpower0 (= [255, 255, 255, 255]) |
| SetScreenElementProps | id <left>; rgba sidebar_starpower1 (= [192, 255, 255, 255]) |
| SetScreenElementProps | id <right>; rgba sidebar_starpower1 (= [192, 255, 255, 255]) |
| SetScreenElementProps | id <left>; rgba sidebar_dying0 (= [255, 255, 255, 255]) |
| SetScreenElementProps | id <right>; rgba sidebar_dying0 (= [255, 255, 255, 255]) |
| SetScreenElementProps | id <left>; rgba sidebar_dying1 (= [255, 80, 80, 255]) |
| SetScreenElementProps | id <right>; rgba sidebar_dying1 (= [255, 80, 80, 255]) |
| SetScreenElementProps | id <left>; rgba sidebar_starready0 (= [255, 255, 255, 255]) |
| SetScreenElementProps | id <right>; rgba sidebar_starready0 (= [255, 255, 255, 255]) |
| SetScreenElementProps | id <left>; rgba sidebar_starready1 (= [128, 192, 255, 255]) |
| SetScreenElementProps | id <right>; rgba sidebar_starready1 (= [128, 192, 255, 255]) |
| SetScreenElementProps | id <left>; rgba sidebar_normal0 (= [255, 255, 255, 255]) |
| SetScreenElementProps | id <right>; rgba sidebar_normal0 (= [255, 255, 255, 255]) |
| SetScreenElementProps | id <left>; rgba sidebar_normal1 (= [192, 255, 255, 255]) |
| SetScreenElementProps | id <right>; rgba sidebar_normal1 (= [192, 255, 255, 255]) |

#### `Sudden_Death_Helper_Text`

| Call | Values |
| --- | --- |
| element | Type containerelement; id sudden_death_helper_container; parent root_window; pos (0, 0) |
| element | Type TextElement; id <text_checksum>; parent sudden_death_helper_container; font text_a4; Text "All powerups are death drain attacks!"; pos (640, 500); scale 0.8; just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 500 |
| element | Type TextElement; id <text_checksum2>; parent sudden_death_helper_container; font text_a4; Text "Launch a devastating DEATH DRAIN!"; pos (640, 540); scale 0.8; just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 500 |
| DoScreenElementMorph | id <text_checksum>; alpha 0; time 1 |
| DoScreenElementMorph | id <text_checksum2>; alpha 0; time 1 |

#### `Boss_Unlocked_Text`

| Call | Values |
| --- | --- |
| element | Type containerelement; id boss_unlocked_text_container; parent root_window; pos (0, 0) |
| element | Type TextElement; id <boss_unlocked>; parent boss_unlocked_text_container; font text_a11; Text <Text>; pos (634, 580); scale 0.8; just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 500; shadow_offs (1, 1); shadow_rgba [0, 0, 0, 255]; shadow |
| DoScreenElementMorph | id <boss_unlocked>; alpha 0; time 1 |
| element | Type TextElement; id <boss_unlocked>; parent boss_unlocked_text_container; font text_a11; Text <Text>; pos (634, 580); scale 0.8; just [center, bottom]; rgba [255, 255, 255, 255]; alpha 0; z_priority 500; shadow_offs (1, 1); shadow_rgba [0, 0, 0, 255]; shadow |
| DoScreenElementMorph | id <boss_unlocked>; alpha 1; time 1 |
| DoScreenElementMorph | id <boss_unlocked>; alpha 0; time 1 |

#### `GuitarEvent_StarSequenceBonus`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <name>; parent <container_id>; pos pos2d (= ( button_up_models . color (= ( gem_colors [gem_count (= 0)] )) . pos_2d )); scale (1, 1.5); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 6; rot_angle angle (= ( button_models . color (= ( gem_colors [gem_count (= 0)] )) . left_angle )); material sys_Big_Bolt01_sys_Big_Bolt01 |

### guitar_gems.qb


#### `kill_gem_scroller`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id starpower_container_leftp1; alpha 0 |
| DoScreenElementMorph | id starpower_container_leftp2; alpha 0 |
| DoScreenElementMorph | id starpower_container_rightp1; alpha 0 |
| DoScreenElementMorph | id starpower_container_rightp2; alpha 0 |

### guitar_highway.qb


#### `setup_highway`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <container_id>; parent root_window; pos (1000, 720); scale (1, 1); just [left, top]; alpha 0; z_priority 0 |
| element | Type SpriteElement; id <highway_name>; parent <container_id>; pos (640, 0); dims (0, 0); just [left, left]; rgba highway_normal (= [255, 255, 255, 255]); z_priority 0.1; clonematerial highway_material (= ( <player_status> . highway_material )) |
| element | Type containerelement; id <cont>; parent <container_id>; pos (0, 0); just [center, bottom]; z_priority 3; rot_angle 0 |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 3; material sys_sidebar2D_sys_sidebar2D |
| element | Type containerelement; id <cont>; parent <container_id>; pos (0, 0); just [center, bottom]; z_priority 3; rot_angle 0 |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 0; material sys_Starpower_SDGLOW_sys_Starpower_SDGLOW |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, top]; rgba [0, 0, 128, 128]; z_priority 4; rot_angle 180; material sys_Big_Bolt01_sys_Big_Bolt01 |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, top]; rgba [255, 255, 255, 255]; z_priority 0.02; rot_angle 180; material sys_Big_Bolt01_sys_Big_Bolt01 |
| element | Type containerelement; id <cont>; parent <container_id>; pos (1280, 0); just [center, bottom]; z_priority 3; rot_angle 0 |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 3; material sys_sidebar2D_sys_sidebar2D |
| element | Type containerelement; id <cont>; parent <container_id>; pos (1280, 0); just [center, bottom]; z_priority 3; rot_angle 0 |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 0; material sys_Starpower_SDGLOW_sys_Starpower_SDGLOW |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, top]; rgba [0, 0, 128, 128]; z_priority 4; rot_angle 180; material sys_Big_Bolt01_sys_Big_Bolt01 |
| element | Type SpriteElement; id <name>; parent <cont>; pos (0, 0); scale (0, 0); just [center, top]; rgba [255, 255, 255, 255]; z_priority 0.02; rot_angle 180; material sys_Big_Bolt01_sys_Big_Bolt01 |
| DoScreenElementMorph | id <cont>; alpha 0 |
| DoScreenElementMorph | id <cont>; alpha 0 |
| element | Type containerelement; id <name_base>; parent <container_id>; pos (0, 0); just [center, bottom]; z_priority 3 |
| element | Type SpriteElement; id <name_lip>; parent <name_base>; pos pos2d (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . pos_2d )); scale (0, 0); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 3.9 |
| element | Type SpriteElement; id <name_mid>; parent <name_base>; pos pos2d (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . pos_2d )); scale (0, 0); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 3.6 |
| element | Type SpriteElement; id <name_neck>; parent <name_base>; pos pos (= ( pos2d (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . pos_2d )) - ( neck_lip_base * (0, 1) ) )); scale (0, 1); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 3.7 |
| element | Type SpriteElement; id <name_head>; parent <name_base>; pos pos2d (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . pos_2d )); scale (0, 0); just [center, bottom]; rgba [255, 255, 255, 255]; z_priority 3.8 |
| element | Type SpriteElement; id <name_string>; parent <container_id>; pos string_pos2d (= ( button_up_models . color (= ( gem_colors [array_count (= 0)] )) . pos_2d )); scale (0, 0); just [center, bottom]; rgba [200, 200, 200, 200]; z_priority 2; rot_angle ( button_models . color (= ( gem_colors [array_count (= 0)] )) . angle ); material sys_String01_sys_String01 |

#### `move_highway_2d`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <container_id>; pos pos (= ( ( ( <container_pos> . (1, 0) ) * (1, 0) ) + ( highway_start_y (= 720) * (0, 1) ) )) |
| SetScreenElementProps | id <container_id>; pos pos (= ( ( ( <container_pos> . (1, 0) ) * (1, 0) ) + ( pos_start_orig (= 0) * (0, 1) ) )) |

#### `disable_highway`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id gem_containerp1; alpha 0 |
| DoScreenElementMorph | id gem_containerp2; alpha 0 |
| DoScreenElementMorph | id HUD_2D_Containerp1; alpha 0 |
| DoScreenElementMorph | id HUD_2D_Containerp2; alpha 0 |
| DoScreenElementMorph | id battle_alert_containerp1; alpha 0 |
| DoScreenElementMorph | id battle_alert_containerp2; alpha 0 |

#### `enable_highway`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id gem_containerp1; alpha 1 |
| DoScreenElementMorph | id gem_containerp2; alpha 1 |
| DoScreenElementMorph | id HUD_2D_Containerp1; alpha 1 |
| DoScreenElementMorph | id HUD_2D_Containerp2; alpha 1 |
| DoScreenElementMorph | id battle_alert_containerp1; alpha 1 |
| DoScreenElementMorph | id battle_alert_containerp2; alpha 1 |

#### `setup_bg_viewport`

| Call | Values |
| --- | --- |
| element | Type windowelement; id ui_clip_root; parent root_window; pos pos (= ( pos (= (2000, 300)) + <clip_offset> )); dims <clip_dims>; just [center, center] |

#### `highway_pulse_multiplier_loss`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) + push_pos (= ( push_pos (= (0, 3)) * 0.6 )) + ( (1, 0) * <random_x> ) ); just [center, bottom]; time 0.11 |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) - ( push_pos (= ( push_pos (= (0, 3)) * 0.6 )) * 0.7 ) + ( (1, 0) * <random_x> ) ); just [center, bottom]; time 0.11 |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) + ( push_pos (= ( push_pos (= (0, 3)) * 0.6 )) * 0.4 ) + ( (1, 0) * <random_x> ) ); just [center, bottom]; time 0.11 |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) - ( push_pos (= ( push_pos (= (0, 3)) * 0.6 )) * 0.3 ) + ( (1, 0) * <random_x> ) ); just [center, bottom]; time 0.11 |
| DoScreenElementMorph | id <container_id>; pos ( original_position (= <screenelementpos>) + ( push_pos (= ( push_pos (= (0, 3)) * 0.6 )) * 0.2 ) + ( (1, 0) * <random_x> ) ); just [center, bottom]; time 0.11 |
| DoScreenElementMorph | id <container_id>; pos original_position (= <screenelementpos>); just [center, bottom]; time 0.11 |

### guitar_hud.qb


#### `setup_sprites`

| Call | Values |
| --- | --- |
| element | Type containerelement; id hud_window; parent root_window; pos (0, 0); just [left, top] |
| element | Type TextElement; id song_failed_text; parent root_window; font text_a10; Text 'Song Failed'; pos (640, 32); scale 1; just [center, top]; rgba [210, 210, 210, 250]; alpha 0; z_priority 5 |
| element | Type TextElement; id song_won_text; parent root_window; font text_a10; Text 'You Rock!'; pos (640, 360); scale 4; just [center, center]; rgba [210, 210, 210, 250]; alpha 0; z_priority 71 |
| element | Type TextElement; id player1wins_text; parent root_window; font text_a10; Text 'Player 1 Wins!'; pos (640, 32); scale 1; just [center, top]; rgba [210, 210, 210, 250]; alpha 0; z_priority 5 |
| element | Type TextElement; id player2wins_text; parent root_window; font text_a10; Text 'Player 2 Wins!'; pos (640, 32); scale 1; just [center, top]; rgba [210, 210, 210, 250]; alpha 0; z_priority 5 |
| element | Type TextElement; id intro_song_info_text; parent root_window; font text_a10; Text 'Song Info'; pos (480, 32); scale 1.23; just [left, top]; rgba [210, 210, 210, 250]; alpha 0; z_priority 5; shadow_offs (1, 1); shadow |
| element | Type TextElement; id intro_performed_by_text; parent root_window; font text_a10; Text 'AS PERFORMED BY'; pos (480, 45); scale (1, 0.5); just [left, top]; rgba [230, 205, 160, 255]; alpha 0; z_priority 5; shadow_offs (1, 1); shadow |
| element | Type TextElement; id intro_artist_info_text; parent root_window; font text_a10; Text 'Song Artist'; pos (640, 32); scale 1; just [left, top]; rgba [255, 190, 70, 255]; alpha 0; z_priority 5; shadow_offs (1, 1); shadow |
| element | Type TextElement; id intro_covered_by_text; parent root_window; font text_a10; Text 'COVERED BY'; scale (1, 0.5); just [left, top]; rgba [230, 205, 160, 255]; alpha 0; z_priority 5; shadow_offs (1, 1); shadow |
| element | Type TextElement; id intro_covered_by; parent root_window; font text_a10; Text 'Coverer'; scale 1; just [left, top]; rgba [255, 190, 70, 255]; alpha 0; z_priority 5; shadow_offs (1, 1); shadow |

#### `setup_hud`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <hud_destroygroup>; parent hud_window; pos (0, 0); just [left, top] |
| element | Type TextElement; id id (= ( hud_screen_elements [array_entry (= 0)] . id )); parent <hud_destroygroup>; font text_a6; pos pos (= ( px (= ( px (= ( pos (= ( hud_screen_elements [array_entry (= 0)] . pos )) . (1, 0) )) * 0.4 + ( <player> - 1 ) * 640 )) * (1, 0) + py (= ( py (= ( pos (= ( hud_screen_elements [array_entry (= 0)] . pos )) . (0, 1) )) - yoff (= ( hud_screen_elements [array_entry (= 0)] . yoff )) )) * (0, 1) )); scale 1; just [left, top]; rgba [210, 210, 210, 250]; z_priority 80 ( hud_screen_elements [array_entry (= 0)] ) |
| element | Type containerelement; id <new_2d_container>; parent root_window; pos (0, 0); scale ( ( g_hud_2d_struct_used ) . scale ); just [left, top] |
| element | Type TextElement; id <input_id>; parent <hud_destroygroup>; font text_a1; Text "I111111111111111"; pos (64, 64); scale 1; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100 |

#### `reset_hud_text`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id name (= star_power_ready_text); alpha 0 |
| DoScreenElementMorph | id name (= double_notes_text); alpha 0 |
| DoScreenElementMorph | id name (= difficulty_up_text); alpha 0 |
| DoScreenElementMorph | id name (= lefty_notes_text); alpha 0 |
| DoScreenElementMorph | id name (= broken_string_text); alpha 0 |
| DoScreenElementMorph | id name (= whammy_attack_text); alpha 0 |
| DoScreenElementMorph | id name (= lightning_text); alpha 0 |
| DoScreenElementMorph | id name (= steal_text); alpha 0 |
| DoScreenElementMorph | id name (= steal1_text); alpha 0 |
| DoScreenElementMorph | id name (= steal2_text); alpha 0 |
| DoScreenElementMorph | id name (= coop_raise_axe); alpha 0 |
| DoScreenElementMorph | id name (= coop_raise_axe_cont); alpha 0 |
| DoScreenElementMorph | id song_failed_text; alpha 0 |
| DoScreenElementMorph | id song_won_text; alpha 0 |
| DoScreenElementMorph | id player1wins_text; alpha 0 |
| DoScreenElementMorph | id player2wins_text; alpha 0 |

#### `morph_2d_hud_elements`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <new_container>; pos move_rock_pos (= ( ( 1 - <delta> ) * ( ( g_hud_2d_struct_used ) . intro_rock_pos (= offscreen_rock_pos) ) + ( <delta> * ( ( ( g_hud_2d_struct_used ) . new_rock_pos (= rock_pos) ) - <off_set> - <off_set_drop> ) ) )); rot_angle <rot>; time <time_to_move> |
| DoScreenElementMorph | id <new_container>; pos move_score_pos (= ( ( 1 - <delta> ) * ( ( g_hud_2d_struct_used ) . intro_score_pos (= offscreen_score_pos) ) + ( <delta> * ( ( ( g_hud_2d_struct_used ) . new_score_pos (= score_pos) ) + <off_set> ) ) )); time <time_to_move> |
| DoScreenElementMorph | id <new_container>; pos move_rock_pos_p2 (= ( ( 1 - <delta> ) * ( ( g_hud_2d_struct_used ) . offscreen_rock_pos_p2 ) + ( <delta> * ( ( ( g_hud_2d_struct_used ) . rock_pos_p2 ) + <off_set> + <off_set_drop> ) ) )); rot_angle <rot>; time <time_to_move> |
| DoScreenElementMorph | id <new_container>; pos move_score_pos_p2 (= ( ( 1 - <delta> ) * ( ( g_hud_2d_struct_used ) . offscreen_score_pos_p2 ) + ( <delta> * ( ( ( g_hud_2d_struct_used ) . score_pos_p2 ) + <off_set> ) ) )); time <time_to_move> |

#### `split_text_into_array_elements`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <id>; parent parent (= root_window); pos (0, 0) |
| element | Type containerelement; parent parent (= root_window); pos (0, 0) |
| element | Type TextElement; parent parent_container (= <id>); font text_a1; Text <Text>; scale ( <flags> . scale ) |
| element | Type TextElement; parent parent_container (= <id>); Text ( <char_array> [i (= 0)] ) <flags>; pos text_pos (= ( <text_pos> - half_width (= ( ( <array_size> - 1 ) * ( space_between (= ( <space_between> * fit_scale (= ( <fit_dims> . (1, 0) / ( <str_len> * avg_width (= ( <width> / <str_len> )) ) )) )) . (1, 0) ) * 0.5 )) * (1, 0) )); scale ( <flags> . scale * fit_scale (= ( <fit_dims> . (1, 0) / ( <str_len> * avg_width (= ( <width> / <str_len> )) ) )) ); alpha ( <flags> . alpha ) |
| element | Type TextElement; parent parent_container (= <id>); Text ( <char_array> [i (= 0)] ) <flags>; pos text_pos (= ( <text_pos> - half_width (= ( ( <array_size> - 1 ) * ( space_between (= ( <space_between> * fit_scale (= ( <fit_dims> . (1, 0) / ( <str_len> * avg_width (= ( <width> / <str_len> )) ) )) )) . (1, 0) ) * 0.5 )) * (1, 0) )); scale ( <flags> . scale * (1.3, 1.2) * fit_scale (= ( <fit_dims> . (1, 0) / ( <str_len> * avg_width (= ( <width> / <str_len> )) ) )) ); just [center, center]; rgba [0, 0, 0, 255]; alpha ( <flags> . alpha ); z_priority ( <flags> . z_priority - 1 ) |

#### `jiggle_text_array_elements`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ( <children> [i (= 0)] ); pos ( <pos> + rand_pos (= ( <rand_x> * (1, 0) + <rand_y> * (0, 1) )) ); rot_angle <rand_rot> |
| DoScreenElementMorph | id ( <children> [i (= 0)] ); scale <rand_scale> relative_scale |
| SetScreenElementProps | id ( <children> [i (= 0)] ); pos <pos>; rot_angle <rand_rot> |
| DoScreenElementMorph | id ( <children> [i (= 0)] ); scale <scale> |

#### `explode_text_array_elements`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id ( <children> [i (= 0)] ); pos rand_pos (= ( <rand_x> * (1, 0) + <rand_y> * (0, 1) )); rot_angle <rand_rot>; time <time>; motion ease_out |
| DoScreenElementMorph | id ( <children> [i (= ( i (= 0) + 1 ))] ); pos rand_pos (= ( <rand_x> * (1, 0) + <rand_y> * (0, 1) )); rot_angle <rand_rot>; time <time> |

### guitar_hud_2d.qb


#### `create_2d_hud_elements`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <new_id>; parent container_parent (= old_parent (= <parent>)); pos container_pos (= ( container_pos (= ( container_pos (= ( container_pos (= ( container_pos (= ( ( g_hud_2d_struct_used ) . <new_pos_type> )) + ( ( g_hud_2d_struct_used ) . offscreen_note_streak_bar_off ) )) + ( ( g_hud_2d_struct_used ) . offscreen_note_streak_bar_off_p1 ) )) + ( ( g_hud_2d_struct_used ) . offscreen_note_streak_bar_off_p2 ) )) + pos_off (= (0, 0)) )); z_priority <z_off>; rot_angle rot (= <rot_p2>) |
| element | Type SpriteElement; id <new_id>; parent <myparent>; texture <texture>; pos pos_off (= <pos_off_p2>); dims scaled_dims (= ( <element_dims> * ( ( g_hud_2d_struct_used ) . big_bulb_scale ) )); just just (= [left, top]); rgba [255, 255, 255, 255]; alpha 1; z_priority 0; rot_angle rot (= <rot_p2>) |
| SetScreenElementProps | id <new_id>; pos <initial_pos_p2> |
| SetScreenElementProps | id <new_id>; pos <initial_pos> |
| element | Type SpriteElement; id <new_id>; parent <myparent>; texture <texture>; pos pos_off (= <pos_off_p2>); dims mydims (= <dims>); just just (= [left, top]); rgba my_rgba (= <rgba>); alpha alpha (= 1) flags (= flip_h); z_priority 0; rot_angle 0 |
| SetScreenElementProps | id <new_id>; dims ( ( (1, 0) * new_width (= ( <width> * <scale> )) ) + ( (0, 1) * new_height (= ( <height> * <scale> )) ) ) |
| element | Type SpriteElement; id <new_child_id>; parent <myparent>; texture ( <tube> . texture ); pos ( pos_off (= <pos_off_p2>) + ( <tube> . pos_off ) ); dims scaled_dims (= ( <tube> . element_dims * ( ( g_hud_2d_struct_used ) . big_bulb_scale ) )); just [center, bottom]; rgba [255, 255, 255, 255]; alpha alpha (= ( <tube> . alpha )); z_priority zoff (= ( <tube> . zoff )) |
| SetScreenElementProps | id <new_child_id>; pos ( <initial_pos> + ( <tube> . pos_off ) ) |
| element | Type SpriteElement; id <new_child_id>; parent <myparent>; texture ( <full> . texture ); pos pos_off (= <pos_off_p2>); dims scaled_dims (= ( <element_dims> * ( ( g_hud_2d_struct_used ) . big_bulb_scale ) )); just just (= [left, top]); rgba [255, 255, 255, 255]; alpha alpha (= ( <full> . alpha )); z_priority zoff (= ( <full> . zoff )) |
| SetScreenElementProps | id <new_child_id>; pos initial_pos (= ( <initial_pos> + ( <tube> . pos_off ) )) |
| text | id <new_id>; parent <new_score_container>; font num_a9; pos (226, 85); scale (1.1, 1.1); just [right, right]; rgba [255, 255, 255, 255]; z 20 |
| SetScreenElementProps | id <id>; font_spacing 5 |
| text | id <new_id>; parent <new_note_container>; font num_a7; Text "0"; pos (185, 78); just [center, center]; rgba rgba (= [230, 230, 230, 200]) noshadow; z 25 |

#### `rock_meter_star_power_on`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <parent_id>; pos <final_pos>; time 0.4 |
| SetScreenElementProps | id <child_id>; texture ( ( g_hud_2d_struct_used ) . elements [<index>] . tube . star_texture ) |
| DoScreenElementMorph | id <child_id>; pos <final_pos>; time 0.4 |
| SetScreenElementProps | id <child_id>; texture ( ( g_hud_2d_struct_used ) . elements [<index>] . full . star_texture ) |
| DoScreenElementMorph | id <child_id>; pos <final_pos>; time 0.4 |

#### `pulsate_star_power_bulb`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <child_id>; alpha 0.3; time alpha_time (= random:((1, 2), (4, 10)) 0.1 jump:5 0.5); motion ease_in |
| DoScreenElementMorph | id <child_id>; alpha 0.3; time alpha_time (= random:((1, 2), (4, 10)) 0.1 jump:5 0.5); motion ease_in |
| DoScreenElementMorph | id <child_id>; alpha <old_alpha>; time alpha_time (= random:((1, 2), (4, 10)) 0.1 jump:5 0.5); motion ease_out |
| DoScreenElementMorph | id <child_id>; alpha <old_alpha>; time alpha_time (= random:((1, 2), (4, 10)) 0.1 jump:5 0.5); motion ease_out |

#### `pulsate_big_glow`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> parent_id; rgba [95, 205, 255, 255]; alpha 0; time 1; motion ease_in |
| DoMorph | id <arg> parent_id; rgba [255, 255, 255, 255]; alpha 1; time 1; motion ease_out |

#### `rock_back_and_forth_star_meter`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <shake_container>; pos ( <pos> - (0, 50) ); scale 1.5; rot_angle 10; time 0.15; motion ease_in |
| DoScreenElementMorph | id <shake_container>; pos ( <pos> + (0, 75) ); scale 0.5; rot_angle -15; time 0.15; motion ease_in |
| DoScreenElementMorph | id <shake_container>; pos ( <pos> ); scale 1; rot_angle 0; time 0.15 |
| DoScreenElementMorph | id <shake_container>; pos ( <pos> - (50, 0) ); scale 1.5; rot_angle 10; time 0.15; motion ease_in |
| DoScreenElementMorph | id <shake_container>; pos ( <pos> + (75, 0) ); scale 0.5; rot_angle -15; time 0.15; motion ease_in |
| DoScreenElementMorph | id <shake_container>; pos ( <pos> ); scale 1; rot_angle 0; time 0.15; motion ease_out |

#### `rock_meter_star_power_off`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <parent_id>; pos ( <final_pos> + <final_pos> * 0.1 ); time 0.1 |
| DoScreenElementMorph | id <parent_id>; pos <initial_pos>; time 0.4 |
| SetScreenElementProps | id <child_id>; texture ( ( g_hud_2d_struct_used ) . elements [<index>] . tube . texture ) |
| SetScreenElementProps | id <child_id>; pos <initial_pos> |
| SetScreenElementProps | id <child_id>; texture ( ( g_hud_2d_struct_used ) . elements [<index>] . full . texture ) |
| SetScreenElementProps | id <child_id>; pos <initial_pos> |

#### `hud_activated_star_power_spawned`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <new_flash>; scale 5; alpha 1; time <time> |
| DoScreenElementMorph | id <new_flash>; scale 1; alpha 0; time ( <time> / 2 ) |

#### `hud_move_note_scorebar`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <new_container>; pos ( ( ( g_hud_2d_struct_used ) . count_pos (= counter_pos_p2) ) - morph_miss_off (= (-60, 0)) ); time <time>; motion ease_out |
| DoScreenElementMorph | id <new_container>; pos ( ( g_hud_2d_struct_used ) . count_pos (= counter_pos_p2) ); time ( <time> / 3 ); motion ease_in |
| DoMorph | id <arg> new_container; pos { ease_off (= (-10, 0)) relative } |
| DoMorph | id <arg> new_container; pos { ( ease_off (= (-10, 0)) * -1 ) relative } |
| DoScreenElementMorph | id <new_container>; pos ( ( ( g_hud_2d_struct_used ) . count_pos (= counter_pos_p2) ) - morph_miss_off (= (-60, 0)) ); time ( <time> / 2 ); motion ease_out |
| DoScreenElementMorph | id <new_container>; pos ( ( ( g_hud_2d_struct_used ) . count_pos (= counter_pos_p2) ) + morph_miss_off (= (-60, 0)) ); time ( <time> / 2 ); motion ease_in |
| DoScreenElementMorph | id <new_container>; pos ( ( ( g_hud_2d_struct_used ) . count_pos (= counter_pos_p2) ) + ( ( g_hud_2d_struct_used ) . count_off (= offscreen_note_streak_bar_off_p2) ) ); time <time> |

#### `hud_flash_red_bg_p1`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <new_bg>; rgba [0, 0, 0, 255]; time 0.15 |
| DoScreenElementMorph | id <new_bg>; rgba [225, 225, 225, 255]; time 0.15 |
| DoScreenElementMorph | id <new_bg>; rgba [0, 0, 0, 255]; time 0.15 |
| DoScreenElementMorph | id <new_bg>; rgba [225, 225, 225, 255]; time 0.15 |
| DoScreenElementMorph | id <new_bg>; rgba [0, 0, 0, 255]; time 0.15 |
| DoScreenElementMorph | id <new_bg>; rgba [225, 225, 225, 255]; time 0.15 |

#### `hud_flash_red_bg_p2`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <new_bg>; rgba [0, 0, 0, 255]; time <time> |
| DoScreenElementMorph | id <new_bg>; rgba [225, 225, 225, 255]; time <time> |
| DoScreenElementMorph | id <new_bg>; rgba [0, 0, 0, 255]; time <time> |
| DoScreenElementMorph | id <new_bg>; rgba [225, 225, 225, 255]; time <time> |

#### `hud_flash_red_bg_kill`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <new_bg>; rgba [225, 225, 225, 255] |

#### `hud_show_note_streak_combo`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <player_container>; parent <hud_destroygroup> |
| element | Type TextElement; id <note_streak_alert>; parent <player_container>; font text_a6; Text <Text>; pos (865, 170); scale 3; just [center, top]; rgba [223, 223, 223, 255]; alpha 0; z_priority 50; shadow_offs (2, 2); shadow_rgba [0, 0, 0, 255]; shadow |
| DoMorph | id <arg> id; scale 1; alpha 1; time 0.2; motion ease_in |
| DoMorph | id <arg> id; scale 1.35; rgba color1 (= [245, 255, 160, 255]); rot_angle 3; time 0.4; motion ease_out |
| DoMorph | id <arg> id; scale 1; rgba color0 (= [245, 255, 120, 255]); rot_angle 2; time 0.4; motion ease_in |
| DoMorph | id <arg> id; scale 1.2333333; rgba color1 (= [245, 255, 160, 255]); rot_angle -2; time 0.3; motion ease_out |
| DoMorph | id <arg> id; scale 1; rgba color0 (= [245, 255, 120, 255]); rot_angle -1; time 0.3; motion ease_in |
| DoMorph | id <arg> id; scale 1.175; rgba color1 (= [245, 255, 160, 255]); rot_angle 2; time 0.2; motion ease_out |
| DoMorph | id <arg> id; scale 1; rgba color0 (= [245, 255, 120, 255]); rot_angle 1; time 0.2; motion ease_in |
| DoMorph | id <arg> id; scale 1.14; rgba color1 (= [245, 255, 160, 255]); rot_angle -1; time 0.1; motion ease_out |
| DoMorph | id <arg> id; scale 1; rgba color0 (= [245, 255, 120, 255]); rot_angle 1; time 0.1; motion ease_in |
| DoMorph | id <arg> id; scale 1; rot_angle 0; motion gentle |
| DoMorph | id <arg> id; pos (865, -60); scale 0.8; time 0.35000002; motion ease_in |

#### `hud_lightning_alert`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <HUD_lightning_01>; parent <player_container>; texture HUD_lightning_01; pos lightning_pos (= ( <pos> - (0, 20) )); dims (800, 100); just [center, top]; alpha 0; z_priority 45 |
| element | Type SpriteElement; id <HUD_lightning_03>; parent <player_container>; texture HUD_lightning_03; pos lightning_pos (= ( <pos> - (0, 20) )); dims (800, 100); just [center, top]; alpha 0; z_priority 45 |
| element | Type SpriteElement; id <HUD_lightning_05>; parent <player_container>; texture HUD_lightning_05; pos lightning_pos (= ( <pos> - (0, 20) )); dims (800, 100); just [center, top]; alpha 0; z_priority 45 |
| element | Type SpriteElement; id <HUD_lightning_07>; parent <player_container>; texture HUD_lightning_07; pos lightning_pos (= ( <pos> - (0, 20) )); dims (800, 100); just [center, top]; alpha 0; z_priority 45 |
| DoScreenElementMorph | id <HUD_lightning_01>; alpha 1; time 0.2 |
| DoScreenElementMorph | id <HUD_lightning_01>; alpha 0; time 0.2 |
| DoScreenElementMorph | id <HUD_lightning_03>; alpha 1; time 0.2 |
| DoScreenElementMorph | id <HUD_lightning_03>; alpha 0; time 0.2 |
| DoScreenElementMorph | id <HUD_lightning_05>; alpha 1; time 0.2 |
| DoScreenElementMorph | id <HUD_lightning_05>; alpha 0; time 0.2 |
| DoScreenElementMorph | id <HUD_lightning_07>; alpha 1; time 0.2 |
| DoScreenElementMorph | id <HUD_lightning_07>; alpha 0; time 0.2 |

#### `hud_glowburst_alert`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <star_power_ready_glow>; parent <hud_destroygroup>; texture Char_Select_Hilite1; pos original_pos (= ( ( hud_screen_elements [0] . pos ) + (0, 7) )); scale (15, 1); just [center, center]; rgba [245, 255, 200, 255]; alpha 1; z_priority 50 |
| DoMorph | id <arg> star_power_ready_glow; scale (20, 5); alpha 0.5; time 0.1; motion ease_out |
| DoMorph | id <arg> star_power_ready_glow; scale (15, 0.5); rgba [245, 255, 160, 255]; alpha 0.5; time 0.1; motion ease_out |
| DoMorph | id <arg> star_power_ready_glow; scale (80, 0); alpha 0; time 0.8; motion ease_in |

#### `hud_flip_note_streak_num`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; pos ( basePos (= <pos>) + (0, 10) ); alpha 0 |
| DoScreenElementMorph | id <id>; pos <intial_pos>; alpha 1; time 0.1 |

### guitar_input.qb


#### `save_replay`

| Call | Values |
| --- | --- |
| element | Type TextElement; id info_text; parent root_window; font text_a1; Text 'Saving replay'; pos (640, 32); scale 1; just [center, top]; rgba [210, 210, 210, 250]; z_priority 1 |

### guitar_intro.qb


#### `destroy_intro`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id intro_song_info_text; alpha 0 |
| DoScreenElementMorph | id intro_artist_info_text; alpha 0 |
| DoScreenElementMorph | id intro_performed_by_text; alpha 0 |
| DoScreenElementMorph | id intro_covered_by_text; alpha 0 |
| DoScreenElementMorph | id intro_covered_by; alpha 0 |

#### `intro_song_info`

| Call | Values |
| --- | --- |
| DoMorph | id intro_song_info_text; pos ( current_intro . song_title_pos ) |
| DoMorph | id intro_artist_info_text; pos ( current_intro . song_artist_pos ) |
| DoMorph | id intro_performed_by_text; pos ( current_intro . performed_by_pos ) |
| DoMorph | id intro_covered_by_text; pos ( current_intro . covered_by_text_pos ) |
| DoMorph | id intro_covered_by; pos ( current_intro . covered_by_pos ) |
| DoScreenElementMorph | id intro_song_info_text; alpha 1; time ( current_intro . song_title_fade_time / 1000 ) |
| DoScreenElementMorph | id intro_performed_by_text; alpha 1; time ( current_intro . song_title_fade_time / 1000 ) |
| DoScreenElementMorph | id intro_artist_info_text; alpha 1; time ( current_intro . song_title_fade_time / 1000 ) |
| DoScreenElementMorph | id intro_covered_by_text; alpha 1; time ( current_intro . song_title_fade_time / 1000 ) |
| DoScreenElementMorph | id intro_covered_by; alpha 1; time ( current_intro . song_title_fade_time / 1000 ) |
| DoScreenElementMorph | id intro_song_info_text; alpha 0; time ( current_intro . song_title_fade_time / 1000 ) |
| DoScreenElementMorph | id intro_artist_info_text; alpha 0; time ( current_intro . song_title_fade_time / 1000 ) |
| DoScreenElementMorph | id intro_performed_by_text; alpha 0; time ( current_intro . song_title_fade_time / 1000 ) |
| DoScreenElementMorph | id intro_covered_by_text; alpha 0; time ( current_intro . song_title_fade_time / 1000 ) |
| DoScreenElementMorph | id intro_covered_by; alpha 0; time ( current_intro . song_title_fade_time / 1000 ) |

### guitar_menu.qb


#### `retail_menu_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; rgba menu_focus_color (= [170, 80, 115, 255]) |
| SetScreenElementProps | id <id>; rgba menu_focus_color (= [170, 80, 115, 255]) |

#### `retail_menu_unfocus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id <id>; rgba menu_unfocus_color (= [135, 100, 60, 255]) |

#### `new_menu`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id <scrollid>; parent root_window; pos <menu_pos>; dims <dims>; just <just>; z_priority <z> |
| element | Type TextElement; parent <scrollid>; font <font>; Text <name>; pos (0, -45); scale <font_size>; just <just> shadow; rgba [210, 210, 210, 250]; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255] |
| element | Type vmenu; id <vmenuid>; parent <scrollid>; pos (0, 0); just <just>; internal_just <internal_just>; padding_scale <padding_scale> |
| SetScreenElementProps | id <vmenuid>; rot_angle <rot_angle> |
| SetScreenElementProps | id <vmenuid> dont_allow_wrap |
| SetScreenElementProps | id <vmenuid>; spacing_between <spacing> |
| SetScreenElementProps | id <vmenuid>; internal_just [left, top] |
| SetScreenElementProps | id <vmenuid>; internal_just [right, top] |
| SetScreenElementProps | id <scrollid>; exclusive_device 0 |
| SetScreenElementProps | id <vmenuid>; exclusive_device 0 |
| element | Type TextElement; parent <vmenuid>; font <font>; Text <song_title>; scale <font_size>; just [left, top]; rgba [210, 210, 210, 250] |

#### `create_menu_backdrop`

| Call | Values |
| --- | --- |
| element | Type containerelement; id menu_backdrop_container; parent root_window; pos (0, 0); just [left, top] |
| element | Type SpriteElement; id menu_backdrop; parent menu_backdrop_container; texture <texture>; pos (640, 360); dims (1280, 720); just [center, center]; rgba <rgba>; z_priority <z_priority> |

#### `fit_text_in_rectangle`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; scale scale_pair (= ( (1, 0) * x_scale (= ( x_dim (= ( <dims> . (1, 0) )) / <width> )) * <start_x_scale> + (0, 1) * y_scale (= ( y_dim (= ( <dims> . (0, 1) )) / <height> )) * <start_y_scale> )) |
| SetScreenElementProps | id <id>; pos <pos> |

#### `add_user_control_helper`

| Call | Values |
| --- | --- |
| element | Type containerelement; id user_control_container; parent root_window; pos (0, 0) |
| element | Type TextElement; parent user_control_container; font gh3_button_font (= buttonsxenon); Text buttonchar (= ""); pos (-4, 653.2); scale 0.4; just [left, top]; rgba [255, 255, 255, 255]; z_priority ( <z> + 0.1 ) |
| element | Type TextElement; parent user_control_container; font user_control_text_font (= fontgrid_title_gh3); Text <Text>; pos (20, 658); scale 0.44; just [left, top]; rgba user_control_pill_text_color (= [180, 180, 180, 255]); z_priority ( <z> + 0.1 ) |
| SetScreenElementProps | id <id>; scale 0.44 |
| element | Type TextElement; id <textid>; parent user_control_container; font user_control_text_font (= fontgrid_title_gh3); Text <Text>; pos (20, 658); scale 0.44; just [left, top]; rgba user_control_pill_text_color (= [180, 180, 180, 255]); z_priority ( <z> + 0.1 ) |
| SetScreenElementProps | id <id>; scale 0.44 |
| element | Type TextElement; id <buttonid>; parent user_control_container; font gh3_button_font (= buttonsxenon); Text buttonchar (= ""); pos (-4, 653.2); scale 0.4; just [left, top]; rgba [255, 255, 255, 255]; z_priority ( <z> + 0.1 ) |
| SetScreenElementProps | id textid (= <id>); pos ( <screenelementpos> + (50, 0) * scale (= user_control_pill_scale (= 0.4)) ) |
| element | Type SpriteElement; parent user_control_container; texture Control_pill_body; pos ( pos (= ( pos (= ( (0, 1) * ( user_control_pill_y_position ) )) + (0, 1) * ( scale (= user_control_pill_scale (= 0.4)) * 3 ) )) + (0, -0.5) * pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) ); dims ( (1, 0) * pill_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) + (0, 1) * pill_height (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) + pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) )) ); just [left, top]; rgba user_control_pill_color (= [20, 20, 20, 155]); z_priority <z> |
| element | Type SpriteElement; parent user_control_container; texture Control_pill_end; pos ( pos (= ( pos (= ( (0, 1) * ( user_control_pill_y_position ) )) + (0, 1) * ( scale (= user_control_pill_scale (= 0.4)) * 3 ) )) + (0, -0.5) * pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) ); dims ( (1, 0) * ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width ) + (0, 1) * pill_height (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) + pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) )) ); just [right, top]; rgba user_control_pill_color (= [20, 20, 20, 155]); z_priority <z> flip_v |
| element | Type SpriteElement; parent user_control_container; texture Control_pill_end; pos ( pos (= ( pos (= ( (0, 1) * ( user_control_pill_y_position ) )) + (0, 1) * ( scale (= user_control_pill_scale (= 0.4)) * 3 ) )) + (0, -0.5) * pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) + (1, 0) * pill_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) ); dims ( (1, 0) * ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width ) + (0, 1) * pill_height (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) + pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) )) ); just [left, top]; rgba user_control_pill_color (= [20, 20, 20, 155]); z_priority <z> |
| element | Type TextElement; id textid (= <id>); parent user_control_container; font user_control_text_font (= fontgrid_title_gh3); Text <Text>; pos (20, 659.2); scale 0.44; just [left, top]; rgba user_control_pill_text_color (= [180, 180, 180, 255]); z_priority ( <z> + 0.1 ) |
| SetScreenElementProps | id <id>; scale 0.44 |
| element | Type TextElement; id buttonid (= <id>); parent user_control_container; font gh3_button_font (= buttonsxenon); Text buttonchar (= ""); pos (-4, 654.4); scale 0.48000001; just [left, top]; rgba [255, 255, 255, 255]; z_priority ( <z> + 0.1 ) |
| SetScreenElementProps | id textid (= <id>); pos ( <screenelementpos> + (50, 0) * scale (= user_control_pill_scale (= 0.4)) ) |

#### `user_control_build_pills`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <pill_id>; parent user_control_container; texture Control_pill_body; pos ( pos (= ( (1, 0) * initial_pill_x (= ( 640 + -1 * ( ( num_user_control_helpers / 2 ) * max_pill_width (= ( ( ( action_safe_width_for_helpers - ( ( user_control_pill_gap * scale (= user_control_pill_scale (= 0.4)) ) * ( num_user_control_helpers - 1 ) ) ) / ( num_user_control_helpers ) ) - ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width * 2 ) )) ) - ( ( 0.5 * user_control_pill_gap * scale (= user_control_pill_scale (= 0.4)) ) * ( num_user_control_helpers -1 ) ) )) + (0, 1) * ( user_control_pill_y_position ) + (0, 0.8) * ( scale (= user_control_pill_scale (= 0.4)) ) )) + (0, -0.5) * pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) ); dims ( (1, 0) * pill_width (= ( max_pill_width (= ( ( ( action_safe_width_for_helpers - ( ( user_control_pill_gap * scale (= user_control_pill_scale (= 0.4)) ) * ( num_user_control_helpers - 1 ) ) ) / ( num_user_control_helpers ) ) - ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width * 2 ) )) )) + (0, 1) * pill_height (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) + pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) )) ); just [left, top]; rgba user_control_pill_color (= [20, 20, 20, 155]); z_priority <z> |
| element | Type SpriteElement; id <pill_l_id>; parent user_control_container; texture Control_pill_end; pos ( pos (= ( (1, 0) * initial_pill_x (= ( 640 + -1 * ( ( num_user_control_helpers / 2 ) * max_pill_width (= ( ( ( action_safe_width_for_helpers - ( ( user_control_pill_gap * scale (= user_control_pill_scale (= 0.4)) ) * ( num_user_control_helpers - 1 ) ) ) / ( num_user_control_helpers ) ) - ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width * 2 ) )) ) - ( ( 0.5 * user_control_pill_gap * scale (= user_control_pill_scale (= 0.4)) ) * ( num_user_control_helpers -1 ) ) )) + (0, 1) * ( user_control_pill_y_position ) + (0, 0.8) * ( scale (= user_control_pill_scale (= 0.4)) ) )) + (0, -0.5) * pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) ); dims ( (1, 0) * ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width ) + (0, 1) * pill_height (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) + pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) )) ); just [right, top]; rgba user_control_pill_color (= [20, 20, 20, 155]); z_priority <z> flip_v |
| element | Type SpriteElement; id <pill_r_id>; parent user_control_container; texture Control_pill_end; pos ( pos (= ( (1, 0) * initial_pill_x (= ( 640 + -1 * ( ( num_user_control_helpers / 2 ) * max_pill_width (= ( ( ( action_safe_width_for_helpers - ( ( user_control_pill_gap * scale (= user_control_pill_scale (= 0.4)) ) * ( num_user_control_helpers - 1 ) ) ) / ( num_user_control_helpers ) ) - ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width * 2 ) )) ) - ( ( 0.5 * user_control_pill_gap * scale (= user_control_pill_scale (= 0.4)) ) * ( num_user_control_helpers -1 ) ) )) + (0, 1) * ( user_control_pill_y_position ) + (0, 0.8) * ( scale (= user_control_pill_scale (= 0.4)) ) )) + (0, -0.5) * pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) + (1, 0) * max_pill_width (= ( ( ( action_safe_width_for_helpers - ( ( user_control_pill_gap * scale (= user_control_pill_scale (= 0.4)) ) * ( num_user_control_helpers - 1 ) ) ) / ( num_user_control_helpers ) ) - ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width * 2 ) )) ); dims ( (1, 0) * ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width ) + (0, 1) * pill_height (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) + pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) )) ); just [left, top]; rgba user_control_pill_color (= [20, 20, 20, 155]); z_priority <z> |

#### `align_user_control_with_x`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <textid>; pos new_text_pos (= ( text_pos (= <screenelementpos>) - (1, 0) * midpoint_diff (= ( text_button_midpoint (= ( top_left (= <screenelementpos>) . (1, 0) + 0.5 * pill_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) - <x> )) )) |
| SetScreenElementProps | id <buttonid>; pos new_button_pos (= ( button_pos (= <screenelementpos>) - (1, 0) * midpoint_diff (= ( text_button_midpoint (= ( top_left (= <screenelementpos>) . (1, 0) + 0.5 * pill_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) - <x> )) )) |

#### `user_control_build_super_pill`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <buttonid>; pos ( calc_pos (= ( <calc_pos> - (1, 0) * midpoint_diff (= ( holy_midpoint_batman (= ( leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) + 0.5 * whole_pill_width (= ( rightmost (= ( right_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) + button_text_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) )) - leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) )) )) - 640 )) )) ) |
| SetScreenElementProps | id <textid>; pos ( calc_pos (= ( <calc_pos> - (1, 0) * midpoint_diff (= ( holy_midpoint_batman (= ( leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) + 0.5 * whole_pill_width (= ( rightmost (= ( right_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) + button_text_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) )) - leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) )) )) - 640 )) )) + (50, 7) * scale (= user_control_pill_scale (= 0.4)) ) |
| SetScreenElementProps | id <textid>; pos ( calc_pos (= ( <calc_pos> - (1, 0) * midpoint_diff (= ( holy_midpoint_batman (= ( leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) + 0.5 * whole_pill_width (= ( rightmost (= ( right_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) + button_text_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) )) - leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) )) )) - 640 )) )) + (100, 7) * scale (= user_control_pill_scale (= 0.4)) ) |
| element | Type SpriteElement; id user_control_super_pill_object_main; parent user_control_container; texture Control_pill_body; pos ( pos (= ( (1, 0) * ( leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) - midpoint_diff (= ( holy_midpoint_batman (= ( leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) + 0.5 * whole_pill_width (= ( rightmost (= ( right_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) + button_text_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) )) - leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) )) )) - 640 )) ) + (0, 1) * user_control_pill_y_position )) + (0, -0.5) * pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) ); dims ( (1, 0) * whole_pill_width (= ( rightmost (= ( right_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) + button_text_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) )) - leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) )) + (0, 1) * pill_height (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) + pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) )) ); just [left, top]; rgba user_control_pill_color (= [20, 20, 20, 155]); z_priority <z> |
| element | Type SpriteElement; id user_control_super_pill_object_l; parent user_control_container; texture Control_pill_end; pos ( pos (= ( (1, 0) * ( leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) - midpoint_diff (= ( holy_midpoint_batman (= ( leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) + 0.5 * whole_pill_width (= ( rightmost (= ( right_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) + button_text_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) )) - leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) )) )) - 640 )) ) + (0, 1) * user_control_pill_y_position )) + (0, -0.5) * pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) ); dims ( (1, 0) * ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width ) + (0, 1) * pill_height (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) + pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) )) ); just [right, top]; rgba user_control_pill_color (= [20, 20, 20, 155]); z_priority <z> flip_v |
| element | Type SpriteElement; id user_control_super_pill_object_r; parent user_control_container; texture Control_pill_end; pos ( pos (= ( (1, 0) * ( leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) - midpoint_diff (= ( holy_midpoint_batman (= ( leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) + 0.5 * whole_pill_width (= ( rightmost (= ( right_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) + button_text_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) )) - leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) )) )) - 640 )) ) + (0, 1) * user_control_pill_y_position )) + (0, -0.5) * pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) + (1, 0) * whole_pill_width (= ( rightmost (= ( right_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) + button_text_width (= ( (1, 0) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (1, 0) . top_left (= <screenelementpos>) )) )) )) - leftmost (= ( left_x (= ( (1, 0) . pos (= ( (0, 1) * user_control_pill_y_position )) )) )) )) ); dims ( (1, 0) * ( scale (= user_control_pill_scale (= 0.4)) * user_control_pill_end_width ) + (0, 1) * pill_height (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) + pill_y_offset (= ( pill_height (= ( (0, 1) . bottom_right (= ( bottom_right (= <screenelementpos>) + (1, 0) * <width> + (0, 1) * <height> )) - (0, 1) . top_left (= <screenelementpos>) )) * 0.2 )) )) ); just [left, top]; rgba user_control_pill_color (= [20, 20, 20, 155]); z_priority <z> |

### guitar_movies.qb


#### `create_movie_viewport`

| Call | Values |
| --- | --- |
| element | Type viewportelement; id ( <movie_viewport> . id ); parent root_window; texture ( <movie_viewport> . texture ); pos (2000, 200); dims (64, 64); just [center, center]; alpha 1; style ( <movie_viewport> . viewport_style ) |

### guitar_pause.qb


#### `setup_pause`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |

#### `create_gh3_pause_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id Pause_Menu; parent root_window; pos (0, 0); just [left, top] |

#### `destroy_gh3_pause_menu`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id hud_window; alpha 1 |

#### `create_generic_backdrop`

| Call | Values |
| --- | --- |
| element | Type containerelement; id generic_backdrop_container; parent root_window; pos (0, 0); just [left, top] |
| element | Type SpriteElement; id pause_backdrop; parent generic_backdrop_container; texture Venue_BG; pos (640, 360); dims (1280, 720); just [center, center]; rgba [255, 255, 255, 255]; alpha 1; z_priority 0 |
| DoScreenElementMorph | id hud_window; alpha 0; time 0.5 |

### guitar_practice.qb


#### `practicemode_init`

| Call | Values |
| --- | --- |
| element | Type containerelement; id practice_container; parent root_window; pos (0, 0) |
| element | Type TextElement; id practice_sectiontext; parent practice_container; font practice_font (= fontgrid_title_gh3); pos (640, 160); scale (1.1, 0.9); just [center, top]; rgba [255, 255, 255, 255]; alpha 0; z_priority 3 |

#### `practicemode_section`

| Call | Values |
| --- | --- |
| DoMorph | id practice_sectiontext; alpha 1; time 0.5 |
| DoMorph | id practice_sectiontext; alpha 0; time 0.5 |
| DoMorph | id practice_sectiontext; alpha 0; time 0.5 |
| DoMorph | id practice_sectiontext; alpha 1; time 0.5 |

### guitar_score.qb


#### `update_score`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <Wheel_100000> |
| SetScreenElementProps | id <Wheel_10000> |
| SetScreenElementProps | id <Wheel_1000> |
| SetScreenElementProps | id <Wheel_100> |
| SetScreenElementProps | id <Wheel_10> |
| SetScreenElementProps | id <Wheel_1> |
| DoScreenElementMorph | id <Bulb0>; alpha 0 |
| DoScreenElementMorph | id <Bulb_Lit0>; alpha 1 |
| DoScreenElementMorph | id <Bulb0>; alpha 1 |
| DoScreenElementMorph | id <Bulb_Lit0>; alpha 0 |
| DoScreenElementMorph | id <Bulb1>; alpha 0 |
| DoScreenElementMorph | id <Bulb_Lit1>; alpha 1 |
| DoScreenElementMorph | id <Bulb1>; alpha 1 |
| DoScreenElementMorph | id <Bulb_Lit1>; alpha 0 |
| DoScreenElementMorph | id <Bulb2>; alpha 0 |
| DoScreenElementMorph | id <Bulb_Lit2>; alpha 1 |
| DoScreenElementMorph | id <Bulb2>; alpha 1 |
| DoScreenElementMorph | id <Bulb_Lit2>; alpha 0 |
| DoScreenElementMorph | id <Bulb3>; alpha 0 |
| DoScreenElementMorph | id <Bulb_Lit3>; alpha 1 |
| DoScreenElementMorph | id <Bulb3>; alpha 1 |
| DoScreenElementMorph | id <Bulb_Lit3>; alpha 0 |
| DoScreenElementMorph | id <Bulb4>; alpha 0 |
| DoScreenElementMorph | id <Bulb_Lit4>; alpha 1 |
| DoScreenElementMorph | id <Bulb4>; alpha 1 |
| DoScreenElementMorph | id <Bulb_Lit4>; alpha 0 |
| DoScreenElementMorph | id <Bulb5>; alpha 0 |
| DoScreenElementMorph | id <Bulb_Lit5>; alpha 1 |
| DoScreenElementMorph | id <Bulb5>; alpha 1 |
| DoScreenElementMorph | id <Bulb_Lit5>; alpha 0 |
| SetScreenElementProps | id <Needle> |
| DoScreenElementMorph | id <dark_bulb>; alpha 0 |
| DoScreenElementMorph | id <lit_bulb>; alpha 1 |
| DoScreenElementMorph | id <dark_bulb>; alpha 1 |
| DoScreenElementMorph | id <lit_bulb>; alpha 0 |
| DoScreenElementMorph | id <multiplier_element>; alpha 1 |
| DoScreenElementMorph | id <multiplier_element>; alpha 0 |

### guitar_starpower.qb


#### `show_star_power_ready`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; pos original_pos (= ( ( hud_screen_elements [0] . pos ) - (0, 20) )); scale 4; rgba [190, 225, 255, 250]; alpha 0; rot_angle 3 |
| DoMorph | id <arg> id; pos original_pos (= ( ( hud_screen_elements [0] . pos ) - (0, 20) )); scale 1.2; alpha 1; rot_angle -3; time 0.3; motion ease_in |
| DoMorph | id <arg> id; pos original_pos (= ( ( hud_screen_elements [0] . pos ) - (0, 20) )); scale 1.8; rot_angle 4; time 0.3; motion ease_out |
| DoMorph | id <arg> id; pos original_pos (= ( ( hud_screen_elements [0] . pos ) - (0, 20) )); scale 1.2; rgba [145, 215, 235, 250]; rot_angle -5; time 0.3; motion ease_in |
| DoMorph | id <arg> id; pos original_pos (= ( ( hud_screen_elements [0] . pos ) - (0, 20) )); alpha 1; rot_angle -7; time 0.08; motion ease_out |
| DoMorph | id <arg> id; pos original_pos (= ( ( hud_screen_elements [0] . pos ) - (0, 20) )); rot_angle 0; motion ease_out |
| DoMorph | id <arg> id; pos ( original_pos (= ( ( hud_screen_elements [0] . pos ) - (0, 20) )) - (0, 230) ); scale 0.6; alpha 0; time 0.3; motion ease_in |

#### `show_coop_raise_axe_for_starpower`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; pos original_pos (= ( ( hud_screen_elements [10] . pos ) + (225, -60) )); scale 0; alpha 1 |
| DoScreenElementMorph | id <id_cont>; pos original_pos_cont (= ( ( hud_screen_elements [10] . pos ) + (225, -30) )); scale 0; alpha 1 |
| DoScreenElementMorph | id <id>; scale 0.7; time 0.2 |
| DoScreenElementMorph | id <id_cont>; scale 1; time 0.2 |
| DoScreenElementMorph | id <id>; rot_angle -4; time 0.1 |
| DoScreenElementMorph | id <id_cont>; rot_angle -4; time 0.1 |
| DoScreenElementMorph | id <id>; rot_angle 0 |
| DoScreenElementMorph | id <id_cont>; rot_angle 0 |
| DoScreenElementMorph | id <id>; pos ( original_pos (= ( ( hud_screen_elements [10] . pos ) + (225, -60) )) - (0, 400) ); scale 0.35; time 0.35000002 |
| DoScreenElementMorph | id <id_cont>; pos ( original_pos_cont (= ( ( hud_screen_elements [10] . pos ) + (225, -30) )) - (0, 400) ); scale 0.5; time 0.35000002 |

### highway_2d.qb


#### `Set2DHighwaySpeed`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; materialprops [ { name = m_velocityV property = <Speed> } |
| SetScreenElementProps | id <id>; materialprops [ { name = m_tiling property = ( ghighwaytiling ) } |

#### `Set2DHighwayFade`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; materialprops [ |

#### `Set2DGemFade`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; materialprops [ |

### bootup_menu_flow.qb


#### `handle_signin_changed`

| Call | Values |
| --- | --- |
| backdrop | z_priority 100000 |

### gamma_brightness_menu.qb


#### `create_gamma_brightness_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id gamma_warning_container; parent root_window; pos (0, 0) |
| menu | menu_pos (0, 340); scrollid scrolling_gamma_warning; vmenuid vmenu_gamma_warning |
| element | Type SpriteElement; parent gamma_warning_container; pos (640, 360); dims (1280, 720); just [center, center]; rgba [50, 50, 50, 255] |
| SetScreenElementProps | id vmenu_gamma_warning; dims (1280, 720); internal_just [center, top] |
| element | Type TextElement; parent gamma_warning_container; font header_font (= text_a5); Text "BRIGHTNESS"; pos (640, 280); scale 1.5; just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 100 |
| element | Type TextElement; id gamma_brightness_text; parent vmenu_gamma_warning; font menu_font (= fontgrid_title_gh3); Text <brightness_text>; scale 1.25; rgba [223, 223, 223, 255]; z_priority 100 |

#### `gamma_brightness_menu_change`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id gamma_brightness_text; Text <brightness_text> |

### guitar_training_advanced_tutorial.qb


#### `training_4_2_show_guitar`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id guitar_sprite; parent training_container; texture training_guitar; pos (630, 400); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 4; rot_angle 0 |

#### `training_4_2_zoom_guitar`

| Call | Values |
| --- | --- |
| DoMorph | id guitar_sprite; pos (1100, 400); scale (1, 1); time 0.75 |

#### `training_4_2_wait_for_hammeron_complete`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_press_note`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <note_tuned>; parent training_container; texture training_guitar_button_tuned; pos ( (442, 396) + (1, 0) * ( <note> * 67 ) ); scale (0.36, 0.36); just [center, center]; rgba [255, 255, 255, 255]; z_priority 7; rot_angle 0 |

#### `training_4_2_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id lesson_title_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_4_3_explain`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_4_3_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id lesson_title_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_4_4_show_guitar`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id guitar_sprite; parent training_container; texture training_guitar; pos (630, 400); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 4; rot_angle 0 |

#### `training_4_4_zoom_guitar`

| Call | Values |
| --- | --- |
| DoMorph | id guitar_sprite; pos (1100, 400); scale (1, 1); time 0.75 |

#### `training_4_4_wait_for_pulloff_complete`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_4_4_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id lesson_title_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_4_5_wait_for_hammerons`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_4_5_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id lesson_title_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |
| element | Type TextElement; id lesson_title_text; parent training_container; font training_font (= text_a4); Text "Advanced Techniques Tutorial Complete!"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_advanced_techniques_tutorial_1_end`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |

### guitar_training_basic_tutorial.qb


#### `training_create_narrator_icons`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id god_icon; parent training_container; texture training_narrator_god; pos (280, 140); scale (1.4, 1.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id lou_icon; parent training_container; texture training_narrator_lou; pos (280, 140); scale (1.4, 1.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |

#### `training_1_1_show_guitar`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id guitar_sprite; parent training_container; texture training_guitar; pos (630, 400); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 4; rot_angle 0 |

#### `training_create_fret_finger_sprites`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id hand_wrist; parent training_container; texture training_hand_wrist; pos (455, 362); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id fret_none_sprite; parent training_container; texture training_hand_button_none; pos (407, 430); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id fret_green_sprite; parent training_container; texture training_hand_button_g; pos (407, 430); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id fret_red_sprite; parent training_container; texture training_hand_button_r; pos (407, 430); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id fret_yellow_sprite; parent training_container; texture training_hand_button_y; pos (407, 430); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id fret_green_red_sprite; parent training_container; texture training_hand_button_gr; pos (407, 430); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id fret_green_red_yellow_sprite; parent training_container; texture training_hand_button_gry; pos (407, 430); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |

#### `pose_strum_fingers`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id id (= strum_down_sprite); alpha 1 |
| DoScreenElementMorph | id hand_id (= hand_strum_up_sprite); alpha 1 |

#### `training_create_strum_sprites`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id strum_middle_sprite; parent training_container; texture training_guitar_strum; pos (850, 400); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id strum_up_sprite; parent training_container; texture training_guitar_strum_up; pos (850, 400); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id strum_down_sprite; parent training_container; texture training_guitar_strum_down; pos (850, 400); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id hand_strum_middle_sprite; parent training_container; texture training_hand_strum; pos (945, 360); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 6; rot_angle 0 |
| element | Type SpriteElement; id hand_strum_up_sprite; parent training_container; texture training_hand_strum_up; pos (945, 360); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 6; rot_angle 0 |
| element | Type SpriteElement; id hand_strum_down_sprite; parent training_container; texture training_hand_strum_down; pos (945, 360); scale (0.4, 0.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 6; rot_angle 0 |

#### `training_1_1_zoom_guitar`

| Call | Values |
| --- | --- |
| DoMorph | id guitar_sprite; pos (1100, 400); scale (1, 1); time 0.75 |

#### `training_1_1_wait_for_tuning_complete`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_strummed_guitar`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <note_tuned>; parent training_container; texture training_guitar_button_tuned; pos (442, 396); scale (0.36, 0.36); just [center, center]; rgba [255, 255, 255, 255]; z_priority 7; rot_angle 0 |

#### `training_1_1_tuning_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_1_2_start_gem_scroller`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_1_2_show_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_1_3_start_gem_scroller`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_1_3_show_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_1_4_start_gem_scroller`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_1_4_show_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_1_5_start_gem_scroller`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_1_5_show_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_1_6_complete`

| Call | Values |
| --- | --- |
| element | Type TextElement; id lesson_title_text; parent training_container; font training_font (= text_a4); Text "Basic Tutorial Complete!"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_basic_tutorial_1_end`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |

#### `create_pressed_note_sprites`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id green_pressed_sprite; parent training_container; texture training_guitar_button_down; pos (441, 396); scale (0.36, 0.36); just [center, center]; rgba [0, 165, 130, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id red_pressed_sprite; parent training_container; texture training_guitar_button_down; pos (508, 396); scale (0.36, 0.36); just [center, center]; rgba [230, 80, 90, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id yellow_pressed_sprite; parent training_container; texture training_guitar_button_down; pos (575, 396); scale (0.36, 0.36); just [center, center]; rgba [220, 160, 25, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id blue_pressed_sprite; parent training_container; texture training_guitar_button_down; pos (642, 396); scale (0.36, 0.36); just [center, center]; rgba [0, 135, 210, 255]; z_priority 5; rot_angle 0 |
| element | Type SpriteElement; id orange_pressed_sprite; parent training_container; texture training_guitar_button_down; pos (709, 396); scale (0.36, 0.36); just [center, center]; rgba [215, 120, 40, 255]; z_priority 5; rot_angle 0 |

#### `training_hit_note`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id id (= hit_orange_sprite); parent training_container; texture training_guitar_button_down; pos pos (= ( (442, 396) + (1, 0) * ( <note> * 67 ) )); scale (0.36, 0.36); just [center, center]; rgba rgba (= [215, 120, 40, 255]); z_priority 6; rot_angle 0 |
| DoScreenElementMorph | id id (= hit_orange_sprite); scale (0.66599996, 0.66599996); alpha 0; time 0.25 |

### guitar_training_battle_tutorial.qb


#### `training_3_1_wait_for_star_power`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_3_1_show_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `prepare_gem_scroller_for_lesson_3_2`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_3_2_show_lesson`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id guitar_sprite; parent training_container; texture training_guitar_small; pos (400, 400); scale (0.8, 0.8); just [center, center]; rgba [255, 255, 255, 255]; z_priority 50; rot_angle 45 |
| DoScreenElementMorph | id guitar_sprite; rot_angle 0; time 1 |
| DoScreenElementMorph | id guitar_sprite; rot_angle 45; time 0 |

#### `training_3_2_show_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_3_3_show_lesson`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_3_3_show_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_3_4_show_lesson`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_3_4_show_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Guitar Battle Tutorial Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_basic_tutorial_3_end`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |

### guitar_training_funcs.qb


#### `training_create_lesson_and_task_headers`

| Call | Values |
| --- | --- |
| element | Type containerelement; id training_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; id lesson_header_rect; parent training_container; pos (350, 55); dims (320, 200); just [left, top]; rgba training_rect_color (= [0, 0, 0, 80]); z_priority 4.9 |
| element | Type TextElement; id lesson_header_text; parent training_container; font training_font (= text_a4); Text "LESSON 0: DEFAULT"; pos (360, 65); scale 0.6; just [left, top]; rgba training_header_color (= [110, 190, 190, 255]); z_priority 5 |
| element | Type textblockelement; id lesson_header_body; parent training_container; font training_font (= text_a4); Text "1. Don't suck you bastard / 2. I mean it!!!"; pos (360, 95); dims dims (= ( (1, 0) * scale_mult (= ( 1 / scale (= training_text_scale (= 0.6)) )) * <width> + (0, 1) * scale_mult (= ( 1 / scale (= training_text_scale (= 0.6)) )) * <height> + (-10, -10) )); scale 0.6; just [left, top]; internal_just [left, top]; rgba training_text_color (= [165, 165, 165, 255]); z_priority 5 |
| element | Type SpriteElement; id task_header_rect; parent training_container; pos (1050, 55); dims (250, 200); just [right, top]; rgba training_rect_color (= [0, 0, 0, 80]); z_priority 4.9 |
| element | Type TextElement; id task_header_text; parent training_container; font training_font (= text_a4); Text "TASK: "; pos ( task_header_rect_pos (= (1050, 55)) - (1, 0) * <width> + (10, 10) ); scale 0.6; just [left, top]; rgba training_header_color (= [110, 190, 190, 255]); z_priority 5 |
| element | Type textblockelement; id task_header_body; parent training_container; font training_font (= text_a4); Text " "; pos ( task_header_rect_pos (= (1050, 55)) - (1, 0) * <width> + (10, 40) ); dims dims (= ( (1, 0) * scale_mult (= ( 1 / scale (= training_text_scale (= 0.6)) )) * <width> + (0, 1) * scale_mult (= ( 1 / scale (= training_text_scale (= 0.6)) )) * <height> + (-10, -10) )); scale 0.6; just [left, top]; internal_just [left, top]; rgba training_text_color (= [165, 165, 165, 255]); z_priority 5 |
| element | Type SpriteElement; id temp_vo_sub_rect; parent training_container; pos (640, 460); dims (600, 175); just [center, top]; rgba training_rect_color (= [0, 0, 0, 80]) |
| element | Type textblockelement; id temp_vo_sub_body; parent training_container; font training_font (= text_a4); Text "Temporary voice over substitute."; pos text_block_pos (= ( (640, 460) - (1, 0) * 0.5 * <width> + (10, 10) )); dims dims (= ( (1, 0) * scale_mult (= ( 1 / scale (= training_text_scale (= 0.6)) )) * <width> + (0, 1) * scale_mult (= ( 1 / scale (= training_text_scale (= 0.6)) )) * <height> + (-10, -10) )); scale 0.6; just [left, top]; internal_just [left, top]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_hide_lesson_header`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id lesson_header_rect; alpha 0 |
| DoScreenElementMorph | id lesson_header_text; alpha 0 |
| DoScreenElementMorph | id lesson_header_body; alpha 0 |

#### `training_show_lesson_header`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id lesson_header_rect; alpha 1 |
| DoScreenElementMorph | id lesson_header_text; alpha 1 |
| DoScreenElementMorph | id lesson_header_body; alpha 1 |

#### `training_hide_task_header`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id task_header_rect; alpha 0 |
| DoScreenElementMorph | id task_header_text; alpha 0 |
| DoScreenElementMorph | id task_header_body; alpha 0 |

#### `training_show_task_header`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id task_header_rect; alpha 1 |
| DoScreenElementMorph | id task_header_text; alpha 1 |
| DoScreenElementMorph | id task_header_body; alpha 1 |

#### `training_set_lesson_header_text`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id lesson_header_text; Text <Text> |

#### `training_set_lesson_header_body`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id lesson_header_body; Text <Text> |

#### `training_set_task_header_body`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id task_header_body; Text <Text> |

#### `training_hide_vo_sub`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id temp_vo_sub_rect; alpha 0 |
| DoScreenElementMorph | id temp_vo_sub_body; alpha 0 |

#### `training_show_vo_sub`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id temp_vo_sub_rect; alpha 1 |
| DoScreenElementMorph | id temp_vo_sub_body; alpha 1 |

#### `training_add_arrow`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; parent training_container; texture training_arrow_blue; pos <pos>; scale <scale>; just [center, bottom]; rgba [255, 255, 255, 255]; z_priority <z>; rot_angle <rot> |

#### `training_make_pointer_point_now`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; pos ( new_pos (= ( <initial_pos> + <phase_direction> * ( training_arrow_movement_distance ) * phase (= 0) )) ) |

#### `set_vo_sub_text`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id temp_vo_sub_body; Text <Text> |

#### `create_training_pause_handler`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_create_pause_backdrop`

| Call | Values |
| --- | --- |
| element | Type containerelement; id training_backdrop_container; parent root_window; pos (0, 0); just [left, top] |
| sprite | parent training_backdrop_container; pos (416, 100); dims (224, 224); z 110; tex Dialog_Title_BG flip_v |
| sprite | parent training_backdrop_container; pos (640, 100); dims (224, 224); z 110; tex Dialog_Title_BG |
| element | Type TextElement; id lesson_song_failed_text; parent training_backdrop_container; font fontgrid_title_gh3; Text Title (= "PAUSED"); pos { (640, 217) relative }; scale (1.2, 1.2); just [center, center]; rgba [223, 223, 223, 255]; z_priority 112; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; id lesson_continue_text; parent training_backdrop_container; font fontgrid_title_gh3; Text "CONTINUE"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]); z_priority 103 |
| element | Type TextElement; id lesson_restart_text; parent training_backdrop_container; font fontgrid_title_gh3; Text "RESTART"; pos (640, 405); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]); z_priority 103 |
| element | Type TextElement; id lesson_quit_text; parent training_backdrop_container; font fontgrid_title_gh3; Text "QUIT"; pos (640, 460); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]); z_priority 103 |
| menu | menu_pos (120, 190); scrollid menu_tutorial_pause; vmenuid vmenu_tutorial_pause; use_backdrop 0 |

#### `tutorial_pause_set_highlight`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id lesson_continue_text; rgba training_text_color (= [165, 165, 165, 255]) |
| SetScreenElementProps | id lesson_restart_text; rgba training_text_color (= [165, 165, 165, 255]) |
| SetScreenElementProps | id lesson_quit_text; rgba training_text_color (= [165, 165, 165, 255]) |
| SetScreenElementProps | id lesson_continue_text; rgba [232, 232, 232, 232] |
| SetScreenElementProps | id lesson_restart_text; rgba [232, 232, 232, 232] |
| SetScreenElementProps | id lesson_quit_text; rgba [232, 232, 232, 232] |

#### `tutorial_quit`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |

#### `safe_show`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; alpha 1 |

#### `safe_hide`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; alpha 0 |

#### `training_display_notes_hit`

| Call | Values |
| --- | --- |
| element | Type TextElement; id notes_hit_text; parent training_container; font training_font (= text_a4); Text <hit_text>; pos (920, 225); scale 0.7; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]); z_priority 50 |

#### `training_show_title`

| Call | Values |
| --- | --- |
| element | Type TextElement; id lesson_title_text; parent training_container; font fontgrid_title_gh3; Text <Title>; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]); shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |

#### `training_create_quit_warning_backdrop`

| Call | Values |
| --- | --- |
| element | Type containerelement; id training_backdrop_container; parent root_window; pos (0, 0); just [left, top] |
| sprite | parent training_backdrop_container; pos (416, 100); dims (224, 224); z 110; tex Dialog_Title_BG flip_v |
| sprite | parent training_backdrop_container; pos (640, 100); dims (224, 224); z 110; tex Dialog_Title_BG |
| element | Type TextElement; id lesson_song_failed_text; parent training_backdrop_container; font fontgrid_title_gh3; Text Title (= "WARNING"); pos { (640, 217) relative }; scale (1.2, 1.2); just [center, center]; rgba [223, 223, 223, 255]; z_priority 112; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type textblockelement; parent training_backdrop_container; font popup_warning_menu_font (= fontgrid_title_gh3); pos (640, 375); dims (700, 400); scale 0.6; just [center, center]; rgba g_menu_colors.light_brown (= [240, 225, 200, 255]); z_priority ( training_pause_z + 2 ) textblock (= { Text = "You will lose all unsaved progress if you quit. Are you sure you want to quit this song?" dims = (600, 400) scale = 0.6 }); shadow_offs (5, 5); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type vmenu; id options_bg_id; parent training_backdrop_container; pos (640, 482); just [center, top]; internal_just [center, center] |
| sprite | parent options_bg_id; z 112; tex Dialog_BG |
| sprite | parent options_bg_id; z 112; tex Dialog_BG flip_h |
| element | Type TextElement; id tutorial_quit_warning_cancel; parent training_backdrop_container; font popup_warning_menu_font (= fontgrid_title_gh3); Text "CANCEL"; pos (640, 533); scale (1, 1); just [center, center]; rgba [0, 0, 0, 255]; z_priority 113; font_spacing 0 |
| element | Type TextElement; id tutorial_quit_warning_quit; parent training_backdrop_container; font popup_warning_menu_font (= fontgrid_title_gh3); Text "QUIT"; pos (640, 581); scale (1, 1); just [center, center]; rgba [0, 0, 0, 255]; z_priority 113; font_spacing 0 |
| menu | menu_pos (120, 190); scrollid menu_tutorial_pause; vmenuid vmenu_tutorial_pause; use_backdrop 0 |

#### `tutorial_quit_warning_set_highlight`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id tutorial_quit_warning_cancel; rgba menu_focus_color (= [170, 80, 115, 255]) |
| DoScreenElementMorph | id tutorial_quit_warning_quit; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| DoScreenElementMorph | id tutorial_quit_warning_cancel; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| DoScreenElementMorph | id tutorial_quit_warning_quit; rgba menu_focus_color (= [170, 80, 115, 255]) |

### guitar_training_star_power_tutorial.qb


#### `training_2_1_start_gem_scroller`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_2_1_lesson_complete`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_2_2_start_gem_scroller`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_create_whammy_sprites`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id guitar_whammy_up; parent training_container; texture training_whammy_up; pos (666, 416); scale (0.7, 0.7); just [center, center]; rgba [255, 255, 255, 255]; z_priority 21; rot_angle 0 |
| element | Type SpriteElement; id guitar_whammy_down; parent training_container; texture training_whammy_down; pos (666, 416); scale (0.7, 0.7); just [center, center]; rgba [255, 255, 255, 255]; z_priority 21; rot_angle 0 |
| element | Type SpriteElement; id guitar_whammy_turn1; parent training_container; texture training_whammy_turn1; pos (666, 416); scale (0.7, 0.7); just [center, center]; rgba [255, 255, 255, 255]; z_priority 21; rot_angle 0 |
| element | Type SpriteElement; id guitar_whammy_turn2; parent training_container; texture training_whammy_turn2; pos (666, 416); scale (0.7, 0.7); just [center, center]; rgba [255, 255, 255, 255]; z_priority 21; rot_angle 0 |

#### `training_create_whammy_arrows`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id guitar_whammy_up_arrow; parent training_container; texture training_arrow_green_wham_start; pos (616, 356); scale (0.7, 0.7); just [center, center]; rgba [255, 255, 255, 255]; z_priority 21; rot_angle 0 |
| element | Type SpriteElement; id guitar_whammy_down_arrow; parent training_container; texture training_arrow_green_wham_end; pos (616, 356); scale (0.7, 0.7); just [center, center]; rgba [255, 255, 255, 255]; z_priority 21; rot_angle 0 |
| element | Type SpriteElement; id training_arrow_red_start; parent training_container; texture training_arrow_red_wham_start; pos (671, 366); scale (0.7, 0.7); just [center, center]; rgba [255, 255, 255, 255]; z_priority 21; rot_angle 0 |
| element | Type SpriteElement; id training_arrow_red_middle; parent training_container; texture training_arrow_red_wham_middle; pos (671, 366); scale (0.7, 0.7); just [center, center]; rgba [255, 255, 255, 255]; z_priority 21; rot_angle 0 |
| element | Type SpriteElement; id training_arrow_red_end; parent training_container; texture training_arrow_red_wham_end; pos (671, 366); scale (0.7, 0.7); just [center, center]; rgba [255, 255, 255, 255]; z_priority 21; rot_angle 0 |

#### `training_2_2_show_whammy`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id guitar_sprite; parent training_container; texture training_guitar_angle; pos (300, 350); scale (0.6, 0.6); just [center, center]; rgba [255, 255, 255, 255]; z_priority 20; rot_angle 0 |

#### `training_2_2_lesson_complete`

| Call | Values |
| --- | --- |
| element | Type TextElement; id tuning_complete_text; parent training_container; font training_font (= text_a4); Text "Lesson Complete"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_2_3_start_gem_scroller`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_2_3_explain`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id guitar_sprite; parent training_container; texture training_guitar_small; pos (630, 400); scale (0.8, 0.8); just [center, center]; rgba [255, 255, 255, 255]; z_priority 4; rot_angle 45 |
| DoScreenElementMorph | id guitar_sprite; rot_angle 0; time 1 |
| DoScreenElementMorph | id guitar_sprite; rot_angle 45; time 0 |
| DoScreenElementMorph | id guitar_sprite; rot_angle 0; time 1 |

#### `training_2_3_watch_for_notes_hit`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid menu_tutorial; vmenuid vmenu_tutorial; use_backdrop 0 |

#### `training_2_tutorial_complete_message`

| Call | Values |
| --- | --- |
| element | Type TextElement; id lesson_complete_text; parent training_container; font training_font (= text_a4); Text "Star Power Tutorial Complete!"; pos (640, 350); scale 1; just [center, center]; rgba training_text_color (= [165, 165, 165, 255]) |

#### `training_2_end`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |

### loading_screen.qb


#### `create_loading_screen`

| Call | Values |
| --- | --- |
| element | Type textblockelement; id loading_tip_text; parent root_window; font text_a4; Text rand_tip (= ( ( loading_screen_tips_per_venue [g_venue_index] ) . tips_array [<rand_num>] )); pos (900, 300); dims (300, 480); scale 0.8; just [center, center]; rgba [255, 255, 255, 255]; z_priority 5000; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; allow_expansion shadow |
| element | Type TextElement; id loading_text; parent root_window; font text_a10; Text 'LOADING...'; pos (1000, 580); scale 2; just [right, center]; rgba [255, 255, 255, 255]; z_priority 5000; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type containerelement; id loading_screen_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; parent loading_screen_container; texture loading_flying_static; pos (640, 360); dims (1280, 720); just [center, center] |

#### `destroy_loading_screen_spawned`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id menu_backdrop_container; alpha 0; time <time> |
| DoScreenElementMorph | id loading_screen_container; alpha 0; time <time> |

### menu_alert_popup.qb


#### `create_alert_popup`

| Call | Values |
| --- | --- |
| menu | menu_pos (485, 485); focus_color red; unfocus_color black; scrollid ap_popup_scroll; vmenuid ap_popup_vmenu |
| element | Type containerelement; id ap_popup_container; parent root_window; pos (0, 0); just [left, top] |
| element | Type SpriteElement; parent ap_popup_container; texture Venue_BG; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 1000 |
| sprite | parent ap_popup_container; pos (0, 50); dims (1240, 620); z 1004; tex Autosave_Poster |
| element | Type SpriteElement; id autosave_light_overlay; parent ap_popup_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 1099 |
| sprite | parent ap_popup_container; pos (210, 74); dims (180, 80); z 1005; tex tape_H_03 |
| sprite | parent ap_popup_container; pos (208, 77); dims (180, 80); rgba [0, 0, 0, 128]; z 1005; tex tape_H_03 |
| sprite | parent ap_popup_container; pos (760, 44); dims (180, 80); z 1005; tex tape_H_04 |
| sprite | parent ap_popup_container; pos (762, 47); dims (180, 80); rgba [0, 0, 0, 128]; z 1005; tex tape_H_04 |
| element | Type TextElement; id ap_alert_text; parent ap_popup_container; font text_a5; Text alert_text (= "WARNING"); pos (638, 540); scale 0.95; rgba [205, 180, 120, 250]; z_priority 1006 |
| sprite | parent ap_popup_container; pos (508, 556); dims (256, 48); rgba [170, 30, 55, 255]; z 1005; tex Autosave_Underline |

#### `autosave_popup_dot_progression`

| Call | Values |
| --- | --- |
| sprite | id <ap_dot_checksum>; parent ap_popup_container; pos (588, 571); dims (24, 24); rgba active_color (= ap_red (= [170, 30, 55, 255])); z 4; tex Autosave_Dot_16 |

### menu_audio_settings.qb


#### `create_audio_settings_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id aom_container; parent root_window; pos (0, 0) |
| menu | menu_pos (420, 280); focus_color gold; unfocus_color grey_182; scrollid as_scroll; vmenuid as_vmenu; exclusive_device 0; spacing 40; text_right |
| element | Type SpriteElement; parent aom_container; texture menu_pause_frame_banner; pos (640, 540); just [center, center]; z_priority 200 |
| element | Type TextElement; parent <id>; font text_a6; Text "AUDIO"; pos (125, 53); scale 0.8; rgba [170, 90, 30, 255] |
| element | Type SpriteElement; id pause_helper_text_bg; parent pause_menu_frame_container; texture Control_pill_body; pos (640, 606); just [center, center]; rgba [90, 85, 100, 255]; z_priority 92 |
| element | Type TextElement; parent pause_menu_frame_container; font text_a6; Text <player_paused_text>; pos (640, 609); scale (0.45000002, 0.6); just [center, center]; rgba [170, 120, 100, 255]; z_priority 100 |
| element | Type SpriteElement; parent pause_menu_frame_container; texture Control_pill_end; pos ( (640, 606) - <width> * (0.5, 0) ); just [right, center]; rgba [90, 85, 100, 255]; z_priority ( z (= 100) -8 ); flip_v |
| element | Type SpriteElement; parent pause_menu_frame_container; texture Control_pill_end; pos ( (640, 606) + <width> * (0.5, 0) ); just [left, center]; rgba [90, 85, 100, 255]; z_priority ( z (= 100) -8 ) |
| sprite | parent aom_container; pos (725, 295); dims (96, 96); just [center, center]; rgba [150, 150, 150, 255]; z 150; tex Options_Audio_Knob |
| sprite | parent aom_container; pos (825, 365); dims (96, 96); just [center, center]; rgba [150, 150, 150, 255]; z 150; tex Options_Audio_Knob |
| sprite | parent aom_container; pos (725, 440); dims (96, 96); just [center, center]; rgba [150, 150, 150, 255]; z 150; tex Options_Audio_Knob |
| sprite | id aom_knob_line_1; parent aom_container; pos (725, 295); dims (48, 12); just [1, 0]; rgba [230, 190, 70, 255]; z 151; tex Options_Audio_Knob_Line |
| sprite | id aom_knob_line_2; parent aom_container; pos (825, 365); dims (48, 12); just [1, 0]; rgba [230, 190, 70, 255]; z 151; tex Options_Audio_Knob_Line |
| sprite | id aom_knob_line_3; parent aom_container; pos (725, 440); dims (48, 12); just [1, 0]; rgba [230, 190, 70, 255]; z 151; tex Options_Audio_Knob_Line |
| menu | menu_pos (480, 100); scrollid as_scroll; vmenuid as_vmenu; spacing 105; exclusive_device 0 |
| backdrop | texture Venue_BG |
| element | Type SpriteElement; id as_light_overlay; parent aom_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 99 |
| sprite | parent aom_container; pos (340, 40); dims (672, 672); tex Options_Audio_Poster |
| sprite | parent aom_container; pos (360, 40); dims (192, 96); z 10; rot_angle -20; tex Tape_H_01 |
| sprite | parent aom_container; pos (360, 48); dims (192, 96); rgba [0, 0, 0, 128]; z 10; rot_angle -20; tex Tape_H_01 |
| sprite | parent aom_container; pos (870, 550); dims (96, 192); z 10; rot_angle 16; tex Tape_V_01 |
| sprite | parent aom_container; pos (875, 551); dims (96, 192); rgba [0, 0, 0, 128]; z 10; rot_angle 16; tex Tape_V_01 |
| sprite | parent aom_container; pos (495, 150); dims (96, 96); rgba [150, 150, 150, 255]; z 9; tex Options_Audio_Knob |
| sprite | parent aom_container; pos (495, 319); dims (96, 96); rgba [150, 150, 150, 255]; z 9; tex Options_Audio_Knob |
| sprite | parent aom_container; pos (495, 486); dims (96, 96); rgba [150, 150, 150, 255]; z 9; tex Options_Audio_Knob |
| sprite | id aom_belly_strings; parent aom_container; pos (744, 146); dims (74, 318); z 10; tex Options_Audio_Bellystrings |
| sprite | id aom_pointer; parent aom_container; pos ( as_pointer_pos [0] ); dims (256, 128); z 10; tex Options_Audio_Pointer_V2; relative_scale |
| sprite | id aom_knob_line_1; parent aom_container; pos (543, 194); dims (48, 12); just [1, 0]; rgba [230, 190, 70, 255]; z 10; tex Options_Audio_Knob_Line |
| sprite | id aom_knob_line_2; parent aom_container; pos (543, 363); dims (48, 12); just [1, 0]; rgba [230, 190, 70, 255]; z 10; tex Options_Audio_Knob_Line |
| sprite | id aom_knob_line_3; parent aom_container; pos (543, 530); dims (48, 12); just [1, 0]; rgba [230, 190, 70, 255]; z 10; tex Options_Audio_Knob_Line |
| sprite | id <ping_id>; parent aom_container; scale 1; just [center, center]; alpha 0; z 180; tex Options_Audio_Ping |
| sprite | parent pause_menu_frame_container; pos (615, 295); dims (58, 58); just [center, center]; rgba [0, 0, 0, 255]; z 200; tex newspaper_circle |
| sprite | id band_yeller; parent pause_menu_frame_container; pos (615, 295); dims (44, 44); just [center, center]; rgba [0, 0, 0, 255]; z 201; tex newspaper_circle |
| text | id band_volume_text_id; parent pause_menu_frame_container; font text_a6; Text <band_volume_text> noshadow; pos (613, 298); scale 0.8; just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z 202 |
| text | id band_volume_id; parent aom_container; Text <band_volume_text>; pos (610, 175); z 9 |
| SetScreenElementProps | id aom_knob_line_1; rot_angle ( ( <band_volume> / 11 ) * 180 ) |
| element | id as_band; Text "BAND"; pos (600, 32); text_params (= { parent = as_vmenu Type = TextElement font = ( audio_settings_menu_font ) rgba = ( menu_unfocus_color ) }) |
| sprite | parent pause_menu_frame_container; pos (615, 365); dims (58, 58); just [center, center]; rgba [0, 0, 0, 255]; z 200; tex HUD_score_nixie_2a |
| sprite | id guitar_yeller; parent pause_menu_frame_container; pos (615, 365); dims (44, 44); just [center, center]; rgba [0, 0, 0, 255]; z 201; tex newspaper_circle |
| text | id guitar_volume_text_id; parent pause_menu_frame_container; font text_a6 noshadow; Text <guitar_volume_text>; pos (613, 368); scale 0.8; just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z 202 |
| text | id guitar_volume_id; parent aom_container; Text <guitar_volume_text>; pos (610, 343); z 9 |
| SetScreenElementProps | id aom_knob_line_2; rot_angle ( ( <guitar_volume> / 11 ) * 180 ) |
| element | id as_guitar; Text "GUITAR"; text_params (= { parent = as_vmenu Type = TextElement font = ( audio_settings_menu_font ) rgba = ( menu_unfocus_color ) }) |
| sprite | parent pause_menu_frame_container; pos (615, 440); dims (58, 58); just [center, center]; rgba [0, 0, 0, 255]; z 200; tex HUD_score_nixie_2a |
| sprite | id fx_yeller; parent pause_menu_frame_container; pos (615, 440); dims (44, 44); just [center, center]; rgba [0, 0, 0, 255]; z 201; tex newspaper_circle |
| text | id fx_volume_text_id; parent pause_menu_frame_container; font text_a6; Text <sfx_volume_text> noshadow; pos (613, 443); scale 0.8; just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z 202 |
| text | id sfx_volume_id; parent aom_container; Text <sfx_volume_text>; pos (610, 509); z 9 |
| SetScreenElementProps | id aom_knob_line_3; rot_angle ( ( <sfx_volume> / 11 ) * 180 ) |
| element | id as_sfx; Text "FX"; text_params (= { parent = as_vmenu Type = TextElement font = ( audio_settings_menu_font ) rgba = ( menu_unfocus_color ) }) |

#### `as_add_event_handlers`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id as_band; replace_handlers |
| SetScreenElementProps | id as_guitar; replace_handlers |
| SetScreenElementProps | id as_sfx; replace_handlers |

#### `menu_audio_settings_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id band_yeller; rgba menu_focus_color (= [170, 80, 115, 255]) |
| SetScreenElementProps | id band_volume_text_id; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id guitar_yeller; rgba menu_focus_color (= [170, 80, 115, 255]) |
| SetScreenElementProps | id guitar_volume_text_id; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id fx_yeller; rgba menu_focus_color (= [170, 80, 115, 255]) |
| SetScreenElementProps | id fx_volume_text_id; rgba [0, 0, 0, 255] |

#### `menu_audio_settings_unfocus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id band_yeller; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id band_volume_text_id; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id guitar_yeller; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id guitar_volume_text_id; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id fx_yeller; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id fx_volume_text_id; rgba menu_unfocus_color (= [135, 100, 60, 255]) |

#### `menu_audio_settings_lock_selection`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; replace_handlers |

#### `menu_audio_settings_press_back`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; replace_handlers |

#### `menu_audio_settings_lower_selection_volume`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id band_volume_text_id; Text <Text> |
| SetScreenElementProps | id band_volume_id; Text <Text> |
| SetScreenElementProps | id aom_knob_line_1; rot_angle ( ( <volume> / 11 ) * 180 ) |
| SetScreenElementProps | id guitar_volume_text_id; Text <Text> |
| SetScreenElementProps | id guitar_volume_id; Text <Text> |
| SetScreenElementProps | id aom_knob_line_2; rot_angle ( ( <volume> / 11 ) * 180 ) |
| SetScreenElementProps | id fx_volume_text_id; Text <Text> |
| SetScreenElementProps | id sfx_volume_id; Text <Text> |
| SetScreenElementProps | id aom_knob_line_3; rot_angle ( ( <volume> / 11 ) * 180 ) |
| RunScriptOnScreenElement | id <ping_id> aom_spawn_ping |

#### `menu_audio_settings_increase_selection_volume`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id band_volume_text_id; Text <Text> |
| SetScreenElementProps | id band_volume_id; Text <Text> |
| SetScreenElementProps | id aom_knob_line_1; rot_angle ( ( <volume> / 11 ) * 180 ) |
| SetScreenElementProps | id guitar_volume_text_id; Text <Text> |
| SetScreenElementProps | id guitar_volume_id; Text <Text> |
| SetScreenElementProps | id aom_knob_line_2; rot_angle ( ( <volume> / 11 ) * 180 ) |
| SetScreenElementProps | id fx_volume_text_id; Text <Text> |
| SetScreenElementProps | id sfx_volume_id; Text <Text> |
| SetScreenElementProps | id aom_knob_line_3; rot_angle ( ( <volume> / 11 ) * 180 ) |
| RunScriptOnScreenElement | id <ping_id> aom_spawn_ping |

#### `menu_audio_settings_highlight_item`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id as_highlight_sprite; parent root_window; pos highlight_pos (= ( <screenelementpos> + (-5, -3) )); dims highlight_dims (= ( (1, 0) * <width> + (0, 1) * <height> + (12, 0) )); just [left, top]; rgba [210, 130, 0, 125]; z_priority 99 |

#### `aom_move_pointer`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id aom_pointer; pos middle_pos (= ( ( as_pointer_pos [as_pointer_index] ) + (-80, -85) )); scale 0.5; time 0.1; relative_scale |
| DoScreenElementMorph | id aom_pointer; pos ( as_pointer_pos [as_pointer_index] ); scale 1; time 0.1; relative_scale |

#### `aom_hilite_knob`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id aom_knob_line_1; rgba [230, 190, 70, 255] |
| SetScreenElementProps | id band_volume_id; rgba [230, 190, 70, 255] |
| SetScreenElementProps | id aom_knob_line_2; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id aom_knob_line_3; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id guitar_volume_id; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id sfx_volume_id; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id aom_knob_line_2; rgba [230, 190, 70, 255] |
| SetScreenElementProps | id guitar_volume_id; rgba [230, 190, 70, 255] |
| SetScreenElementProps | id aom_knob_line_1; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id aom_knob_line_3; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id band_volume_id; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id sfx_volume_id; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id aom_knob_line_3; rgba [230, 190, 70, 255] |
| SetScreenElementProps | id sfx_volume_id; rgba [230, 190, 70, 255] |
| SetScreenElementProps | id aom_knob_line_1; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id aom_knob_line_2; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id band_volume_id; rgba [150, 150, 150, 255] |
| SetScreenElementProps | id guitar_volume_id; rgba [150, 150, 150, 255] |

#### `aom_spawn_ping`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; pos (725, 440); scale 1; alpha 1 |
| DoMorph | id <arg> id; scale 5; alpha 0; time <time> |
| DoScreenElementMorph | id aom_belly_strings; pos (724, 146); time 0.05 |
| DoScreenElementMorph | id aom_belly_strings; pos (744, 146); time 0.05 |
| DoScreenElementMorph | id aom_belly_strings; pos (764, 146); time 0.05 |
| DoScreenElementMorph | id aom_belly_strings; pos (744, 146); time 0.05 |

### menu_beat_game.qb


#### `create_beat_game_menu`

| Call | Values |
| --- | --- |
| backdrop | texture Beat_Game_BG |
| element | Type containerelement; id beat_game_container; parent root_window; pos (0, 0); just [left, top] |
| element | Type TextElement; id bgs_band_name; parent beat_game_container; font menu_font (= fontgrid_title_gh3); Text <band_name_text>; pos (640, 366); scale 1.38; just [center, top]; rgba g_menu_colors.pink (= [170, 80, 115, 255]) |
| element | Type TextElement; id bgs_under_title; parent beat_game_container; font menu_font (= fontgrid_title_gh3); Text <title_text>; scale 1; just [left, top]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]) |
| element | Type textblockelement; parent beat_game_container; font text_a4; Text <motivation_text>; pos (640, 468); dims (1100, 700); scale 0.7; just [center, top]; internal_just [center, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); z_priority 3 |
| element | Type TextElement; id bgs_cheat_text; parent beat_game_container; font menu_font (= fontgrid_title_gh3); Text <cheat_text>; pos (640, 622); scale 0.5; just [center, top]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]) |
| sprite | id bgs_black_banner; parent beat_game_container; pos (0, -2); dims (1240, 100); rgba [0, 0, 0, 255]; z -2; tex white |
| element | Type TextElement; id continue_text; parent beat_game_container; font cash_reward_font (= text_a4); pos (40, 20); scale 1; just [left, center]; rgba [0, 0, 0, 255] |

#### `scroll_ticker_text`

| Call | Values |
| --- | --- |
| element | Type TextElement; id <ticker_text_id_1>; parent ticker_parent (= beat_game_container); font ticker_font (= text_a5); Text ticker_text (= "I NEED TICKER TEXT!"); pos (0, 34); scale (1, 1); just ticker_just (= [left, top]); rgba ticker_rgba1 (= g_menu_colors.dk_violet_grey (= [110, 100, 120, 255])); alpha 1; z_priority -1 |
| SetScreenElementProps | id <ticker_text_id_1>; Text <long_band_text> |
| SetScreenElementProps | id <ticker_text_id_1>; Text long_ticker_text (= ( long_ticker_text (= ticker_text_with_space (= ( ticker_text (= "I NEED TICKER TEXT!") + ticker_space (= " ") ))) + ticker_text_with_space (= ( ticker_text (= "I NEED TICKER TEXT!") + ticker_space (= " ") )) )); pos (0, 34) |
| element | Type TextElement; id <ticker_text_id_2>; parent ticker_parent (= beat_game_container); font ticker_font (= text_a5); Text long_ticker_text (= ( long_ticker_text (= ticker_text_with_space (= ( ticker_text (= "I NEED TICKER TEXT!") + ticker_space (= " ") ))) + ticker_text_with_space (= ( ticker_text (= "I NEED TICKER TEXT!") + ticker_space (= " ") )) )); scale (1, 1); just ticker_just (= [left, top]); rgba ticker_rgba2 (= g_menu_colors.pink (= [170, 80, 115, 255])); alpha 1; z_priority -1 |
| SetScreenElementProps | id <ticker_text_id_2>; pos ( ( (1, 0) * <width> ) + ticker_pos (= (0, 34)) ) |
| DoScreenElementMorph | id <ticker_text_id_1>; pos ( ( (-1, 0) * <width> ) + ticker_pos (= (0, 34)) ); time 5 |
| DoScreenElementMorph | id <ticker_text_id_2>; pos (0, 34); time 5 |
| DoScreenElementMorph | id <ticker_text_id_2>; pos ( ( (-1, 0) * <width> ) + ticker_pos (= (0, 34)) ); time 5 |
| DoScreenElementMorph | id <ticker_text_id_1>; pos (0, 34); time 5 |
| SetScreenElementProps | id <ticker_text_id_1>; pos ( ( (1, 0) * <width> ) + ticker_pos (= (0, 34)) ) |
| SetScreenElementProps | id <ticker_text_id_2>; pos (0, 34) |
| SetScreenElementProps | id <ticker_text_id_2>; pos ( ( (1, 0) * <width> ) + ticker_pos (= (0, 34)) ) |
| SetScreenElementProps | id <ticker_text_id_1>; pos (0, 34) |

### menu_bonus_videos.qb


#### `create_bonus_videos_menu`

| Call | Values |
| --- | --- |
| backdrop | texture Venue_BG |
| element | Type containerelement; id bv_container; parent root_window; pos (0, 0) |
| sprite | parent bv_container; pos (640, 320); dims (850, 850); just [center, center]; z 51; rot_angle 3; tex options_videos_poster |
| sprite | parent bv_container; pos (640, 360); dims (700, 700); just [center, center]; rgba [220, 100, 100, 255]; rot_angle 3; tex white |
| sprite | id bv_hilite; parent bv_container; pos ( bv_hilite_array [0] ); dims (700, 40); just [center, top]; rgba [105, 130, 85, 255]; z 49; rot_angle 4; tex white |
| sprite | parent bv_container; pos (250, 130); dims (192, 96); z 100; rot_angle 75; tex Toprockers_Tape_1 |
| sprite | parent bv_container; pos (255, 135); dims (192, 96); rgba [0, 0, 0, 128]; z 99; rot_angle 75; tex Toprockers_Tape_1 |
| sprite | parent bv_container; pos (1070, 270); dims (192, 96); z 100; rot_angle 75; tex Toprockers_Tape_2; flip_v |
| sprite | parent bv_container; pos (1075, 275); dims (192, 96); rgba [0, 0, 0, 128]; z 99; rot_angle 75; tex Toprockers_Tape_1; flip_v |
| element | Type SpriteElement; id venue_down_arrow; parent bv_container; texture controller_2p_arrow; pos (640, 450); dims (32, 64); just [center, center]; alpha 1; z_priority 99; flip_h flip_v |
| element | Type SpriteElement; id venue_down_arrow2; parent bv_container; texture controller_2p_arrow; pos (640, 450); dims (40, 72); just [center, center]; rgba [0, 0, 0, 255]; alpha 1; z_priority 99; flip_h flip_v |
| element | Type SpriteElement; id venue_up_arrow; parent bv_container; texture controller_2p_arrow; pos (640, 170); dims (32, 64); just [center, center]; alpha 0; z_priority 99 |
| element | Type SpriteElement; id venue_up_arrow2; parent bv_container; texture controller_2p_arrow; pos (640, 170); dims (40, 72); just [center, center]; rgba [0, 0, 0, 255]; alpha 0; z_priority 99 |
| text | id <text_id>; parent bv_container; font text_a3; Text ( bv_text_array [i (= 0)] . Text ); pos (455, 190); scale 1.2; just [left, top]; rgba [255, 245, 225, 255]; z 50; rot 4; noshadow |
| SetScreenElementProps | id <text_id>; scale 1.25 |
| SetScreenElementProps | id <text_id>; rgba [140, 55, 60, 255] |
| SetScreenElementProps | id <text_id>; rgba [255, 245, 225, 255] |
| menu | rot_angle 1; menu_pos (480, 130); scrollid mbv_scroll; vmenuid mbv_vmenu; spacing -12; no_focus 1; text_left; no_wrap |
| element | id video_option_id_0; text_params (= { parent = mbv_vmenu Type = TextElement font = text_a3 rgba = [255, 245, 225, 255] z_priority = -50 rot_angle = 3 scale = 1.2 }) |
| element | id <video_option_id>; text_params (= { parent = mbv_vmenu Type = TextElement font = text_a3 rgba = [255, 245, 225, 255] z_priority = -50 rot_angle = 3 scale = 1.2 }) |

#### `replace_video_option_handlers`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <video_option_id>; replace_handlers |

#### `bonus_videos_scroll_down`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id bv_hilite; pos ( bv_hilite_array [bv_id_index] ) |
| SetScreenElementProps | id venue_up_arrow; alpha 1 |
| SetScreenElementProps | id venue_up_arrow2; alpha 1 |
| SetScreenElementProps | id venue_down_arrow; alpha 0; flip_h |
| SetScreenElementProps | id venue_down_arrow2; alpha 0; flip_h |
| SetScreenElementProps | id <video_text_id>; Text <uppercasestring> |
| SetScreenElementProps | id <video_text_id>; scale 1.25 |
| SetScreenElementProps | id <video_text_id>; rgba [140, 55, 60, 255] |
| SetScreenElementProps | id <video_text_id>; rgba [255, 245, 225, 255] |

#### `bonus_videos_scroll_up`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id bv_hilite; pos ( bv_hilite_array [bv_id_index] ) |
| SetScreenElementProps | id venue_down_arrow; alpha 1; flip_h flip_v |
| SetScreenElementProps | id venue_down_arrow2; alpha 1; flip_h flip_v |
| SetScreenElementProps | id venue_up_arrow; alpha 0 |
| SetScreenElementProps | id venue_up_arrow2; alpha 0 |
| SetScreenElementProps | id <video_text_id>; Text <uppercasestring> |
| SetScreenElementProps | id <video_text_id>; scale 1.25 |
| SetScreenElementProps | id <video_text_id>; rgba [140, 55, 60, 255] |
| SetScreenElementProps | id <video_text_id>; rgba [255, 245, 225, 255] |

#### `bv_morph_hilite`

| Call | Values |
| --- | --- |
| DoMorph | id bv_hilite; pos ( <pos> - (0, 20) ); scale (1, 0.25); time <time> relative_scale |
| DoMorph | id bv_hilite; pos ( <pos> ); scale 1; time <time> relative_scale |

### menu_boss_confirmation.qb


#### `create_boss_confirmation_screen`

| Call | Values |
| --- | --- |
| menu | menu_pos (605, 380); scrollid bc_scroll; vmenuid bc_vmenu; tile_sprite 0 |
| element | Type TextElement; parent bc_scroll; font text_a4; Text "PLAY BOSS BATTLE?"; pos { (35, -45) relative }; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| element | Text "YES"; text_params (= { parent = bc_vmenu Type = TextElement font = text_a4 rgba = ( menu_unfocus_color ) }) |
| element | Text "NO"; text_params (= { parent = bc_vmenu Type = TextElement font = text_a4 rgba = ( menu_unfocus_color ) }) |

### menu_calibrate_lag.qb


#### `create_calibrate_lag_menu`

| Call | Values |
| --- | --- |
| sprite | id calibrate_lag_target; parent cl_container; pos (468, 408); dims (96, 96); just [center, center]; alpha 0.75; z 150; tex Options_Calibrate_Target |
| sprite | id cl_ping_ID; parent cl_container; pos (468, 406); scale 5; just [center, center]; alpha 0; z 180; tex Options_Audio_Ping |
| DoMorph | id cl_ping_ID; alpha 0 |

#### `create_calibrate_background`

| Call | Values |
| --- | --- |
| element | Type containerelement; id cl_container; parent root_window; pos (0, 0) |
| backdrop | texture Venue_BG |
| sprite | parent cl_container; pos (640, 360); dims (1280, 720); just [center, center]; z ( <z> - 4 ); tex Venue_BG |
| element | Type SpriteElement; id as_light_overlay; parent cl_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority ( <z> - 1 ) |
| sprite | parent cl_container; pos (250, 0); dims (432, 954); z <z>; tex Options_Calibrate_Poster |
| sprite | parent cl_container; pos (600, -100); dims (610, 892); z ( <z> - 2 ); tex Options_Calibrate_Paper |
| sprite | parent cl_container; pos (610, 970); dims (605, 590); just [left, bottom]; z ( <z> - 1.5 ); tex Options_Calibrate_Paper; flip_h |
| sprite | parent cl_container; pos (720, -100); dims (180, 80); z ( <z> + 2 ); rot_angle 93; tex Toprockers_Tape_2 |
| sprite | parent cl_container; pos (725, -102); dims (180, 80); rgba [0, 0, 0, 128]; z ( <z> + 2 ); rot_angle 93; tex Toprockers_Tape_2 |
| sprite | parent cl_container; pos (1060, 431); dims (96, 192); z ( <z> + 2 ); rot_angle -6; tex Tape_V_01; flip_v |
| sprite | parent cl_container; pos (1065, 429); dims (96, 192); rgba [0, 0, 0, 128]; z ( <z> + 2 ); rot_angle -6; tex Tape_V_01; flip_v |
| sprite | parent cl_container; pos (220, 566); dims (132, 64); z ( <z> + 2 ); rot_angle 8; tex Tape_H_02 |
| sprite | parent cl_container; pos (212, 572); dims (132, 64); rgba [0, 0, 0, 128]; z ( <z> + 2 ); rot_angle 8; tex Tape_H_02 |
| text | parent cl_container; font fontgrid_title_gh3; Text 'HDTV LAG'; pos (770, 80); rgba [0, 0, 0, 255]; noshadow |
| element | Type textblockelement; parent cl_container; font text_a6; Text upper_helper (= "Some HDTVs have an audio/video delay that makes playing difficult. If you're ready to blame your TV, try calibrating."); pos (700, 80); dims (575, 0); scale 0.56; just [left, top]; internal_just [left, top]; rgba [60, 40, 115, 255]; z_priority <z>; allow_expansion |

#### `calibrate_lag_fill_options`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id calibrate_lag_hilite; parent cl_container; texture Options_Calibrate_Hilite; pos (615, 443); just [left, top]; rgba calibrate_lag_hilite_unselected (= [110, 100, 120, 255]); z_priority <z> |
| menu | menu_pos (700, 435); scrollid cl_scroll; vmenuid cl_vmenu; exclusive_device controller (= primary_controller (= 0)) text_left; default_colors 0; spacing -5; no_focus 1 |
| element | id calibrate_calibrate_option; Text "CALIBRATE"; pos (0, 14); z_priority ( <z> + 1 ); text_params (= { parent = cl_vmenu Type = TextElement font = ( calibrate_lag_menu_font ) rgba = ( menu_unfocus_color ) scale = 0.9 }) |
| element | id calibrate_reset_option; Text "RESET"; z_priority ( <z> + 1 ); text_params (= { parent = cl_vmenu Type = TextElement font = ( calibrate_lag_menu_font ) rgba = ( menu_unfocus_color ) scale = 0.9 }) |
| element | Type containerelement; id calibrate_manual_option_audio; parent cl_vmenu |
| element | id lag_offset_text_audio; parent container_id (= <id>); Text " "; pos (40, 0); just [left, top]; z_priority ( <z> + 1 ); text_params (= { parent = cl_vmenu Type = TextElement font = ( calibrate_lag_menu_font ) rgba = ( menu_unfocus_color ) scale = 0.9 }) |
| element | Type SpriteElement; id cl_manual_adjust_up_arrow_audio; parent container_id (= <id>); texture Online_Arrow; pos (16, 16); scale 0.65000004; just [center, bottom]; rgba calibrate_lag_hilite_unselected (= [110, 100, 120, 255]); alpha 1; z_priority ( <z> + 1 ); flip_h |
| element | Type SpriteElement; id cl_manual_adjust_down_arrow_audio; parent container_id (= <id>); texture Online_Arrow; pos (16, 20); scale 0.65000004; just [center, top]; rgba calibrate_lag_hilite_unselected (= [110, 100, 120, 255]); alpha 1; z_priority ( <z> + 1 ) |
| element | Type containerelement; id calibrate_manual_option; parent cl_vmenu |
| element | id lag_offset_text; parent container_id (= <id>); Text " "; pos (40, 52); just [left, top]; z_priority ( <z> + 1 ); text_params (= { parent = cl_vmenu Type = TextElement font = ( calibrate_lag_menu_font ) rgba = ( menu_unfocus_color ) scale = 0.9 }) |
| element | Type SpriteElement; id cl_manual_adjust_up_arrow; parent container_id (= <id>); texture Online_Arrow; pos (16, 68); scale 0.65000004; just [center, bottom]; rgba calibrate_lag_hilite_unselected (= [110, 100, 120, 255]); alpha 1; z_priority ( <z> + 1 ); flip_h |
| element | Type SpriteElement; id cl_manual_adjust_down_arrow; parent container_id (= <id>); texture Online_Arrow; pos (16, 72); scale 0.65000004; just [center, top]; rgba calibrate_lag_hilite_unselected (= [110, 100, 120, 255]); alpha 1; z_priority ( <z> + 1 ) |

#### `menu_calibrate_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id calibrate_lag_hilite; pos <calibrate_lag_hilite_pos0>; dims <calibrate_lag_hilite_dims0> |
| SetScreenElementProps | id calibrate_lag_hilite; pos <calibrate_lag_hilite_pos1>; dims <calibrate_lag_hilite_dims1> |
| SetScreenElementProps | id calibrate_lag_hilite; pos <calibrate_lag_hilite_pos2>; dims <calibrate_lag_hilite_dims2> |
| DoScreenElementMorph | id cl_manual_adjust_up_arrow_audio; rgba <menu_focus_color> |
| DoScreenElementMorph | id cl_manual_adjust_down_arrow_audio; rgba <menu_focus_color> |
| SetScreenElementProps | id calibrate_lag_hilite; pos <calibrate_lag_hilite_pos3>; dims <calibrate_lag_hilite_dims3> |
| DoScreenElementMorph | id cl_manual_adjust_up_arrow; rgba <menu_focus_color> |
| DoScreenElementMorph | id cl_manual_adjust_down_arrow; rgba <menu_focus_color> |

#### `menu_calibrate_unfocus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id cl_manual_adjust_up_arrow_audio; rgba calibrate_lag_hilite_unselected (= [110, 100, 120, 255]) |
| DoScreenElementMorph | id cl_manual_adjust_down_arrow_audio; rgba calibrate_lag_hilite_unselected (= [110, 100, 120, 255]) |
| DoScreenElementMorph | id cl_manual_adjust_up_arrow; rgba calibrate_lag_hilite_unselected (= [110, 100, 120, 255]) |
| DoScreenElementMorph | id cl_manual_adjust_down_arrow; rgba calibrate_lag_hilite_unselected (= [110, 100, 120, 255]) |

#### `play_calibrate_click`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id cl_countdown_text; Text <tex> |

#### `menu_calibrate_lag_create_circles`

| Call | Values |
| --- | --- |
| element | Type TextElement; id clm_dummy_event_handler; parent cl_container; font calibrate_lag_menu_font (= fontgrid_title_gh3); Text ""; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority <z> |
| sprite | id cl_countdown_circle; parent cl_container; pos (433, 374); dims (72, 72); rgba [220, 220, 220, 208]; z 199; tex Song_Summary_Circle_2p |
| element | Type TextElement; id cl_countdown_text; parent cl_container; font calibrate_lag_menu_font (= fontgrid_title_gh3); Text ""; pos (467, 418); scale (1, 1); rgba [0, 0, 0, 255]; z_priority 200 |
| element | Type SpriteElement; id <circle_id>; parent cl_container; texture Options_Calibrate_Note; pos (420, -146); dims (96, 96); just [left, top]; rgba [255, 255, 255, 255]; alpha 0; z_priority ( <z> + 51 ) |
| SetScreenElementProps | id cl_countdown_text; Text 'GO!'; scale 0.7 |
| DoMorph | id cl_ping_ID; alpha 0 |
| SetScreenElementProps | id cl_countdown_circle; alpha 0 |
| DoScreenElementMorph | id calibrate_lag_target; alpha 1 |
| SetScreenElementProps | id cl_countdown_text; alpha 0 |

#### `do_calibration_update`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <circle_id>; rgba [135, 0, 180, 255]; alpha 0 |

#### `cl_fade_circle`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; rgba [0, 0, 0, 255]; alpha 0.5; time 0.009 |

#### `cl_do_ping`

| Call | Values |
| --- | --- |
| DoMorph | id cl_ping_ID; scale 10; alpha 0 |
| DoMorph | id cl_ping_ID; scale 1; alpha 1; time <time>; motion ease_in |
| DoMorph | id cl_ping_ID; alpha 0; time 0.1; motion ease_in |

#### `menu_calibrate_lag_say_lines_are_even`

| Call | Values |
| --- | --- |
| DoMorph | id calibrate_lag_target; scale 1.5; time 0.05; relative_scale |
| DoMorph | id calibrate_lag_target; scale 1; time 0.05; relative_scale |

#### `menu_calibrate_lag_manual_choose`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id calibrate_lag_hilite; rgba <calibrate_lag_hilite_selected> |
| RunScriptOnScreenElement | id calibrate_lag_hilite pulse_lag_hilite |
| SetScreenElementProps | id cl_vmenu block_events |
| element | Type containerelement; id cl_manual_adjust_handler; parent cl_container |

#### `pulse_lag_hilite`

| Call | Values |
| --- | --- |
| DoMorph | id calibrate_lag_hilite; alpha 0.6; time 0.4; motion ease_out |
| DoMorph | id calibrate_lag_hilite; alpha 1; time 0.6; motion ease_in |
| DoMorph | id calibrate_lag_hilite; alpha 1; time 0.2; motion ease_out |

#### `menu_calibrate_lag_manual_back`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id calibrate_lag_hilite; rgba <calibrate_lag_hilite_unselected> |
| SetScreenElementProps | id cl_vmenu unblock_events |

#### `menu_calibrate_lag_manual_up`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id arrow_id (= cl_manual_adjust_up_arrow); scale 1.5; relative_scale |
| DoScreenElementMorph | id arrow_id (= cl_manual_adjust_up_arrow); scale 1; time 0.15; relative_scale |

#### `menu_calibrate_lag_manual_down`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id arrow_id (= cl_manual_adjust_down_arrow); scale 1.5; relative_scale |
| DoScreenElementMorph | id arrow_id (= cl_manual_adjust_down_arrow); scale 1; time 0.15; relative_scale |

### menu_cash_reward.qb


#### `create_cash_reward_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id cash_reward_container; parent root_window; pos (-90, 0); rot_angle 6; exclusive_device 0 |
| element | Type SpriteElement; parent cash_reward_container; texture Venue_BG; pos (640, 360); dims (1280, 720); just [center, center]; z_priority -100 |
| backdrop | texture Cash_reward_bg |
| element | Type TextElement; parent cash_reward_container; font cash_reward_font (= text_a4); Text <uppercasestring>; pos (660, 0); scale (1.1, 0.9); just [center, top]; rgba [0, 0, 0, 255]; z_priority 3 |
| element | Type TextElement; parent cash_reward_container; font cash_reward_font (= text_a4); Text "GIG MONEY"; pos (660, 40); scale (1.8, 1.3); just [center, top]; rgba [150, 60, 35, 255]; z_priority 3 |
| SetScreenElementProps | id <id>; scale 1 |
| element | Type TextElement; parent cash_reward_container; font cash_reward_font (= text_a4); Text ( <review_text> ); pos (355, 110); scale 0.7; just [left, top]; rgba [0, 0, 0, 255]; z_priority 3 |
| element | Type TextElement; parent cash_reward_container; font cash_reward_font (= text_a4); Text "Go buy yourself somethin' pretty."; pos (355, 140); scale 0.7; just [left, top]; rgba [0, 0, 0, 255]; z_priority 3 |
| element | Type TextElement; parent cash_reward_container; font cash_reward_font (= text_a4); Text "Spend your hard-earned"; pos (880, 460); scale 0.8; just [right, top]; rgba [0, 0, 0, 255]; z_priority 3 |
| element | Type TextElement; parent cash_reward_container; font cash_reward_font (= text_a4); Text "cash at The Vault."; pos (880, 495); scale 0.8; just [right, top]; rgba [0, 0, 0, 255]; z_priority 3 |
| element | Type TextElement; parent cash_reward_container; font button_font (= buttonsxenon); Text "\m0"; pos (410, 560); scale 0.6; just [left, top]; rgba [255, 255, 255, 255]; z_priority 3 |
| element | Type TextElement; id continue_button; parent cash_reward_container; font cash_reward_font (= text_a4); Text "CONTINUE"; pos (435, 572); scale 0.7; just [left, center]; rgba [0, 0, 0, 255]; z_priority 3 |
| sprite | parent cash_reward_container; pos (390, 580); just [left, center]; rgba [0, 0, 0, 255]; tex Cash_reward_Pill |
| SetScreenElementProps | id <id>; dims ( <width> * (1, 0) + (64, 96) ) |

#### `create_deductions_list`

| Call | Values |
| --- | --- |
| element | Type containerelement; id deductions_container; parent cash_reward_container; pos <pos> |
| element | Type TextElement; parent deductions_container; font cash_reward_font (= text_a4); Text <gross_pay_text>; pos ( (1, 0) * dl_width (= ( (1, 0) . <dims> )) ); scale <scale>; just [right, top]; rgba [15, 70, 0, 255]; z_priority 3 |
| element | Type TextElement; id cd_pay_text; parent deductions_container; font cash_reward_font (= text_a4); Text "PAY"; pos (15, 0); scale <scale>; just [left, top]; rgba [15, 70, 0, 255]; z_priority 3 |
| element | Type TextElement; parent deductions_container; font cash_reward_font (= text_a4); Text "MINUS DEDUCTIONS"; pos ( ( (0, 1) * separation_height (= ( <height> * 0.9 )) ) + (15, 0) ); scale ( <scale> * 0.95 ); just [left, top]; rgba [150, 60, 35, 255]; z_priority 3; font_spacing 4 |
| element | Type TextElement; parent deductions_container; font cash_reward_font (= text_a4); Text deduction_string (= ( cash_deduction_types [perm_index (= ( <perm_deduction_array> [index (= 0)] ))] . desc )); pos ( ( (0, 1) * ( separation_height (= ( <height> * 0.9 )) * ( index (= 0) + 2 ) ) ) + (15, 0) ); scale ( <scale> * 0.95 ); just [left, top]; rgba [0, 0, 0, 255]; z_priority 3 |
| SetScreenElementProps | id <id>; scale 1 |
| element | Type TextElement; parent deductions_container; font cash_reward_font (= text_a4); Text <deduction_value>; pos ( (1, 0) * dl_width (= ( (1, 0) . <dims> )) + (0, 1) * ( separation_height (= ( <height> * 0.9 )) * ( index (= 0) + 2 ) ) ); scale ( <scale> * 0.95 ); just [right, top]; rgba [150, 60, 35, 255]; z_priority 3 |

#### `create_you_get_text`

| Call | Values |
| --- | --- |
| element | Type TextElement; id payment_text_id; parent cash_reward_container; font cash_reward_font (= text_a4); Text <payment_text>; pos ( <pos> - (0, 15) ); scale <scale>; just [right, top]; rgba [15, 70, 0, 255]; z_priority 3 |
| element | Type TextElement; id you_get_id; parent cash_reward_container; font cash_reward_font (= text_a4); Text "You Get:"; scale ( <scale> * 0.65000004 ); just [right, top]; rgba [0, 0, 0, 255]; z_priority 3 |
| SetScreenElementProps | id you_get_id; pos you_get_pos (= ( <pos> - (1, 0) * ( <width> * 1.1 ) )) |

### menu_character_hub.qb


#### `create_character_hub_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (295, 444); scrollid scrolling_character_hub_p1; vmenuid vmenu_character_hub_p1; use_backdrop 0; exclusive_device 0; no_focus 1 |
| menu | menu_pos (294, 172); scrollid scrolling_character_hub_p1; vmenuid vmenu_character_hub_p1; use_backdrop 0; no_focus 1 |
| element | Type containerelement; id character_hub_p1_container; parent root_window; pos (-65, 0); just [left, top] |
| menu | menu_pos (785, 444); scrollid scrolling_character_hub_p2; vmenuid vmenu_character_hub_p2; use_backdrop 0; exclusive_device 0; no_focus 1 |
| element | Type containerelement; id character_hub_p2_container; parent root_window; pos (75, 0); just [left, top] |
| sprite | parent myparent (= character_hub_p2_container); dims (30, 40); just [left, top]; rgba highlight_color (= g_menu_colors.lt_violet_bar (= [180, 150, 175, 255])); z 4; tex character_hub_hilite_bookend; flip_v |
| sprite | parent myparent (= character_hub_p2_container); dims (30, 40); just [right, top]; rgba highlight_color (= g_menu_colors.lt_violet_bar (= [180, 150, 175, 255])); z 4; tex character_hub_hilite_bookend |
| sprite | parent myparent (= character_hub_p2_container); pos (226, 136); dims (264, 40); just [left, top]; rgba highlight_color (= g_menu_colors.lt_violet_bar (= [180, 150, 175, 255])); z 2; tex hilite_bar_01 |
| sprite | parent myparent (= character_hub_p2_container); pos (810, 406); dims (256, 64); just [center, center]; rgba highlight_color (= g_menu_colors.lt_violet_bar (= [180, 150, 175, 255])); z 1; tex window_header_01 |
| element | Type TextElement; id continue_id (= character_hub_p2_continue); parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "PLAY SHOW"; scale (0.8, 0.75); just [center, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); exclusive_device 0 |
| element | Type TextElement; id ch_change_char_id (= ch_change_char_id_p2); parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "CHANGE CHARACTER"; scale (0.8, 0.75); just [center, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); exclusive_device 0 |
| element | Type TextElement; id ch_change_outfit_id (= ch_change_outfit_id_p2); parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "CHANGE OUTFIT"; scale (0.8, 0.75); just [center, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); exclusive_device 0 |
| element | Type TextElement; id ch_change_guitar_id (= ch_change_guitar_id_p2); parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "CHANGE GUITAR"; scale (0.8, 0.75); just [center, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); exclusive_device 0 |
| element | Type TextElement; id ch_change_bass_id (= ch_change_bass_id_p2); parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "CHANGE BASS"; scale (0.8, 0.75); just [center, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); exclusive_device 0 |
| element | Type SpriteElement; id hub_frame_header_01; parent character_hub_p1_container; texture window_header_01; pos (392, 121); just [center, bottom]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 1 |
| element | Type SpriteElement; parent character_hub_p1_container; texture store_frame_bottom_bg; pos (392, 516); dims (242, 128); just [center, top]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 4 |
| sprite | parent character_hub_p1_container; pos (264, 175); dims (30, 40); just [left, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 4; tex character_hub_hilite_bookend; flip_v |
| sprite | parent character_hub_p1_container; pos (532, 175); dims (30, 40); just [right, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 4; tex character_hub_hilite_bookend |
| sprite | parent character_hub_p1_container; pos (283, 160); dims (264, 40); just [left, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 2; tex hilite_bar_01 |
| element | Type TextElement; parent character_hub_p1_container; font text_a4; Text <user_cash_amount>; pos (390, 567); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 5; shadow_offs (2, 2); shadow_rgba g_menu_colors.black (= [0, 0, 0, 255]); shadow |
| element | Type TextElement; parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "PLAY SHOW"; scale (0.8, 0.75); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| element | Type TextElement; parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "CHANGE CHARACTER"; scale (0.8, 0.75); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| element | Type TextElement; parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "CHANGE OUTFIT"; scale (0.8, 0.75); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| element | Type TextElement; parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "CHANGE GUITAR"; scale (0.8, 0.75); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| element | Type TextElement; parent vparent (= vmenu_character_hub_p2); font fontgrid_title_gh3; Text "ENTER VAULT"; scale (0.8, 0.75); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| element | Type SpriteElement; id ch_gc_logo; parent character_hub_p1_container; texture logo_guitarcenter_128; pos (394, 410); dims (192, 96); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z 0 |
| SetScreenElementProps | id bookEnd1ID (= <id>) hide preserve_flip |
| SetScreenElementProps | id bookEnd2ID (= <id>) hide |
| SetScreenElementProps | id whiteTexHighlightID (= <id>) hide |
| SetScreenElementProps | id bookEnd1ID (= <id>) Unhide preserve_flip |
| SetScreenElementProps | id bookEnd2ID (= <id>) Unhide |
| SetScreenElementProps | id whiteTexHighlightID (= <id>) Unhide |

#### `character_hub_highlighter`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <be1ID>; pos ( (231, 0) + ( y (= ( 167 + ( 47 * <menuItemNum> ) )) * (0, 1) ) ); preserve_flip |
| SetScreenElementProps | id <be2ID>; pos ( (554, 0) + ( y (= ( 167 + ( 47 * <menuItemNum> ) )) * (0, 1) ) ) |
| SetScreenElementProps | id <wthlID>; pos ( (261, 0) + ( y (= ( 167 + ( 47 * <menuItemNum> ) )) * (0, 1) ) + (0, 0) ) |
| SetScreenElementProps | id <be1ID>; pos ( initial_pos (= ( initial_pos (= (302, 439)) + (0, -40) )) + ( <menuItemNum> * vertical_offset (= (0, 47.25)) ) + offset_pos (= (350, 0)) ); preserve_flip |
| SetScreenElementProps | id <be2ID>; pos ( initial_pos (= ( initial_pos (= (302, 439)) + (0, -40) )) + ( <menuItemNum> * vertical_offset (= (0, 47.25)) ) + r_bookend_offset (= (312, 0)) + offset_pos (= (350, 0)) ) |
| SetScreenElementProps | id <wthlID>; pos ( initial_pos (= ( initial_pos (= (302, 439)) + (0, -40) )) + ( <menuItemNum> * vertical_offset (= (0, 47.25)) ) + highlight_offset (= (25, 0)) + offset_pos (= (350, 0)) ) |

#### `character_hub_select_play_show`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id vmenu_character_hub_p1 disable_pad_handling |
| RunScriptOnScreenElement | id ready_container_p1; pos2 (825, 450); params { player = 1 }; drop_in_ready_sign |
| SetScreenElementProps | id vmenu_character_hub_p2 disable_pad_handling |

#### `net_info_panel_hide`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id net_game_info_panel; alpha 0; time 0.1 |

#### `net_info_panel_show`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id net_game_info_panel; alpha 1; time 0.1 |

#### `create_select_guitar_finish_menu`

| Call | Values |
| --- | --- |
| menu | scrollid scrolling_select_finish_p1; vmenuid vmenu_select_finish_p1; name "Select Guitar Finish"; use_backdrop 0; exclusive_device 1 |
| menu | scrollid scrolling_select_finish_p1; vmenuid vmenu_select_finish_p1; name "Select Guitar Finish"; use_backdrop 0 |
| menu | scrollid scrolling_select_finish_p2; vmenuid vmenu_select_finish_p2; name "Select Guitar Finish"; use_backdrop 0; exclusive_device 1 |
| element | Type TextElement; parent vparent (= vmenu_select_finish_p2); font text_a1; Text ( "Finish 1" ); scale 0.75; just [left, top]; rgba [210, 130, 0, 250]; exclusive_device 1 |
| element | Type TextElement; parent vparent (= vmenu_select_finish_p2); font text_a1; Text ( "Finish 2" ); scale 0.75; just [left, top]; rgba [210, 130, 0, 250]; exclusive_device 1 |
| element | Type TextElement; parent vparent (= vmenu_select_finish_p2); font text_a1; Text ( "Finish 1" ); scale 0.75; just [left, top]; rgba [210, 130, 0, 250] |
| element | Type TextElement; parent vparent (= vmenu_select_finish_p2); font text_a1; Text ( "Finish 2" ); scale 0.75; just [left, top]; rgba [210, 130, 0, 250] |

#### `character_hub_go_back`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id vmenu_character_hub_p1 enable_pad_handling |
| RunScriptOnScreenElement | id ready_container_p1 drop_out_ready_sign; params { player = 1 } |
| SetScreenElementProps | id vmenu_character_hub_p2 enable_pad_handling |

### menu_character_select.qb


#### `create_net_game_info_panel`

| Call | Values |
| --- | --- |
| element | Type containerelement; id net_game_info_panel; parent <parent>; pos <pos>; just [left, top]; z_priority -10000 |
| element | Type TextElement; parent cont_id (= <id>); font fontgrid_title_gh3; Text "SETTINGS"; pos (35, 25); scale 0.8; just [left, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); alpha 0.5; z_priority ( <base_z> + text_z (= 0.1) ); shadow_offs (2, 2); shadow_rgba [0, 0, 0, 200]; shadow |
| element | Type TextElement; parent cont_id (= <id>); font fontgrid_title_gh3; Text <mode_text>; pos text_pos_rt (= ( text_pos_rt (= ( (0, 25) + side_offset (= 35) * (1, 0) )) + (0, 1) * <height> + (0, 1) * text_space (= 0) )); scale 0.5; just [left, top]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority ( <base_z> + text_z (= 0.1) ); shadow_offs (2, 2); shadow_rgba [0, 0, 0, 200]; shadow |
| element | Type TextElement; parent cont_id (= <id>); font fontgrid_title_gh3; Text <diff_text>; pos text_pos_rt (= ( text_pos_rt (= ( text_pos_rt (= ( (0, 25) + side_offset (= 35) * (1, 0) )) + (0, 1) * <height> + (0, 1) * text_space (= 0) )) + (0, 1) * <height> + (0, 1) * text_space (= 0) )); scale 0.5; just [left, top]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority ( <base_z> + text_z (= 0.1) ); shadow_offs (2, 2); shadow_rgba [0, 0, 0, 200]; shadow |
| element | Type TextElement; parent cont_id (= <id>); font fontgrid_title_gh3; Text <num_songs_text>; pos text_pos_rt (= ( text_pos_rt (= ( text_pos_rt (= ( text_pos_rt (= ( (0, 25) + side_offset (= 35) * (1, 0) )) + (0, 1) * <height> + (0, 1) * text_space (= 0) )) + (0, 1) * <height> + (0, 1) * text_space (= 0) )) + (0, 1) * <height> + (0, 1) * text_space (= 0) )); scale 0.5; just [left, top]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority ( <base_z> + text_z (= 0.1) ); shadow_offs (2, 2); shadow_rgba [0, 0, 0, 200]; shadow |

#### `create_character_select_menu`

| Call | Values |
| --- | --- |
| menu | font fontgrid_title_gh3; menu_pos (400, 120); scrollid scrolling_character_select_p2; vmenuid vmenu_character_select_p2; use_backdrop 0; font_size 1; exclusive_device 1; no_focus 1 |
| menu | font fontgrid_title_gh3; menu_pos (400, 120); scrollid scrolling_character_select_p1; vmenuid vmenu_character_select_p1; name <menu_title_text>; use_backdrop 0; font_size 1; no_focus 1 |
| element | Type containerelement; id menu_container; parent root_window; pos (0, 0) |
| menu | font fontgrid_title_gh3; menu_pos (400, 120); scrollid scrolling_character_select_p1; vmenuid vmenu_character_select_p1; use_backdrop 0; font_size 1; exclusive_device 1; no_focus 1 |
| element | Type containerelement; id <char_select_parent_container>; parent root_window; pos (0, 0) |
| sprite | id <icon_id_prev>; parent <char_select_parent_container>; pos (1080, 92.5); dims icon_dims (= (48, 96)) flip_h; tex Char_Select_Menu_Arrow |
| DoScreenElementMorph | id <icon_id_prev>; alpha 0 |
| sprite | id <icon_id>; parent <char_select_parent_container>; pos (1044, 208); dims (48, 96); just [center, center]; z 5; tex Char_Select_Default |
| sprite | parent <char_select_parent_container>; pos (1015, 155); scale (14.25, 15.75); rgba [0, 0, 0, 255]; tex white |
| sprite | id <char_select_next_icon>; parent <char_select_parent_container>; pos (1020, 160); dims (48, 96); tex Char_Select_Menu_Arrow |
| DoScreenElementMorph | id <char_select_next_icon>; alpha 0 |
| element | Type containerelement; id <hilite_container>; parent root_window; pos (955, 180) |
| SetScreenElementProps | id <icon_id>; texture ( <profile_struct> . icon_on ) |
| element | Type SpriteElement; id <hilite_id>; parent <hilite_container>; texture <hilite_tex>; pos (80, 40); dims (165, 165); just [center, center]; z_priority 49; blend add |
| element | Type SpriteElement; id gs_frame_header_01; parent <char_select_parent_container>; texture window_header_01; pos (512, 115); just [center, bottom]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 1 |
| sprite | parent <char_select_parent_container>; pos (512, 210); dims (286, 128); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z 1; tex Char_Select_Frame_BG |
| text | parent <char_select_parent_container>; font fontgrid_title_gh3; Text "SELECT YOUR HERO"; pos (512, 135); scale (0.55, 0.55); just [center, center]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z 1 |
| element | Type TextElement; id <cs_name_text>; parent <char_select_parent_container>; font fontgrid_title_gh3; Text <uppercasestring>; pos (512, 219); scale 1; just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z_priority 30; shadow_offs (2, 2); shadow_rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); shadow |
| element | Type containerelement; id select_guitar_container; parent root_window; pos (510, 0) |
| element | Type TextElement; id <cs_name_text>; parent <char_select_parent_container>; font text_a5; Text <uppercasestring>; pos (1005, 80); scale 1; just name_just (= [right, center]); rgba [220, 220, 220, 240]; z_priority 3; shadow_offs (1, 1); shadow |
| element | Type SpriteElement; parent <char_select_parent_container>; texture Song_Summary_Circle_2p; pos (1040, 75); dims (70, 70); just [center, center]; rgba circle_rgba (= [80, 42, 101, 255]); z_priority 2.5 |
| element | Type TextElement; id <player_text_id>; parent <char_select_parent_container>; font fontgrid_title_gh3; Text Text (= ( <profile_struct> . blurb )); pos (1060, 55); scale 1; just player_text_just (= [right, top]); rgba cs_player_color (= purpley (= [240, 220, 255, 255])); z_priority 3 |
| element | Type containerelement; id <char_select_character_container>; parent root_window; pos (0, 0) |

#### `cs_scroll_up_or_down`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <icon_id>; texture ( <profile_struct> . icon_off ) |
| SetScreenElementProps | id <icon_id>; texture ( <profile_struct> . icon_on ) |
| SetScreenElementProps | id <hilite_container>; pos pos (= ( <pos> - (50, 10) )) |
| SetScreenElementProps | id <cs_name_text>; Text <uppercasestring>; scale 1 |
| SetScreenElementProps | id <icon_id>; texture ( <profile_struct> . icon_off ) |
| SetScreenElementProps | id <hilite_container>; pos pos (= ( pos (= ( <pos> - (50, 10) )) - (50, 10) )) |
| SetScreenElementProps | id <icon_id>; texture ( <profile_struct> . icon_on ) |
| SetScreenElementProps | id <cs_name_text>; Text <uppercasestring>; scale 1 |

#### `cs_rotate_hilites_p1`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id cs_hilite2_p1; alpha 0; rot_angle 0 |
| SetScreenElementProps | id cs_hilite3_p1; alpha 0; rot_angle 0 |
| DoScreenElementMorph | id cs_hilite2_p1; alpha 1; rot_angle 360; time <time> |
| DoScreenElementMorph | id cs_hilite3_p1; alpha 1; rot_angle 180; time <time> |

#### `cs_rotate_hilites_p2`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id cs_hilite2_p2; alpha 0; rot_angle 0 |
| SetScreenElementProps | id cs_hilite3_p2; alpha 0; rot_angle 0 |
| DoScreenElementMorph | id cs_hilite2_p2; alpha 1; rot_angle 360; time <time> |
| DoScreenElementMorph | id cs_hilite3_p2; alpha 1; rot_angle 180; time <time> |

#### `cs_load_characters`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id cs_icon_id_next_p2; alpha 1 |
| DoScreenElementMorph | id cs_icon_id_next_p1; alpha 1 |
| DoScreenElementMorph | id cs_icon_id_next_p2; alpha 0 |
| DoScreenElementMorph | id cs_icon_id_next_p1; alpha 0 |
| DoScreenElementMorph | id cs_icon_id_prev_p2; alpha 1 |
| DoScreenElementMorph | id cs_icon_id_prev_p1; alpha 1 |
| DoScreenElementMorph | id cs_icon_id_prev_p2; alpha 0 |
| DoScreenElementMorph | id cs_icon_id_prev_p1; alpha 0 |
| SetScreenElementProps | id <icon_id>; texture ( <profile_struct> . icon_off ) flags (= { flip_v }) |

#### `cs_reset_selectables`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <icon_id>; texture Char_Select_Default |
| SetScreenElementProps | id <icon_id>; texture Char_Select_Default |

#### `cs_set_containers_above_or_below`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <char_select_container>; pos (0, -720) |
| SetScreenElementProps | id <hilite_container>; pos (960, -170) |
| SetScreenElementProps | id <char_select_container>; pos (0, 720) |
| SetScreenElementProps | id <hilite_container>; pos (955, 780) |

### menu_cheats.qb


#### `create_cheats_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id cheats_container; parent root_window; pos (0, 0) |
| backdrop | texture Venue_BG |
| sprite | parent cheats_container; font <video_settings_menu_font>; pos (640, 215); dims (820, 440); just [center, center]; z 1; rot_angle 1; tex options_video_poster |
| text | id cheats_menu_title; parent cheats_container; font text_a5 noshadow; Text 'CHEATS'; pos (910, 402); scale 1.1; just [right, center]; rgba [240, 235, 240, 255] |
| sprite | parent cheats_container; pos (270, 185); scale 0.5; z 20; rot_angle -50; tex tape_H_03 |
| sprite | parent <id>; pos (5, 5); rgba [0, 0, 0, 128]; z 19; tex tape_H_03 |
| sprite | parent cheats_container; pos (930, 380); scale 0.5; z 20; rot_angle -120; tex tape_H_04 |
| sprite | parent <id>; pos (5, 5); rgba [0, 0, 0, 128]; z 19; tex tape_H_04 |
| element | Type containerelement; id cheats_warning_container; parent root_window; pos (640, 540); scale 0.5; alpha 0 |
| sprite | id cheats_warning; parent cheats_warning_container; pos (0, 0); just [center, center]; rgba [96, 0, 0, 255]; z 100; tex Control_pill_body |
| element | Type textblockelement; id first_warning; parent cheats_warning_container; font text_a6; Text <warning_text>; pos (0, 0); dims (1400, 100); scale 1; just [center, center]; rgba [186, 105, 0, 255]; z_priority 101; allow_expansion |
| sprite | parent cheats_warning_container; pos ( -1 * <width> * (0.5, 0) ); dims ( (64, 0) + ( <height> * (0, 1) + (0, 40) ) ); just [right, center]; rgba [96, 0, 0, 255]; z 100; tex Control_pill_end; flip_v |
| sprite | parent cheats_warning_container; pos ( <width> * (0.5, 0) ); dims ( (64, 0) + ( <height> * (0, 1) + (0, 40) ) ); just [left, center]; rgba [96, 0, 0, 255]; z 100; tex Control_pill_end |
| sprite | id cheats_hilite; parent cheats_container; pos (349, 382); dims (230, 20); rgba [150, 0, 50, 255]; z 2; rot_angle 1; tex white |
| menu | rot_angle 1; menu_pos (360, 260); scrollid cheats_scroll; vmenuid cheats_vmenu; spacing -12; text_left |
| element | id Cheat_NoFail_Text; Text Text (= "locked"); text_params2 (= { parent = cheats_vmenu Type = TextElement font = text_a5 rgba = [255, 245, 225, 255] z_priority = 50 rot_angle = 0 scale = 0.63 }) |
| element | id Cheat_AirGuitar_Text; Text Text (= "locked"); text_params2 (= { parent = cheats_vmenu Type = TextElement font = text_a5 rgba = [255, 245, 225, 255] z_priority = 50 rot_angle = 0 scale = 0.63 }) |
| element | id Cheat_Hyperspeed_Text; Text Text (= "locked"); text_params2 (= { parent = cheats_vmenu Type = TextElement font = text_a5 rgba = [255, 245, 225, 255] z_priority = 50 rot_angle = 0 scale = 0.63 }) |
| element | id Cheat_PerformanceMode_Text; Text Text (= "locked"); text_params2 (= { parent = cheats_vmenu Type = TextElement font = text_a5 rgba = [255, 245, 225, 255] z_priority = 50 rot_angle = 0 scale = 0.63 }) |
| element | id Cheat_PrecisionMode_Text; Text Text (= "locked"); text_params2 (= { parent = cheats_vmenu Type = TextElement font = text_a5 rgba = [255, 245, 225, 255] z_priority = 50 rot_angle = 0 scale = 0.63 }) |
| element | id Cheat_EnterCheat_Text; Text "enter cheat"; text_params (= { parent = cheats_vmenu Type = TextElement font = text_a3 rgba = [255, 245, 225, 255] z_priority = 50 rot_angle = 0 scale = 1 }) |

#### `show_cheat_warning`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id cheats_warning_container; alpha 1; time 0.1 |
| DoScreenElementMorph | id cheats_warning_container; alpha 0; time 0.1 |

#### `cheats_morph_hilite`

| Call | Values |
| --- | --- |
| DoMorph | id cheats_hilite; pos <pos>; time <time> |

#### `cheats_create_guitar`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id guitar_sprite; parent cheats_container; texture training_guitar; pos (1200, 545); scale (1, 1); just [left, center]; rgba [255, 255, 255, 255]; z_priority 2; rot_angle 0 |

#### `cheats_create_pressed_notes`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id green_pressed_sprite; parent cheats_container; texture training_guitar_button_down; pos (506, 543); scale (0.36, 0.36); just [center, center]; rgba [0, 165, 130, 255]; z_priority 3; rot_angle 0 |
| element | Type SpriteElement; id red_pressed_sprite; parent cheats_container; texture training_guitar_button_down; pos (573, 543); scale (0.36, 0.36); just [center, center]; rgba [230, 80, 90, 255]; z_priority 3; rot_angle 0 |
| element | Type SpriteElement; id yellow_pressed_sprite; parent cheats_container; texture training_guitar_button_down; pos (640, 543); scale (0.36, 0.36); just [center, center]; rgba [220, 160, 25, 255]; z_priority 3; rot_angle 0 |
| element | Type SpriteElement; id blue_pressed_sprite; parent cheats_container; texture training_guitar_button_down; pos (707, 543); scale (0.36, 0.36); just [center, center]; rgba [0, 135, 210, 255]; z_priority 3; rot_angle 0 |
| element | Type SpriteElement; id orange_pressed_sprite; parent cheats_container; texture training_guitar_button_down; pos (774, 543); scale (0.36, 0.36); just [center, center]; rgba [215, 120, 40, 255]; z_priority 3; rot_angle 0 |

#### `cheats_zoomin_guitar`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id cheats_warning_container; alpha 0; time 1 |
| menu | menu_pos (0, 0); scrollid menu_new_cheat; vmenuid vmenu_new_cheat; use_backdrop 0 |

#### `cheats_do_guitar_morphs`

| Call | Values |
| --- | --- |
| DoMorph | id guitar_sprite; pos (140, 545); scale (1, 1); time 0.75; motion ease_in |
| DoMorph | id guitar_sprite; pos (150, 545); time 0.2; motion ease_out |
| DoMorph | id guitar_sprite; pos (140, 545); time 0.2; motion ease_in |

#### `cheats_zoomout_guitar`

| Call | Values |
| --- | --- |
| DoMorph | id guitar_sprite; pos (150, 545); time 0.2; motion ease_out |
| DoMorph | id guitar_sprite; pos (140, 545); time 0.2; motion ease_in |
| DoMorph | id guitar_sprite; pos (1400, 545); scale (1, 1); time 0.5; motion ease_in |

#### `cheat_award_text`

| Call | Values |
| --- | --- |
| element | Type TextElement; id awardtext; parent cheats_container; font text_a3; Text award_text (= ( guitar_hero_cheats [<index>] . name_text )); pos (360, 360); scale 1; just [left, center]; rgba [255, 255, 255, 255]; z_priority 25; rot_angle 1 |
| element | Type TextElement; id awardtext_sub; parent awardtext; font text_a3; Text 'unlocked'; pos (1, 57); scale 0.7; just [left, center]; rgba [255, 255, 255, 255]; z_priority 25 |
| DoMorph | id cheats_menu_title; alpha 0; time 0.2 |
| DoMorph | id awardtext; alpha 1; time 0.2; motion ease_out |
| DoMorph | id awardtext; alpha 0.3; time 0 |
| DoScreenElementMorph | id awardtext; alpha 0; time 1 |
| DoMorph | id cheats_menu_title; alpha 1; time 0.5 |

#### `toggle_hyperspeed`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; Text <Text> |
| SetScreenElementProps | id <id>; Text <Text> |

#### `toggle_cheat`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; Text <Text> |
| SetScreenElementProps | id <id>; Text <Text> |
| SetScreenElementProps | id <id>; Text "locked" |

### menu_choose_band.qb


#### `create_choose_band_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (400, 270); focus_color lt_violet_grey; unfocus_color dark_red2; scrollid scrolling_choose_band; vmenuid vmenu_choose_band; use_backdrop 0; spacing -9 |
| backdrop | texture Venue_BG |
| SetScreenElementProps | id scrolling_choose_band |
| SetScreenElementProps | id vmenu_choose_band; dims (650, 365); internal_just [center, top] |
| element | Type containerelement; id cb_helper_container; parent root_window; pos (0, 0) |
| element | Type containerelement; id choose_band_header_container; parent root_window; pos (675, 100) |
| element | Type SpriteElement; id big_blue_box; parent choose_band_header_container; pos (-283, 165); dims (655, 80); just [left, bottom]; rgba [30, 110, 160, 0]; rot_angle -2 |
| element | Type SpriteElement; id light_overlay; parent cb_helper_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 99 |
| element | Type SpriteElement; id ticket_image; parent cb_helper_container; texture band_name_ticket; pos (640, 360); dims (1280, 720); just [center, center]; rgba [255, 255, 255, 255]; z_priority 1 |
| element | Type SpriteElement; id random_image; parent cb_helper_container; texture band_name_graphic03; pos (1150, 345); scale (2.05, 2.05); rgba [255, 255, 255, 200]; z_priority 2; relative_scale |
| SetScreenElementProps | id random_image; texture band_name_graphic01 |
| SetScreenElementProps | id random_image; texture band_name_graphic02 |
| SetScreenElementProps | id random_image; texture band_name_graphic03 |
| element | Type SpriteElement; id ticket_overlay; parent cb_helper_container; texture band_name_ticket_bar_overlay; pos (734, 360); dims (684, 680); just [center, center]; rgba [255, 255, 255, 255]; z_priority 2 |
| element | Type TextElement; parent big_blue_box; font text_a10_large; Text choose_band_text (= "CHOOSE BAND"); scale 1.75; just [center, bottom]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]) |
| element | Type SpriteElement; parent big_blue_box; texture white; pos ( ( cb_hlBar_pos (= [(6, 96) (6, 145) (6, 204) (8, 255) (9, 312)]) ) [0] ); dims ( ( cb_hlBar_dims (= [(656, 48) (656, 58) (656, 48) (654, 58) (653, 54)]) ) [0] ); just [top, left]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); alpha 0.8; z_priority 3 |
| element | Type TextElement; parent vmenu_choose_band; font choose_band_menu_font (= text_a3); Text band_name (= <name>); scale (1, 1.3); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); rot_angle -2 |
| SetScreenElementProps | id <id>; scale (0.9, 1.3) |
| SetScreenElementProps | id <id>; scale (1.1, 1.3) |
| SetScreenElementProps | id <id>; scale (1.4, 1.3) |

### menu_choose_part.qb


#### `create_choose_part_menu`

| Call | Values |
| --- | --- |
| element | Type vscrollingmenu; id si_scrolling_menu; parent root_window |
| element | Type vmenu; id si_vmenu_p1; parent si_scrolling_menu; exclusive_device <player1_device> |
| element | Type vmenu; id si_vmenu_p2; parent si_scrolling_menu; exclusive_device <player2_device> |
| backdrop | texture Venue_BG |
| element | Type containerelement; id select_intsrument_container; parent root_window; pos (0, 0) |
| sprite | parent select_intsrument_container; pos (250, 0); dims (768, 768); z 1; tex Instrument_2p_Poster |
| element | Type SpriteElement; parent select_intsrument_container; texture instrument_coop_overlay; pos (625, 320); dims (250, 250); just [center, center]; alpha 1; z_priority 10 |
| sprite | parent select_intsrument_container; pos (190, 260); dims (192, 96); z 10; rot_angle -80; tex Tape_H_01 |
| sprite | parent select_intsrument_container; pos (186, 266); dims (192, 96); rgba [0, 0, 0, 128]; z 10; rot_angle -80; tex Tape_H_01 |
| sprite | parent select_intsrument_container; pos (960, 386); dims (116, 232); z 10; rot_angle -6; tex Tape_V_01; flip_v |
| sprite | parent select_intsrument_container; pos (966, 392); dims (116, 232); rgba [0, 0, 0, 128]; z 10; rot_angle -6; tex Tape_V_01; flip_v |
| text | parent select_intsrument_container; font text_a6; Text 'Player 1'; pos (420, 96); scale 1; rgba [185, 220, 230, 255]; z 5; rot -3 |
| text | parent select_intsrument_container; font text_a6; Text 'Player 2'; pos (650, 538); scale 1; rgba [215, 220, 175, 255]; z 5; rot -3 |
| text | parent select_intsrument_container; font menu_font (= text_a5); Text part_text1 (= "GUITAR"); pos (770, 75); scale 1.1; just [center, top]; rgba [185, 220, 230, 255]; z 5; rot 3 |
| text | parent select_intsrument_container; font menu_font (= text_a5); Text part_text2 (= "BASS"); pos (770, 120); scale 1.1; just [center, top]; rgba [185, 220, 230, 255]; z 5; rot 3 |
| text | parent select_intsrument_container; font menu_font (= text_a5); Text part_text1 (= "GUITAR"); pos (515, 520); scale 1.1; just [center, top]; rgba [215, 220, 175, 255]; z 5; rot 5 |
| text | parent select_intsrument_container; font menu_font (= text_a5); Text part_text2 (= "BASS"); pos (515, 565); scale 1.1; just [center, top]; rgba [215, 220, 175, 255]; z 5; rot 5 |
| sprite | id si_hilite_p1; parent select_intsrument_container; pos <g_si_hilitep1_pos>; dims (216, 64); rgba [5, 30, 35, 255]; z 4; tex Instrument_2p_Hilite |
| sprite | id si_hilite_p2; parent select_intsrument_container; pos <g_si_hilitep2_pos>; dims (216, 64); rgba [65, 25, 10, 255]; z 4; rot_angle 8; tex Instrument_2p_Hilite; flip_h |
| sprite | id si_hilite_bookend_p1a; parent select_intsrument_container; pos (665, 76); z 4.5; tex Instrument_2p_Hilite_End_1a |
| sprite | id si_hilite_bookend_p1b; parent <id>; pos (180, 10); tex Instrument_2p_Hilite_End_1b |
| sprite | id si_hilite_bookend_p2a; parent select_intsrument_container; pos (410, 514); z 4.5; tex Instrument_2p_Hilite_End_2a |
| sprite | id si_hilite_bookend_p2b; parent <id>; pos (180, 20); tex Instrument_2p_Hilite_End_2b |
| sprite | parent select_intsrument_container; pos (0, 0); dims (1280, 720); z 50; tex Instrument_2p_Overlay |

#### `select_instrument_scroll`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id si_hilite_p1; pos (665, 112) |
| SetScreenElementProps | id si_hilite_bookend_p1a; pos (665, 126) |
| SetScreenElementProps | id si_hilite_p1; pos <g_si_hilitep1_pos> |
| SetScreenElementProps | id si_hilite_bookend_p1a; pos (665, 76) |
| SetScreenElementProps | id si_hilite_p2; pos (410, 538); flip_h |
| SetScreenElementProps | id si_hilite_bookend_p2a; pos (410, 558) |
| SetScreenElementProps | id si_hilite_p2; pos <g_si_hilitep2_pos> flip_h |
| SetScreenElementProps | id si_hilite_bookend_p2a; pos (410, 514) |

#### `select_instrument_randomize_bookends`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <a>; texture Instrument_2p_Hilite_End_1a |
| SetScreenElementProps | id <a>; texture Instrument_2p_Hilite_End_1b |
| SetScreenElementProps | id <b>; texture Instrument_2p_Hilite_End_1a |
| SetScreenElementProps | id <b>; texture Instrument_2p_Hilite_End_1b |
| SetScreenElementProps | id <a>; texture Instrument_2p_Hilite_End_2a |
| SetScreenElementProps | id <a>; texture Instrument_2p_Hilite_End_2b |
| SetScreenElementProps | id <b>; texture Instrument_2p_Hilite_End_2a |
| SetScreenElementProps | id <b>; texture Instrument_2p_Hilite_End_2b |

#### `create_ready_icons`

| Call | Values |
| --- | --- |
| element | Type containerelement; id ready_container_p1; parent parent1 (= root_window); pos <pos1>; scale 1; just [left, top]; alpha 0; z_priority 70; rot_angle -10 |
| sprite | parent ready_container_p1; dims (128, 128); tex Dialog_Title_BG flip_v |
| sprite | parent ready_container_p1; pos (64, -64); dims (128, 128); tex Dialog_Title_BG |
| text | parent ready_container_p1; font text_a4; Text 'READY!'; pos (-15, -35); scale (1.25, 0.9); rgba [223, 223, 223, 255]; z 75 |
| SetScreenElementProps | id <id>; scale 1 |
| element | Type containerelement; id ready_container_p2; parent parent2 (= root_window); pos <pos2>; scale 1; just [left, top]; alpha 0; z_priority 70; rot_angle 10 |
| sprite | parent ready_container_p2; dims (128, 128); tex Dialog_Title_BG flip_v |
| sprite | parent ready_container_p2; pos (64, -64); dims (128, 128); tex Dialog_Title_BG |
| text | parent ready_container_p2; font text_a4; Text 'READY!'; pos (-15, -35); scale (1.25, 0.9); rgba [223, 223, 223, 255]; z 75 |
| SetScreenElementProps | id <id>; scale 1 |

#### `drop_in_ready_sign`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <ready_container>; alpha 1 |
| DoScreenElementMorph | id <ready_container>; scale 0.5; time 0.1 |
| DoScreenElementMorph | id <ready_container>; scale 1; time 0.1 |

#### `drop_out_ready_sign`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <ready_container>; scale 0.5; time 0.1 |
| DoScreenElementMorph | id <ready_container>; scale 1; time 0.1 |
| DoScreenElementMorph | id <ready_container>; alpha 0 |

#### `change_pos_ready_sign`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ready_container_p1; pos <pos> |
| SetScreenElementProps | id ready_container_p2; pos <pos> |

### menu_choose_practice_part.qb


#### `create_choose_practice_part_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id cpp_container; parent root_window; pos (0, 0); just [left, top] |
| menu | menu_pos (845, 258); scrollid cpp_scroll; vmenuid cpp_vmenu; spacing -45 |
| backdrop | texture Venue_BG |
| element | Type SpriteElement; parent cpp_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 99 |
| sprite | parent cpp_container; pos (186, 15); dims (672, 672); z 1; rot_angle -2; tex Practice_Poster_3 |
| sprite | parent cpp_container; pos (500, 650); z 3; rot_angle -12; tex Toprockers_Tape_2; flip_v |
| sprite | parent cpp_container; pos (565, -95); z 3; rot_angle 80; tex Toprockers_Tape_1 |
| sprite | parent cpp_container; pos (500, -85); z 3; rot_angle 80; tex Toprockers_Tape_2 |
| sprite | parent cpp_container; pos (435, -75); z 3; rot_angle 78; tex Toprockers_Tape_2 |
| element | Type textblockelement; id header; parent cpp_container; font menu_choose_practice_part_font (= fontgrid_title_gh3); Text "PRACTICE PART"; pos (360, 70); dims (100, 300); scale 1.5; just [left, top]; internal_just [left, top]; rgba [35, 100, 130, 255]; z 2; rot_angle -2; line_spacing 0.62 |
| sprite | parent cpp_container; pos (680, 256); dims (332, 70); z 2; tex Dialog_BG |
| sprite | parent cpp_container; pos (680, 326); dims (332, 70); z 2; tex Dialog_BG flip_h |
| sprite | id cpp_hi_left; parent cpp_container; pos (720, 325); just [right, center]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z 5; tex Dialog_Highlight flip_v |
| sprite | id cpp_hi_right; parent cpp_container; pos (910, 325); just [left, center]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z 5; tex Dialog_Highlight |
| element | Type containerelement; id cpp_guitar; parent cpp_vmenu; dims (100, 100) |
| element | Type TextElement; id guitar_text; parent cpp_guitar; font menu_choose_practice_part_font (= fontgrid_title_gh3); Text guitar_or_lead_text (= "LEAD"); scale vector:(1, 0, 1); just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 5; font_spacing 0 |
| element | Type containerelement; id cpp_bass; parent cpp_vmenu; dims (100, 100) |
| element | Type TextElement; id bass_text; parent cpp_bass; font menu_choose_practice_part_font (= fontgrid_title_gh3); Text bass_or_rhythm_text (= "RHYTHM"); scale vector:(1, 0, 1); just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 5; font_spacing 0 |

#### `menu_choose_practice_part_highlighter`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id cpp_hi_left; pos new_pos_l (= ( (840, 295) + y_off (= (0, 60)) - <width> * (0.5, 0) )) preserve_flip |
| SetScreenElementProps | id cpp_hi_right; pos new_pos_r (= ( (850, 295) + y_off (= (0, 60)) + <width> * (0.5, 0) )) |
| SetScreenElementProps | id cpp_hi_left; pos new_pos_l (= ( (840, 295) + y_off (= (0, 60)) - <width> * (0.5, 0) )) preserve_flip |
| SetScreenElementProps | id cpp_hi_right; pos new_pos_r (= ( (850, 295) + y_off (= (0, 60)) + <width> * (0.5, 0) )) |

### menu_choose_practice_section.qb


#### `create_choose_practice_section_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id cps_container; parent root_window; pos (0, 0) |
| element | Type TextElement; id header; parent ds_container; font detailed_stats_font (= text_a3); Text menu_choose_practice_section_start_text (= SELECT START SECTION); pos (250, 245); scale (1, 1.75); just [left, top]; rgba [190, 29, 30, 255]; z_priority 2 |
| element | Type TextElement; id <entry_id>; parent ds_container; font text_a4; pos (640, 326); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| element | Type SpriteElement; id cps_menu; parent root_window; pos (0, 0); dims (1280, 720); just [left, top]; rgba [100, 100, 100, 255]; z_priority -1; exclusive_device 0 |
| element | Type SpriteElement; id highlight_bar; parent ds_container; pos (640, 347); dims (830, 48); just [center, top]; rgba [130, 0, 0, 100] |

#### `menu_choose_practice_section_refresh_entries`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <entry_id>; Text "ALL SECTIONS" |
| SetScreenElementProps | id <entry_id>; Text <uppercasestring> |
| SetScreenElementProps | id <entry_id>; rgba menu_choose_practice_section_inactive_color (= [0, 0, 0, 80]) |
| SetScreenElementProps | id <entry_id>; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id <entry_id>; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id <entry_id>; rgba menu_focus_color (= [170, 80, 115, 255]) |

#### `menu_choose_practice_section_refresh_highlight_bar`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id highlight_bar; pos ( <pos> + (0, 9.5) ); dims (830, 48) |
| SetScreenElementProps | id highlight_bar; pos start_pos (= ( <pos> + (0, 9.5) )); dims dims (= ( dims_base (= ( <pos> - start_pos (= ( <pos> + (0, 9.5) )) + (0, 4) )) + (1, 0) * highlight_width (= ( right_column_x - left_column_x + 50 )) + (0, 1) * height (= ( height (= 48) + 5 )) )) |

### menu_choose_practice_speed.qb


#### `create_choose_practice_speed_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (640, 285); focus_color cream; unfocus_color cream; scrollid cps_scroll; vmenuid cps_vmenu; spacing -60 |
| element | Type containerelement; id cps_speed_container; parent root_window; pos (0, 0) |
| sprite | parent cps_speed_container; pos (640, 360); dims (320, 320); just [right, bottom]; z 600; tex practice_speed_bg; flip_v |
| sprite | parent cps_speed_container; pos (640, 360); dims (320, 320); just [left, bottom]; z 600; tex practice_speed_bg |
| sprite | parent cps_speed_container; pos (640, 360); dims (320, 320); just [left, top]; z 600; tex practice_speed_bg; flip_h |
| element | Type SpriteElement; parent cps_speed_container; texture practice_speed_bg; pos (640, 360); dims (320, 320); just [right, top]; z_priority 600; flip_v flip_h |
| sprite | id cps_hilite; parent cps_speed_container; just [center, center]; rgba [120, 90, 140, 255]; z 699; tex hilite_bar_01 |
| sprite | id cps_hilite_be1; parent cps_speed_container; dims (50, 55); just [right, center]; rgba [120, 90, 140, 255]; z 699; tex character_hub_hilite_bookend; flip_v |
| sprite | id cps_hilite_be2; parent cps_speed_container; dims (50, 55); just [left, center]; rgba [120, 90, 140, 255]; z 699; tex character_hub_hilite_bookend |
| element | Type SpriteElement; parent cps_speed_container; texture gradient_128; pos (0, 0); dims (1280, 720); just [left, top]; rgba [0, 0, 0, 180]; z_priority 500 |
| element | Type TextElement; parent cps_speed_container; font text_a10; Text 'Select Speed'; pos (640, 240); scale 1.5; just [center, center]; rgba [200, 90, 130, 255]; z_priority 700 |
| element | Type containerelement; dims (0, 100); text_params (= { parent = cps_vmenu Type = TextElement font = ( menu_choose_practice_speed_font ) rgba = ( ( g_menu_colors ) . lt_violet_grey ) z_priority = 700 scale = 1.05 just = [center, center] }) |
| element | id ps_fullspeed; parent <id>; Text "FULL SPEED"; text_params (= { parent = cps_vmenu Type = TextElement font = ( menu_choose_practice_speed_font ) rgba = ( ( g_menu_colors ) . lt_violet_grey ) z_priority = 700 scale = 1.05 just = [center, center] }) |
| element | Type containerelement; dims (0, 100); text_params (= { parent = cps_vmenu Type = TextElement font = ( menu_choose_practice_speed_font ) rgba = ( ( g_menu_colors ) . lt_violet_grey ) z_priority = 700 scale = 1.05 just = [center, center] }) |
| element | id ps_slow; parent <id>; Text "SLOW"; text_params (= { parent = cps_vmenu Type = TextElement font = ( menu_choose_practice_speed_font ) rgba = ( ( g_menu_colors ) . lt_violet_grey ) z_priority = 700 scale = 1.05 just = [center, center] }) |
| element | Type containerelement; dims (0, 100); text_params (= { parent = cps_vmenu Type = TextElement font = ( menu_choose_practice_speed_font ) rgba = ( ( g_menu_colors ) . lt_violet_grey ) z_priority = 700 scale = 1.05 just = [center, center] }) |
| element | id ps_slower; parent <id>; Text "SLOWER"; text_params (= { parent = cps_vmenu Type = TextElement font = ( menu_choose_practice_speed_font ) rgba = ( ( g_menu_colors ) . lt_violet_grey ) z_priority = 700 scale = 1.05 just = [center, center] }) |
| element | Type containerelement; dims (0, 100); text_params (= { parent = cps_vmenu Type = TextElement font = ( menu_choose_practice_speed_font ) rgba = ( ( g_menu_colors ) . lt_violet_grey ) z_priority = 700 scale = 1.05 just = [center, center] }) |
| element | id ps_slowest; parent <id>; Text "SLOWEST"; text_params (= { parent = cps_vmenu Type = TextElement font = ( menu_choose_practice_speed_font ) rgba = ( ( g_menu_colors ) . lt_violet_grey ) z_priority = 700 scale = 1.05 just = [center, center] }) |

#### `practice_speed_menu_unfocus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]) |
| SetScreenElementProps | id <id>; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]) |

#### `practice_choose_speed_hilite`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id cps_hilite; pos <pos>; dims new_dims (= ( <width> * (1.25, 0) + (0, 55) )) |
| SetScreenElementProps | id cps_hilite_be1; pos ( <pos> - ( new_dims (= ( <width> * (1.25, 0) + (0, 55) )) . (0.5, 0) * (1, 0) ) + (0, 0) ); preserve_flip |
| SetScreenElementProps | id cps_hilite_be2; pos ( <pos> + ( new_dims (= ( <width> * (1.25, 0) + (0, 55) )) . (0.5, 0) * (1, 0) ) + (0, 0) ) |

### menu_controller_disconnect.qb


#### `create_controller_disconnect_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id cd_static_text_container; parent root_window; pos (0, 0) |
| menu | menu_pos (550, 500); scrollid cd_scrolling_menu; vmenuid cd_vmenu; use_backdrop 0; exclusive_device -1; spacing -20 |
| element | Type textblockelement; parent cd_static_text_container; font menu_font (= fontgrid_title_gh3); Text rocking_out_text (= "YOU ARE ROCKING OUT A BIT TOO HARD"); pos (640, 160); dims (500, 200); scale 1; just [center, top]; rgba [150, 0, 0, 250]; z_priority 1000 |
| element | Type textblockelement; parent cd_static_text_container; font menu_font (= fontgrid_title_gh3); Text <please_reconnect_text>; pos (640, 270); dims (550, 300); scale 0.85; just [center, top]; rgba [210, 210, 210, 250]; z_priority 1000 |
| sprite | parent cd_static_text_container; pos (448, 470); scale (1.5, 1.5); z 1000; tex Dialog_BG |
| sprite | parent cd_static_text_container; pos (448, 550); scale (1.5, 1.5); z 1000; tex Dialog_BG flip_h |
| sprite | parent cd_static_text_container; pos (462, 550); scale (89, 7.5); rgba offwhite (= [223, 223, 223, 255]); z 1000.1; tex white |
| sprite | parent cd_static_text_container; pos (448, 540); scale (1.89, 1.875); z 1000.2; rot_angle 5; tex Dialog_Frame_Joiner |
| sprite | parent cd_static_text_container; pos (770, 547); scale (1.89, 1.875); z 1000.2; rot_angle -5; tex Dialog_Frame_Joiner; flip_v |
| sprite | id hi_right; parent cd_static_text_container; pos (770, 553); scale (1.25, 1.25); z 1000.3; tex Dialog_Highlight |
| sprite | id hi_left; parent cd_static_text_container; pos (500, 553); scale (1.25, 1.25); z 1000.3; tex Dialog_Highlight flip_v |
| element | Type TextElement; parent cd_vmenu; font menu_font (= fontgrid_title_gh3); Text "RESUME"; scale (1.2, 1.25); just [left, top]; rgba [180, 50, 50, 255]; z_priority 1000.2 |
| element | Type TextElement; parent cd_vmenu; font menu_font (= fontgrid_title_gh3); Text "QUIT"; scale (1.2, 1.25); just [left, top]; rgba [0, 0, 0, 255]; z_priority 1000.2 |
| sprite | id controller_disconnect_pill; parent cd_static_text_container; pos (750, 80); dims (384, 80); just [center, center]; rgba [50, 50, 50, 212]; z 100; tex Control_Pill_Fill |
| text | id controller_disconnect_text; parent cd_static_text_container; font text_a10; Text "PLEASE RECONNECT CONTROLLER"; pos (750, 75); scale 0.7; just [center, center]; rgba [223, 223, 223, 255]; z 101 |

#### `menu_controller_disconnect_wait_for_reconnect`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id controller_disconnect_pill; scale 0; time 0.25; relative_scale |
| DoScreenElementMorph | id controller_disconnect_text; scale 0; time 0.25 |

#### `controller_disconnect_resume_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos (470, 505); flip_v |
| SetScreenElementProps | id hi_right; pos (735, 505) |

#### `controller_disconnect_quit_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos (510, 565); flip_v |
| SetScreenElementProps | id hi_right; pos (690, 565) |

### menu_controller_settings.qb


#### `create_controller_settings_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id cs_container; parent root_window; pos (0, 0); just [left, top] |
| menu | menu_pos (465, 310); scrollid cs_scroll; vmenuid cs_vmenu; spacing -10; exclusive_device 0 |
| element | Type TextElement; parent cs_scroll; font cs_menu_font (= fontgrid_title_gh3); Text "CONTROLLER SETTINGS"; pos (180, -30); scale 1.3; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 100 |
| element | Type SpriteElement; parent cs_container; texture menu_pause_frame_banner; pos (640, 540); just [center, center]; z_priority 200 |
| element | Type TextElement; parent <id>; font text_a6; Text "PAUSED"; pos (125, 53); scale 0.8; rgba [170, 90, 30, 255] |
| menu | menu_pos menu_pos (= (465, 310)) text_left; focus_color creamy_grey; unfocus_color chocolate; scrollid cs_scroll; vmenuid cs_vmenu |
| backdrop | texture Venue_BG |
| element | Type SpriteElement; id cs_light_overlay; parent cs_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 99 |
| sprite | parent cs_container; pos (135, 30); dims (640, 620); z 5; rot_angle -1.5; tex Options_Controller_Poster |
| sprite | parent cs_container; pos (525, 130); dims (552, 266); tex Options_Controller_Poster2 |
| sprite | parent cs_container; pos (610, 0); dims (120, 60); z 6; rot_angle 60; tex tape_H_03 |
| sprite | parent cs_container; pos (608, 5); dims (120, 60); rgba [0, 0, 0, 128]; z 6; rot_angle 60; tex tape_H_03 |
| sprite | parent cs_container; pos (760, 106); dims (140, 65); z 4; tex tape_H_04 |
| sprite | parent cs_container; pos (763, 111); dims (140, 65); rgba [0, 0, 0, 128]; z 4; tex tape_H_04 |
| sprite | parent cs_container; pos (250, 360); dims (80, 142); z 6; rot_angle -10; tex Tape_V_01; flip_v |
| sprite | parent cs_container; pos (255, 363); dims (80, 142); rgba [0, 0, 0, 128]; z 6; rot_angle -10; tex Tape_V_01; flip_v |
| sprite | parent cs_container; pos (750, 380); dims (112, 54); z 4; rot_angle -40; tex Tape_H_02 |
| sprite | parent cs_container; pos (753, 383); dims (112, 54); rgba [0, 0, 0, 128]; z 3; rot_angle -40; tex Tape_H_02 |
| element | Type TextElement; id cs_controller_text; parent cs_container; font text_a6; Text "Controller"; pos (465, 571); scale (0.65000004, 0.8); rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 6; rot_angle -1.5 |
| element | Type TextElement; id cs_options_text; parent cs_container; font text_a6; Text "Options"; pos (460, 293); scale (0.5, 0.4); rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 6; rot_angle -16 |
| sprite | parent cs_container; pos (945, 205); scale 0.7; z 4; rot_angle -5; tex Options_Controller_CheckBG; flip_h |
| sprite | id cs_check_1; parent cs_container; pos (975, 212); scale 0.7; z 6; tex Options_Controller_X |
| sprite | parent cs_container; pos (950, 251); scale 0.7; z 5; rot_angle -5; tex Options_Controller_CheckBG |
| sprite | id cs_check_2; parent cs_container; pos (970, 245); scale 0.7; z 6; tex Options_Controller_X |
| sprite | id cs_highlighter; parent cs_container; pos ( cs_highlighter_positions [0] ); dims (460, 58); z 4; rot_angle 1; tex Options_Controller_Highlight |
| element | id lefty_flip_p1_se exclusive_params (= { exclusive_device = ( primary_controller ) }); Text p1_l_flip_text (= "P1 Lefty Flip:"); text_params (= { parent = cs_vmenu Type = TextElement font = font (= text_a6) scale = 0.7 rgba = ( menu_unfocus_color ) z_priority = z (= 5) rot_angle = 1.5 }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id lefty_flip_p2_se exclusive_params (= { exclusive_device = ( primary_controller ) }); Text p2_l_flip_text (= "P2 Lefty Flip:"); text_params (= { parent = cs_vmenu Type = TextElement font = font (= text_a6) scale = 0.7 rgba = ( menu_unfocus_color ) z_priority = z (= 5) rot_angle = 1.5 }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id cs_calibrate_whammy_menu_item text_params (= { parent = cs_vmenu Type = TextElement font = font (= text_a6) scale = 0.7 rgba = ( menu_unfocus_color ) z_priority = z (= 5) rot_angle = 1.5 }); Text "Calibrate Whammy" |
| SetScreenElementProps | id <id>; scale 1 |
| SetScreenElementProps | id cs_calibrate_whammy_menu_item; rgba [128, 128, 128, 255]; not_focusable |

#### `controller_settings_menu_highlighter`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id cs_highlighter; pos ( cs_highlighter_positions [<index>] ) |

#### `controller_settings_menu_update_lefty_flip_p1_value`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id cs_check_1; texture Options_Controller_Check |
| SetScreenElementProps | id lefty_flip_p1_se; Text 'P1 Lefty Flip: ON' |
| SetScreenElementProps | id cs_check_1; texture Options_Controller_X |
| SetScreenElementProps | id lefty_flip_p1_se; Text 'P1 Lefty Flip: OFF' |

#### `controller_settings_menu_update_lefty_flip_p2_value`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id cs_check_2; texture Options_Controller_Check |
| SetScreenElementProps | id lefty_flip_p2_se; Text 'P2 Lefty Flip: ON' |
| SetScreenElementProps | id cs_check_2; texture Options_Controller_X |
| SetScreenElementProps | id lefty_flip_p2_se; Text 'P2 Lefty Flip: OFF' |

### menu_credits.qb


#### `create_credits_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id credits_backdrop_container; parent root_window; pos (0, 0); just [left, top] |
| element | Type SpriteElement; id credits_backdrop; parent credits_backdrop_container; texture endcredits_BG; pos (640, 360); dims (1300, 740); just [center, center]; rgba [255, 255, 255, 255]; alpha 1; z_priority 0 |
| RunScriptOnScreenElement | id <id> circulator |
| menu | scrollid mc_scroll; vmenuid mc_vmenu |
| menu | scrollid mc_scroll; vmenuid mc_vmenu |

#### `scrolling_list_add_item`

| Call | Values |
| --- | --- |
| element | Type textblockelement; id <item_id>; parent credits_list_container; font text_a4; Text Text (= " "); pos (0, 0); dims <dims> allow_expansion; just [center, bottom]; internal_just [center, bottom]; rgba color (= <color_body>); alpha 0; z_priority 1000; shadow_offs (1, 1); shadow_rgba color_shadow (= [0, 0, 0, 255]); internal_scale 0.5; shadow |
| SetScreenElementProps | id <item_id>; pos item_pos (= ( <base_pos> + ( item_height (= ( <height> + <spacer> )) * (0, 1) ) )) |
| RunScriptOnScreenElement | <...> |

#### `scrolling_list_move_item`

| Call | Values |
| --- | --- |
| DoMorph | pos target_pos (= ( <item_pos> - ( (0, 1) * <distance> ) )); time ( <time> ) |

#### `fadein_team_photos`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <team_photo_checksum>; parent <team_photos_container>; texture texture (= ( <texture_array> [photo_count (= 0)] )); pos <pos>; scale 0.7; just [center, center]; rgba [255, 255, 255, 255]; alpha 0; z_priority 25 |
| DoScreenElementMorph | id <team_photo_checksum>; scale 1.2; alpha 1; rot_angle random_rot (= ( <random_rot> * <rot_direction> )); time 3; motion smooth |
| DoScreenElementMorph | id <team_photo_checksum>; alpha 0; time 2 |

#### `scrolling_list_init_credits`

| Call | Values |
| --- | --- |
| element | Type containerelement; id credits_list_container; parent root_window; pos (0, 0) |

### menu_data_settings.qb


#### `create_data_settings_menu`

| Call | Values |
| --- | --- |
| backdrop | texture Venue_BG |
| element | Type containerelement; id data_settings_container; parent root_window |
| sprite | parent data_settings_container; pos (640, 360); dims (384, 768); just [center, center]; rot_angle -3; tex data_settings_poster |
| menu | menu_pos (520, 80); scrollid cds_scroll; vmenuid cds_vmenu; spacing -10; default_colors 0 |
| element | id ds_choosedevice; parent cds_vmenu; Text "CHOOSE DEVICE"; rot_angle -6; text_params (= { Type = TextElement font = data_settings_menu_font rgba = menu_unfocus_color rot_angle = rot (= -3) z_priority = 5 }) |
| element | id ds_cancel; parent cds_vmenu; Text "CANCEL"; rot_angle -6; text_params (= { Type = TextElement font = data_settings_menu_font rgba = menu_unfocus_color rot_angle = rot (= -3) z_priority = 5 }) |
| menu | just [center, top]; menu_pos (830, 105); scrollid cds_scroll; vmenuid cds_vmenu; spacing -10; default_colors 0 |
| element | Type containerelement; parent cds_vmenu; dims (200, 52) |
| element | id ds_savegame; parent <id>; Text "SAVE GAME"; rot_angle -3; text_params (= { Type = TextElement font = data_settings_menu_font rgba = menu_unfocus_color rot_angle = rot (= -3) z_priority = 5 }) |
| element | Type containerelement; parent cds_vmenu; dims (200, 52) |
| element | id ds_loadgame; parent <id>; Text "LOAD GAME"; rot_angle -1; shadow_offs (2, 2); shadow_rgba [175, 175, 150, 255]; text_params (= { Type = TextElement font = data_settings_menu_font rgba = menu_unfocus_color rot_angle = rot (= -3) z_priority = 5 }); shadow |
| element | Type containerelement; parent cds_vmenu; dims (200, 52) |
| element | id ds_autosave shadow; parent <id>; Text "Autosave:"; shadow_offs (2, 2); shadow_rgba [175, 175, 150, 255]; text_params (= { Type = TextElement font = data_settings_menu_font rgba = menu_unfocus_color rot_angle = rot (= -3) z_priority = 5 }) |
| element | Type SpriteElement; id ds_autosave_tex; parent data_settings_container; texture autosave_tex (= data_settings_checkmark); pos (730, 215); just [center, center]; z_priority 5; rot_angle -3 |
| element | Type SpriteElement; id ds_hilite; parent data_settings_container; texture data_settings_hilite; pos (630, 141); just [center, center]; rgba [180, 55, 25, 255]; z_priority 4; rot_angle -3 |
| element | Type TextElement; parent data_settings_container; font text_a10; Text "DATA SETTINGS"; pos (650, 600); just [center, center]; rgba [223, 223, 223, 255]; z_priority 5; rot_angle -3 |
| element | Type SpriteElement; parent data_settings_container; texture Tape_H_02; pos (480, 90); dims (128, 64); z_priority 20; flip_h flip_v |
| element | Type SpriteElement; parent <id>; texture Tape_H_02; pos (10, 10); just [left, top]; rgba [0, 0, 0, 128]; z_priority 19 |
| element | Type SpriteElement; parent data_settings_container; texture Tape_H_02; pos (800, 630); dims (128, 64); z_priority 20; rot_angle -25 |
| element | Type SpriteElement; parent <id>; texture Tape_H_02; pos (10, 10); just [left, top]; rgba [0, 0, 0, 128]; z_priority 19 |
| element | Type SpriteElement; parent data_settings_container; texture tape_V_02; pos (820, 260); dims (64, 128); z_priority 20; rot_angle -25; flip_v |
| element | Type SpriteElement; parent <id>; texture tape_V_02; pos (-20, 20); just [left, top]; rgba [0, 0, 0, 128]; z_priority 19 |
| element | Type SpriteElement; parent data_settings_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; rgba [255, 255, 255, 255]; z_priority 99 |

#### `menu_data_settings_choosedevice_focus`

| Call | Values |
| --- | --- |
| DoMorph | id ds_hilite; pos (630, 141); time 0.05 |

#### `menu_data_settings_overwrite_focus`

| Call | Values |
| --- | --- |
| DoMorph | id ds_hilite; pos (630, 141); time 0.05 |

#### `menu_data_settings_cancel_focus`

| Call | Values |
| --- | --- |
| DoMorph | id ds_hilite; pos (630, 180); time 0.05 |

#### `menu_data_settings_savegame_focus`

| Call | Values |
| --- | --- |
| DoMorph | id ds_hilite; pos (630, 141); time 0.05 |

#### `menu_data_settings_loadgame_focus`

| Call | Values |
| --- | --- |
| DoMorph | id ds_hilite; pos (630, 180); time 0.05 |

#### `menu_data_settings_autosave_focus`

| Call | Values |
| --- | --- |
| DoMorph | id ds_hilite; pos (630, 225); time 0.05 |

#### `menu_data_settings_toggle_autosave`

| Call | Values |
| --- | --- |
| DoMorph | id ds_autosave_tex; alpha 0; time <time> |
| SetScreenElementProps | id ds_autosave_tex; texture data_settings_xmark |
| DoMorph | id ds_autosave_tex; alpha 1; time <time> |
| DoMorph | id ds_autosave_tex; alpha 0; time <time> |
| SetScreenElementProps | id ds_autosave_tex; texture data_settings_checkmark |
| DoMorph | id ds_autosave_tex; alpha 1; time <time> |

### menu_detailed_stats.qb


#### `create_detailed_stats_menu`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; parent ds_container; texture circle_pen; pos ( circle_pos (= [(327, 349) , (873.9, 349)]) [better_player (= 0)] ); dims ( (1.8, 0) * <width> + (0, 4.25) * <height> ); just [center, center]; rgba [60, 70, 115, 100]; z_priority 7 |
| element | Type TextElement; id best_text; parent ds_container; font text_a3; Text "BEST!"; pos ( best_pos (= [(595, 365) , (665, 365)]) [better_player (= 0)] ); scale 1.4; rgba [60, 70, 115, 100]; z_priority 7; rot_angle ( rot_vals (= [-3 , 3]) [better_player (= 0)] ) |

#### `detailed_stats_create_container`

| Call | Values |
| --- | --- |
| element | Type containerelement; id ds_container; parent root_window; pos (0, 0) |
| element | Type TextElement; id continue_text; parent root_window; font cash_reward_font (= text_a4); pos (50, 23); scale 0.8; just [left, center]; rgba [0, 0, 0, 255]; z_priority 101; exclusive_device 0 |
| element | Type SpriteElement; id detailed_stats_paper_top; parent ds_container; texture Detailed_stats_sheet_top; pos (140, 50); just [left, top]; z_priority 1; rot_angle 2 |
| element | Type TextElement; parent ds_container; font detailed_stats_font (= text_a3); Text "PRACTICE SECTIONS"; pos (250, 125); scale (1.7, 2.25); just [left, top]; rgba [118, 29, 30, 255]; z_priority 2 |
| element | Type TextElement; parent ds_container; font detailed_stats_font (= text_a3); Text "DETAILED"; pos (250, 125); scale 2.75; just [left, top]; rgba [118, 29, 30, 255]; z_priority 2 |
| element | Type TextElement; parent ds_container; font detailed_stats_font (= text_a3); Text "BREAKDOWN"; pos (250, 215); scale 2.75; just [left, top]; rgba [118, 29, 30, 255]; z_priority 2 |
| element | Type containerelement; id detailed_stats_bg_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; id detailed_stats_bg0; parent detailed_stats_bg_container; texture Detailed_stats_BG; pos (0, 0); dims (1280, 240); just [left, top]; rgba [255, 255, 255, 255]; z_priority 0 |
| element | Type SpriteElement; id detailed_stats_bg1; parent detailed_stats_bg_container; texture Detailed_stats_BG; pos (0, 240); dims (1280, 240); just [left, top]; rgba [255, 255, 255, 255]; z_priority 0 |
| element | Type SpriteElement; id detailed_stats_bg2; parent detailed_stats_bg_container; texture Detailed_stats_BG; pos (0, 480); dims (1280, 240); just [left, top]; rgba [255, 255, 255, 255]; z_priority 0 |
| element | Type SpriteElement; id detailed_stats_bg3; parent detailed_stats_bg_container; texture Detailed_stats_BG; pos (0, 720); dims (1280, 240); just [left, top]; rgba [255, 255, 255, 255]; z_priority 0 |
| element | Type SpriteElement; id ds_spotlight; parent root_window; texture Detailed_stats_spotlight_overlay; pos (0, 0); dims (1280, 720); just [left, top]; rgba [255, 255, 255, 255]; z_priority 7; blend sub |

#### `add_text_to_column`

| Call | Values |
| --- | --- |
| element | Type TextElement; id <entry_id>; parent ds_container; font font (= text_a4); Text display_string (= uppercasestring (= "")); pos ( (1, 0) * <column_x> + (0, 1) * <column_y_end> ); scale 1; just ( <column_just> ); rgba rgba (= [75, 75, 75, 255]); z_priority 6; rot_angle 0; font_spacing 4 |
| element | Type SpriteElement; parent ds_container; pos ( (1, 0) * ( left_column_x - 25 ) + (0, 1) * ( <column_y_end> - 4 ) ); dims ( (1, 0) * highlight_width (= ( right_column_x - left_column_x + 50 )) + (0, 1) * height (= ( <height> - 1 )) ); just [left, top]; rgba [0, 0, 0, 25]; z_priority 3 |

#### `menu_detailed_stats_move_screen_down`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ds_container; pos (0, 0) |

#### `menu_detailed_stats_move_screen_up`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ds_container; pos (0, 0) |

#### `menu_ds_scroll_background`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id detailed_stats_bg_container; pos (0, 0) |
| SetScreenElementProps | id detailed_stats_bg_container; pos ( (0, -1) * <mod> ) |

#### `menu_detailed_stats_add_paper_sprites`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; parent ds_container; texture Detailed_stats_sheet_bottom; pos (129, 100); dims (1016, 128); just [left, top]; z_priority 2; rot_angle 2 |
| element | Type SpriteElement; parent ds_container; texture Detailed_stats_sheet_L; pos (129, 304); dims (32, -67); just [left, top]; z_priority 2 |
| element | Type SpriteElement; parent ds_container; texture Detailed_stats_sheet_R; pos (1087, 339); dims (64, -67.666667); just [left, top]; z_priority 2 |
| element | Type SpriteElement; parent ds_container; pos (139, 304); dims (976, -170); just [left, top]; rgba [255, 255, 255, 255]; z_priority 1 |

#### `add_divider_graphic`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; parent ds_container; texture Detailed_stats_divider; pos ( (1, 0) * center_column_x + (0, 1) * ( divider_y (= ( <pos> [1] )) - 8 ) ); scale (2.5, 1.4); just [center, center]; z_priority 5 |

### menu_difficulty_analyzer.qb


#### `difficulty_analyzer_show`

| Call | Values |
| --- | --- |
| element | Type containerelement; id diff_analyzer_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; parent diff_analyzer_container; pos (0, 0); dims (1280, 720); just [left, top]; rgba [0, 0, 0, 255] |
| text | Type textblockelement; id diff_analyzer_loading_text; Text "NUMBER CRUNCHING..."; pos (230, 320); scale 1.5; just [left, top]; rgba [200, 50, 50, 255]; text_params (= { parent = diff_analyzer_container just = [top, left] z = 9999 }) |

#### `diff_analyzer_show_diff`

| Call | Values |
| --- | --- |
| text | Text ( difficulty_list_props . <difficulty> . Text ); pos (220, 120); <text_params> |
| text | Text <score_text>; pos (240, 160); rgba [255, 255, 255, 255]; <text_params> |

#### `diff_analyzer_show_all_diffs`

| Call | Values |
| --- | --- |
| text | Text ( difficulty_list_props . ( difficulty_list [array_index (= 0)] ) . Text ); pos (220, 160); <text_params> |
| text | Text <score_text>; pos (240, 200); rgba [255, 255, 255, 255]; <text_params> |
| text | Text "BPM"; pos (220, 70); <text_params> |
| text | Text <bpm_text>; pos (240, 100); rgba [255, 255, 255, 255]; <text_params> |

#### `calc_difficulty_from_all_song_sections`

| Call | Values |
| --- | --- |
| text | parent diff_analyzer_container; Text <diff_score_text>; pos (350, -170); scale 0.5; rgba rgba (= [200, 50, 50, 255]); z 9999 |

### menu_encore_confirmation.qb


#### `create_encore_confirmation_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (640, 480); scrollid ec_scroll; vmenuid ec_vmenu; spacing -45 |
| element | Type containerelement; id ec_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; id encore_gradient; parent ec_container; texture gradient_128; pos (0, 0); dims (1280, 720); just [left, top]; rgba [0, 0, 0, 180]; z_priority -1 |
| text | parent ec_container; font fontgrid_title_gh3; Text bossText (= "PLAY AN ENCORE WITH JOE PERRY!"); pos (640, 165); scale 1; just [center, center]; rgba [130, 170, 200, 255]; z 100 |
| text | id <encore_id>; parent ec_container; font fontgrid_title_gh3 noshadow; Text ( <char_array> [i (= 0)] ); pos <pos>; scale 2.25; just [center, center]; rgba [130, 170, 200, 255]; z 100 |
| SetScreenElementProps | id <id>; pos pos (= ( (660, 165) - ( ( ( <str_len> - 1 ) * <width> ) * (0.5, 0) ) )) |
| sprite | id ec_flash; parent ec_container; dims (128, 128); just [center, center]; alpha 0; tex Encore_Flash |
| sprite | id <arm_id>; parent ec_container; pos (270, 300); dims (180, 340); z ( menu_z (= 100) + 10 + ( arm_z (= [1, 3, 5, 7, 8, 6, 4, 2]) [arm_index (= 0)] ) ); tex <arm_tex> |
| text | id ec_scoretext; parent ec_container; font text_a6; Text <scoretext>; pos (20000, 20000); scale 10; just [right, center]; rgba [223, 223, 223, 255]; z 120 |
| sprite | id <starchecksum>; parent ec_container; pos (20000, 20000); scale 10; just [center, center]; rgba [223, 223, 223, 255]; z 120; rot_angle <rot>; tex Encore_Star_Outline; relative_scale |
| sprite | id <starchecksum>; parent ec_container; pos (20000, 20000); scale 10; just [center, center]; rgba [110, 30, 20, 255]; z 121; rot_angle <rot>; tex Encore_Star_Outline; relative_scale |
| text | id ec_moneytext; parent ec_container; font text_a6; Text <moneytext>; pos (20000, 20000); scale 10; just [left, center]; rgba [223, 223, 223, 255]; z 120 |
| SetScreenElementProps | id ec_scoretext; pos (520, 220); alpha 0 |
| DoScreenElementMorph | id ec_scoretext; scale 0.8; alpha 1; time 0.5 |
| SetScreenElementProps | id ec_moneytext; pos (760, 220); alpha 0 |
| DoScreenElementMorph | id ec_moneytext; scale 0.8; alpha 1; time 0.5 |
| SetScreenElementProps | id <starchecksum>; pos (560, 220) |
| DoScreenElementMorph | id <starchecksum>; scale 0.125; time 0.25; relative_scale |
| SetScreenElementProps | id <starchecksum>; pos (560, 220) |
| DoScreenElementMorph | id <starchecksum>; scale 0.1; time 0.25; relative_scale |
| text | id ec_moneytext; parent ec_container; font text_a6; Text <moneytext>; pos (20000, 20000); scale 200; just [center, center]; rgba [223, 223, 223, 255]; z 120; noshadow |
| SetScreenElementProps | id ec_moneytext; pos (640, 220); alpha 0 |
| DoScreenElementMorph | id ec_moneytext; scale 1; alpha 1; time 0.5 |
| sprite | id ec_crowd_1; parent ec_container; pos (-2000, -2000); scale 2; just [center, center]; z 150; tex Encore_Balloon |
| sprite | id ec_crowd_2; parent ec_container; pos (-2000, -2000); scale 2; just [center, center]; z 150; tex Encore_Balloon |
| sprite | id ec_crowd_3; parent ec_container; pos (-2000, -2000); scale 2; just [center, center]; z 150; tex Encore_Balloon |
| sprite | id ec_crowd_4; parent ec_container; pos (-2000, -2000); scale 2; just [center, center]; z 150; tex Encore_Balloon |
| text | id ec_crowd_text_1; parent ec_crowd_1; Text "yay!"; pos (60, 35); scale 0.8; just [center, center]; rgba [0, 0, 0, 255]; z 151; noshadow |
| text | id ec_crowd_text_2; parent ec_crowd_2; Text "yay!"; pos (60, 35); scale 0.8; just [center, center]; rgba [0, 0, 0, 255]; z 151; noshadow |
| text | id ec_crowd_text_3; parent ec_crowd_3; Text "yay!"; pos (60, 35); scale 0.8; just [center, center]; rgba [0, 0, 0, 255]; z 151; noshadow |
| text | id ec_crowd_text_4; parent ec_crowd_4; Text "yay!"; pos (60, 35); scale 0.8; just [center, center]; rgba [0, 0, 0, 255]; z 151; noshadow |
| sprite | id options_bg_1; parent ec_container; pos (640, 550); dims (384, 192); just [center, center]; z 150; tex Encore_Menu_BG |
| element | Type containerelement; parent ec_vmenu; dims (0, 100) |
| element | Type TextElement; id ec_play_encore; parent <id>; font fontgrid_title_gh3; Text "PLAY ENCORE"; scale (0.9, 1); just [center, center]; rgba [135, 170, 200, 255]; z_priority 151 |
| SetScreenElementProps | id <id>; exclusive_device 0 |
| element | Type containerelement; parent ec_vmenu; dims (0, 100) |
| element | Type TextElement; id ec_leave_encore; parent <id>; font fontgrid_title_gh3; Text "LEAVE"; scale (0.9, 1); just [center, center]; rgba [135, 170, 200, 255]; z_priority 151 |
| SetScreenElementProps | id <id>; exclusive_device 0 |
| SetScreenElementProps | id options_bg_1; dims ( largest_width (= <width>) * (1, 0) + (150, 0) + (0, 192) ) |
| sprite | id ec_hi_left; parent ec_container; rgba [110, 30, 20, 255]; z 151; tex Encore_Menu_Bookend |
| sprite | id ec_hi_right; parent ec_container; rgba [110, 30, 20, 255]; z 151; tex Encore_Menu_Bookend |

#### `create_aerosmith_confirmation_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (640, 480); scrollid ec_scroll; vmenuid ec_vmenu; spacing -45 |
| element | Type containerelement; id ec_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; id encore_gradient; parent ec_container; texture gradient_128; pos (0, 0); dims (1280, 720); just [left, top]; rgba [0, 0, 0, 180]; z_priority -1 |
| text | id <encore_id>; parent ec_container; font fontgrid_title_gh3 noshadow; Text ( <char_array> [i (= 0)] ); pos <pos>; scale 2.25; just [center, center]; rgba [130, 170, 200, 255]; z 100 |
| SetScreenElementProps | id <id>; pos pos (= ( (660, 165) - ( ( ( <str_len> - 1 ) * <width> ) * (0.5, 0) ) )) |
| sprite | id ec_flash; parent ec_container; dims (128, 128); just [center, center]; alpha 0; tex Encore_Flash |
| sprite | id <arm_id>; parent ec_container; pos (270, 300); dims (180, 340); z ( menu_z (= 100) + 10 + ( arm_z (= [1, 3, 5, 7, 8, 6, 4, 2]) [arm_index (= 0)] ) ); tex <arm_tex> |
| text | id ec_scoretext; parent ec_container; font text_a6; Text <scoretext>; pos (20000, 20000); scale 10; just [right, center]; rgba [223, 223, 223, 255]; z 120 |
| sprite | id <starchecksum>; parent ec_container; pos (20000, 20000); scale 10; just [center, center]; rgba [223, 223, 223, 255]; z 120; rot_angle <rot>; tex Encore_Star_Outline; relative_scale |
| sprite | id <starchecksum>; parent ec_container; pos (20000, 20000); scale 10; just [center, center]; rgba [110, 30, 20, 255]; z 121; rot_angle <rot>; tex Encore_Star_Outline; relative_scale |
| text | id ec_moneytext; parent ec_container; font text_a6; Text <moneytext>; pos (20000, 20000); scale 10; just [left, center]; rgba [223, 223, 223, 255]; z 120 |
| SetScreenElementProps | id ec_scoretext; pos (520, 220); alpha 0 |
| DoScreenElementMorph | id ec_scoretext; scale 0.8; alpha 1; time 0.5 |
| SetScreenElementProps | id ec_moneytext; pos (760, 220); alpha 0 |
| DoScreenElementMorph | id ec_moneytext; scale 0.8; alpha 1; time 0.5 |
| SetScreenElementProps | id <starchecksum>; pos (560, 220) |
| DoScreenElementMorph | id <starchecksum>; scale 0.125; time 0.25; relative_scale |
| SetScreenElementProps | id <starchecksum>; pos (560, 220) |
| DoScreenElementMorph | id <starchecksum>; scale 0.1; time 0.25; relative_scale |
| text | id ec_moneytext; parent ec_container; font text_a6; Text <moneytext>; pos (20000, 20000); scale 200; just [center, center]; rgba [223, 223, 223, 255]; z 120; noshadow |
| SetScreenElementProps | id ec_moneytext; pos (640, 220); alpha 0 |
| DoScreenElementMorph | id ec_moneytext; scale 1; alpha 1; time 0.5 |
| sprite | id ec_crowd_1; parent ec_container; pos (-2000, -2000); scale 2; just [center, center]; z 150; tex Encore_Balloon |
| sprite | id ec_crowd_2; parent ec_container; pos (-2000, -2000); scale 2; just [center, center]; z 150; tex Encore_Balloon |
| sprite | id ec_crowd_3; parent ec_container; pos (-2000, -2000); scale 2; just [center, center]; z 150; tex Encore_Balloon |
| sprite | id ec_crowd_4; parent ec_container; pos (-2000, -2000); scale 2; just [center, center]; z 150; tex Encore_Balloon |
| text | id ec_crowd_text_1; parent ec_crowd_1; Text "yay!"; pos (60, 35); scale 0.8; just [center, center]; rgba [0, 0, 0, 255]; z 151; noshadow |
| text | id ec_crowd_text_2; parent ec_crowd_2; Text "yay!"; pos (60, 35); scale 0.8; just [center, center]; rgba [0, 0, 0, 255]; z 151; noshadow |
| text | id ec_crowd_text_3; parent ec_crowd_3; Text "yay!"; pos (60, 35); scale 0.8; just [center, center]; rgba [0, 0, 0, 255]; z 151; noshadow |
| text | id ec_crowd_text_4; parent ec_crowd_4; Text "yay!"; pos (60, 35); scale 0.8; just [center, center]; rgba [0, 0, 0, 255]; z 151; noshadow |
| sprite | id options_bg_1; parent ec_container; pos (640, 550); dims (384, 192); just [center, center]; z 150; tex Encore_Menu_BG |
| element | Type containerelement; parent ec_vmenu; dims (0, 100) |
| element | Type TextElement; id ec_play_encore; parent <id>; font fontgrid_title_gh3; Text "BRING ON AEROSMITH"; scale (0.9, 1); just [center, center]; rgba [135, 170, 200, 255]; z_priority 151 |
| SetScreenElementProps | id <id>; exclusive_device 0 |
| element | Type containerelement; parent ec_vmenu; dims (0, 100) |
| element | Type TextElement; id ec_leave_encore; parent <id>; font fontgrid_title_gh3; Text "LEAVE"; scale (0.9, 1); just [center, center]; rgba [135, 170, 200, 255]; z_priority 151 |
| SetScreenElementProps | id <id>; exclusive_device 0 |
| SetScreenElementProps | id options_bg_1; dims ( largest_width (= <width>) * (1, 0) + (150, 0) + (0, 192) ) |
| sprite | id ec_hi_left; parent ec_container; rgba [110, 30, 20, 255]; z 151; tex Encore_Menu_Bookend |
| sprite | id ec_hi_right; parent ec_container; rgba [110, 30, 20, 255]; z 151; tex Encore_Menu_Bookend |

#### `ec_yes_highlight_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ec_hi_left; pos ( (630, 500) - ( <width> * (0.5, 0) ) ); just [right, top]; flip_v |
| SetScreenElementProps | id ec_hi_right; pos ( (650, 500) + ( <width> * (0.5, 0) ) ); just [left, top] |

#### `ec_no_highlight_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ec_hi_left; pos ( (630, 560) - ( <width> * (0.5, 0) ) ); just [right, top]; flip_v |
| SetScreenElementProps | id ec_hi_right; pos ( (650, 560) + ( <width> * (0.5, 0) ) ); just [left, top] |

#### `encore_crowd_shout`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <balloon_id>; pos ( balloon_array (= g_ec_balloons_pos_right (= [(960, 340), (790, 400), (690, 360), (915, 440)])) [rand (= random:((1, 1, 1, 1), (12, 18, 24, 30)) 0 jump:25 1 jump:15 2 jump:5 3)] ) |
| SetScreenElementProps | id <balloon_text>; Text ( shout_text (= [) [<rand_text>] ); scale 1 |
| DoScreenElementMorph | id <balloon_id>; alpha 1; time 0.125 |
| DoScreenElementMorph | id <balloon_id>; alpha 0; time 0.5 |

#### `ec_raise_fists`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <arm_id>; pos up_pos (= ( <pos> - (0, 50) )); time <wait_time>; motion ease_in |
| DoScreenElementMorph | id <arm_id>; pos ( <pos> ); time ( <wait_time> * 2 ); motion ease_out |
| SetScreenElementProps | id <arm_id>; texture <arm_tex> |

#### `ec_raise_headline`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <text_id>; pos ( <pos> - (0, 22) ); time <wait_time> |
| DoScreenElementMorph | id <text_id>; pos <pos>; time ( <wait_time> * 2 ) |

#### `ec_flashes`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ec_flash; pos pos (= ( <x_pos> * (1, 0) + <y_pos> * (0, 1) )); dims dims (= ( <rand_dim> * (1, 0) + <rand_dim> * (0, 1) )); alpha 1; rot_angle <rand_rot> |
| DoMorph | id ec_flash; dims ( dims (= ( <rand_dim> * (1, 0) + <rand_dim> * (0, 1) )) * 0.5 ); alpha 0; time 0.2 |
| DoMorph | id ec_flash; dims dims (= ( <rand_dim> * (1, 0) + <rand_dim> * (0, 1) )) |

### menu_enter_band_name.qb


#### `create_enter_band_name_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |
| element | Type containerelement; id ebn_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; id ebn_menu_backdrop; parent ebn_container; texture Venue_BG; pos (640, 360); scale (1.25, 1.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 0; relative_scale |
| element | Type SpriteElement; id light_overlay; parent ebn_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 99 |
| element | Type SpriteElement; id ticket_image; parent ebn_container; texture band_name_ticket; pos (640, 360); scale (1.25, 1.4); just [center, center]; rgba [255, 255, 255, 255]; z_priority 1; relative_scale |
| element | Type SpriteElement; id random_image; parent ebn_container; texture band_name_graphic03; pos (1150, 345); scale (2.05, 2.05); rgba [255, 255, 255, 200]; z_priority 2; relative_scale |
| SetScreenElementProps | id random_image; texture band_name_graphic01 |
| SetScreenElementProps | id random_image; texture band_name_graphic02 |
| SetScreenElementProps | id random_image; texture band_name_graphic03 |
| element | Type TextElement; id ebn_header_text; parent ebn_container; font text_a3; Text "ENTER BAND NAME:"; pos (725, 170); scale 1; just [center, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); rot_angle -2 |
| element | Type TextElement; id top_title_text; parent ebn_container; font text_a3; Text "AEROSMITH LEGENDS TOUR"; pos (720, 115); scale 1.2; just [center, top]; rgba [212, 228, 236, 255]; rot_angle -2; shadow_offs (2, 2); shadow_rgba [142, 134, 160, 255]; shadow |
| element | Type TextElement; id ebn_date_text; parent ebn_container; font text_a3; Text <date_text>; pos (740, 560); scale 0.85; just [center, top]; rgba black (= [70, 10, 10, 255]); rot_angle -2 |
| element | Type containerelement; id band_name_text_container; parent ebn_container; rot_angle -2 |
| element | Type TextElement; id band_name_text; parent band_name_text_container; font text_a3; pos (685, 290); scale 2; just [center, center]; rgba nameColor (= [95, 112, 147, 255]); font_spacing 2 |
| element | Type TextElement; id band_name_entry_char; parent band_name_text_container; font text_a3; Text "A"; scale 2; just [center, center]; rgba activeColor (= g_menu_colors.pink (= [170, 80, 115, 255])) |
| RunScriptOnScreenElement | id <id> character_blinker |
| element | Type SpriteElement; id ebn_marker; parent band_name_text_container; texture band_name_underline; just [center, center]; rgba activeColor (= g_menu_colors.pink (= [170, 80, 115, 255])); alpha 0.6; exclusive_device 0 |

#### `character_blinker`

| Call | Values |
| --- | --- |
| DoMorph | alpha 0.2; time 0.05; motion ease_in |
| DoMorph | alpha 0.5; time 0.05; motion ease_out |
| DoMorph | alpha 0.2; time 0.05; motion ease_in |
| DoMorph | alpha 0.6; time 0.2; motion ease_out |

#### `blinker`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; alpha 0; time <time> |
| DoScreenElementMorph | id <id>; alpha 1 |

#### `band_advance_pointer`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id band_name_text; pos ( ( enter_band_name_small_vals . text_pos ) + ( char_width (= ( <width> / 2 )) * (1, 0) ) ) |

#### `ebn_take_away_blinker`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id band_name_entry_char hide |
| SetScreenElementProps | id ebn_marker hide |

#### `ebn_put_back_blinker`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id band_name_entry_char Unhide |
| SetScreenElementProps | id ebn_marker Unhide |

#### `menu_ebn_refresh_band_name`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id band_name_text; pos ( vals_struct (= ( enter_band_name_small_vals )) . text_pos ); scale ( vals_struct (= ( enter_band_name_small_vals )) . text_scale ); time <time>; motion ease_out |
| DoScreenElementMorph | id band_name_entry_char; scale ( vals_struct (= ( enter_band_name_small_vals )) . text_scale ); time <time>; motion ease_out |
| SetScreenElementProps | id band_name_text; Text ( <band_name_text_string> ) |
| DoScreenElementMorph | id band_name_text; pos ( vals_struct (= ( enter_band_name_small_vals )) . text_pos ); scale ( vals_struct (= ( enter_band_name_small_vals )) . text_scale ); time 0.5; motion ease_out |
| DoScreenElementMorph | id band_name_entry_char; scale ( vals_struct (= ( enter_band_name_small_vals )) . text_scale ); time 0.5; motion ease_out |
| SetScreenElementProps | id band_name_entry_char hide |
| SetScreenElementProps | id ebn_marker hide |
| DoScreenElementMorph | id ebn_menu_backdrop; pos ( vals_struct (= ( enter_band_name_small_vals )) . background_pos ); scale ( vals_struct (= ( enter_band_name_small_vals )) . background_scale ); time 0.5; motion ease_out; relative_scale |
| DoScreenElementMorph | id ticket_image; pos ( vals_struct (= ( enter_band_name_small_vals )) . background_pos ); scale ( vals_struct (= ( enter_band_name_small_vals )) . background_scale ); time 0.5; motion ease_out; relative_scale |
| DoScreenElementMorph | id ebn_header_text; pos ( vals_struct (= ( enter_band_name_small_vals )) . header_pos ); scale ( vals_struct (= ( enter_band_name_small_vals )) . header_scale ); time 0.5; motion ease_out |
| DoScreenElementMorph | id top_title_text; pos ( vals_struct (= ( enter_band_name_small_vals )) . top_title_pos ); scale ( vals_struct (= ( enter_band_name_small_vals )) . top_title_scale ); time 0.5; motion ease_out |
| DoScreenElementMorph | id ebn_date_text; pos ( vals_struct (= ( enter_band_name_small_vals )) . date_pos ); scale ( vals_struct (= ( enter_band_name_small_vals )) . date_scale ); time 0.5; motion ease_out |
| DoScreenElementMorph | id random_image; pos ( ( vals_struct (= ( enter_band_name_small_vals )) . right_side_img_pos ) ); scale ( vals_struct (= ( enter_band_name_small_vals )) . right_side_img_scale ); time 0.5; motion ease_out; relative_scale |

#### `menu_ebn_update_marker`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id band_name_entry_char; Text <new_band_flashing_char> |
| SetScreenElementProps | id band_name_entry_char; Text new_band_flashing_char (= A); pos new_pos (= ( <screenelementpos> + (1, 0) * 0.5 * <width> + (1, 0) * new_width (= <width>) * 0.5 )) Unhide |
| SetScreenElementProps | id ebn_marker; pos ( new_pos (= ( <screenelementpos> + (1, 0) * 0.5 * <width> + (1, 0) * new_width (= <width>) * 0.5 )) + ( new_height (= <height>) * 0.4 * (0, 1) ) ); dims ( (1, 0) * new_width (= <width>) + (0, 1) * <height> ); Unhide |

### menu_fail_song.qb


#### `create_fail_song_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (640, 401); scrollid fail_song_scrolling_menu; vmenuid fail_song_vmenu_id; use_backdrop 0; spacing -58 |
| SetScreenElementProps | id fail_song_vmenu_id; internal_just [center, center] |
| element | Type containerelement; id fail_song_static_text_container; parent root_window; pos (0, 0); internal_just [center, center]; z_priority 2 |
| sprite | parent fail_song_static_text_container; pos (416, 100); dims (224, 224); z 100; tex Dialog_Title_BG flip_v |
| sprite | parent fail_song_static_text_container; pos (640, 100); dims (224, 224); z 100; tex Dialog_Title_BG |
| element | Type TextElement; parent fail_song_static_text_container; font menu_font (= fontgrid_title_gh3); Text Title (= "SONG FAILED"); pos { song_failed_off (= (640, 217)) relative }; scale (1.2, 1.2); just [center, center]; rgba [223, 223, 223, 255]; z_priority 100.1; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type hmenu; id final_blow_stacker; parent fail_song_static_text_container; pos (840, 400); scale <completion_text_scale>; just [right, center]; internal_just [right, center] |
| element | Type TextElement; parent final_blow_stacker; font menu_font (= fontgrid_title_gh3); Text "FINAL BLOW:"; scale 0.7; just [center, center]; rgba [223, 223, 223, 255]; z_priority 100.1; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type containerelement; parent final_blow_stacker; dims (64, 64) |
| element | Type SpriteElement; parent id (= <id>); texture final_blow_attack_icon (= ( battlemode_powerups [final_blow_powerup (= ( player2_status . final_blow_powerup ))] . card_texture )); pos (10, -5); dims (64, 64); just [left, top]; rgba [255, 255, 255, 255]; z_priority 100.1 |
| element | Type hmenu; id fail_completion_stacker; parent fail_song_static_text_container; pos (640, 368); scale <completion_text_scale>; just completion_text_just (= [center, center]); internal_just [center, center] |
| element | Text lost_text (= "JOE PERRY "); scale 2; rgba [223, 223, 223, 255]; completion_text_params (= { Type = TextElement font = menu_font (= fontgrid_title_gh3) parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . pink ) shadow shadow_offs = (3, 3) shadow_rgba = [0, 0, 0, 255] z_priority = ( z (= 100) + 0.1 ) }) |
| element | Text "WINS"; scale 2; rgba [223, 223, 223, 255]; completion_text_params (= { Type = TextElement font = menu_font (= fontgrid_title_gh3) parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . pink ) shadow shadow_offs = (3, 3) shadow_rgba = [0, 0, 0, 255] z_priority = ( z (= 100) + 0.1 ) }) |
| element | Text " "; scale 1; completion_text_params (= { Type = TextElement font = menu_font (= fontgrid_title_gh3) parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . pink ) shadow shadow_offs = (3, 3) shadow_rgba = [0, 0, 0, 255] z_priority = ( z (= 100) + 0.1 ) }) |
| element | Text "ON"; scale 1; completion_text_params (= { Type = TextElement font = menu_font (= fontgrid_title_gh3) parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . pink ) shadow shadow_offs = (3, 3) shadow_rgba = [0, 0, 0, 255] z_priority = ( z (= 100) + 0.1 ) }) |
| element | Text " "; scale 1; completion_text_params (= { Type = TextElement font = menu_font (= fontgrid_title_gh3) parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . pink ) shadow shadow_offs = (3, 3) shadow_rgba = [0, 0, 0, 255] z_priority = ( z (= 100) + 0.1 ) }) |
| element | Text <difficulty_text>; scale 1; completion_text_params (= { Type = TextElement font = menu_font (= fontgrid_title_gh3) parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . pink ) shadow shadow_offs = (3, 3) shadow_rgba = [0, 0, 0, 255] z_priority = ( z (= 100) + 0.1 ) }) |
| sprite | id hi_right; parent fail_song_static_text_container; pos (770, 533) just [left, top]; scale (1, 1); rgba g_menu_colors.pink (= [170, 80, 115, 255]); z 100.3; tex Dialog_Highlight |
| sprite | id hi_left; parent fail_song_static_text_container; pos (500, 533); scale (1, 1); just [right, top]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z 100.3; tex Dialog_Highlight flip_v |
| element | Type containerelement; parent fail_song_vmenu_id; dims (100, 100); z_priority 100.1 |
| element | Type TextElement; id song_failed_retry; parent id (= fail_completion_stacker); font menu_font (= fontgrid_title_gh3); Text "RETRY SONG"; scale (0.9, 0.85); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id id (= fail_completion_stacker); scale (0.9, 0.85); exclusive_device 0 |
| element | Type containerelement; parent fail_song_vmenu_id; dims (100, 100); z_priority 100.1 |
| element | Type TextElement; id song_failed_practice; parent id (= fail_completion_stacker); font menu_font (= fontgrid_title_gh3); Text "PRACTICE"; scale (0.9, 0.85); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id id (= fail_completion_stacker); scale (0.9, 0.85); exclusive_device 0 |
| sprite | parent fail_song_static_text_container; pos (460, 412); dims (360, 122); z 100; tex Dialog_BG |
| sprite | parent fail_song_static_text_container; pos (460, 534); dims (360, 122); z 100; tex Dialog_BG flip_h |
| element | Type containerelement; parent fail_song_vmenu_id; dims (100, 100); z_priority 100.1 |
| element | Type TextElement; id song_failed_tutorial; parent id (= fail_completion_stacker); font menu_font (= fontgrid_title_gh3); Text "TUTORIAL"; scale (0.9, 0.85); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id id (= fail_completion_stacker); scale (0.9, 0.85); exclusive_device 0 |
| sprite | parent fail_song_static_text_container; pos (460, 427); dims (360, 122); z 100; tex Dialog_BG |
| sprite | parent fail_song_static_text_container; pos (460, 549); dims (360, 122); z 100; tex Dialog_BG flip_h |
| sprite | parent fail_song_static_text_container; pos (460, 430); dims (360, 100); z 100; tex Dialog_BG |
| sprite | parent fail_song_static_text_container; pos (460, 530); dims (360, 100); z 100; tex Dialog_BG flip_h |
| element | Type containerelement; parent fail_song_vmenu_id; dims (100, 100); z_priority 100.1 |
| element | Type TextElement; id song_failed_new_song; parent id (= fail_completion_stacker); font menu_font (= fontgrid_title_gh3); Text "NEW SONG"; scale (0.9, 0.85); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id id (= fail_completion_stacker); scale (0.9, 0.85); exclusive_device 0 |
| element | Type containerelement; parent fail_song_vmenu_id; dims (100, 100); z_priority 100.1 |
| element | Type TextElement; id song_failed_new_quit; parent id (= fail_completion_stacker); font menu_font (= fontgrid_title_gh3); Text "QUIT"; scale (0.9, 0.85); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id id (= fail_completion_stacker); scale (0.9, 0.85); exclusive_device 0 |

#### `retry_highlight_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos ( (635, 475) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 475) + <width> * (0.5, 0) ) |
| SetScreenElementProps | id hi_left; pos ( (635, 471) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 471) + <width> * (0.5, 0) ) |
| SetScreenElementProps | id hi_left; pos ( (635, 455) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 455) + <width> * (0.5, 0) ) |

#### `practice_highlight_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos ( (635, 495) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 495) + <width> * (0.5, 0) ) |
| SetScreenElementProps | id hi_left; pos ( (635, 515) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 515) + <width> * (0.5, 0) ) |
| SetScreenElementProps | id hi_left; pos ( (635, 495) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 495) + <width> * (0.5, 0) ) |

#### `newsong_highlight_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos ( (635, 515) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 515) + <width> * (0.5, 0) ) |
| SetScreenElementProps | id hi_left; pos ( (635, 555) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 555) + <width> * (0.5, 0) ) |
| SetScreenElementProps | id hi_left; pos ( (635, 535) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 535) + <width> * (0.5, 0) ) |

#### `quit_highlight_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos ( (635, 555) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 555) + <width> * (0.5, 0) ) |
| SetScreenElementProps | id hi_left; pos ( (635, 596) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 596) + <width> * (0.5, 0) ) |
| SetScreenElementProps | id hi_left; pos ( (635, 575) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 575) + <width> * (0.5, 0) ) |

#### `fill_song_title_and_completion_details`

| Call | Values |
| --- | --- |
| element | Type TextElement; id fail_song_song_name; parent <parent>; font <menu_font>; Text <uppercasestring>; pos <song_name_pos>; scale <song_title_scale> shadow; just [center, center]; rgba [223, 223, 223, 255]; z_priority ( <z> + 0.1 ); shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255] |
| element | Type hmenu; id fail_completion_stacker; parent <parent>; pos <completion_text_pos>; scale 0.5; just [center, center]; internal_just [center, center] |
| element | Text "COMPLETED"; scale 1; completion_text_params (= { Type = TextElement font = <menu_font> parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . light_brown ) shadow shadow_offs = (5, 5) shadow_rgba = [0, 0, 0, 255] z_priority = ( <z> + 0.1 ) }) |
| element | Text " "; scale 1; completion_text_params (= { Type = TextElement font = <menu_font> parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . light_brown ) shadow shadow_offs = (5, 5) shadow_rgba = [0, 0, 0, 255] z_priority = ( <z> + 0.1 ) }) |
| element | Text <completion_text>; scale 2; completion_text_params (= { Type = TextElement font = <menu_font> parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . light_brown ) shadow shadow_offs = (5, 5) shadow_rgba = [0, 0, 0, 255] z_priority = ( <z> + 0.1 ) }) |
| element | Text "% "; scale 1; completion_text_params (= { Type = TextElement font = <menu_font> parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . light_brown ) shadow shadow_offs = (5, 5) shadow_rgba = [0, 0, 0, 255] z_priority = ( <z> + 0.1 ) }) |
| element | Text "ON"; scale 1; completion_text_params (= { Type = TextElement font = <menu_font> parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . light_brown ) shadow shadow_offs = (5, 5) shadow_rgba = [0, 0, 0, 255] z_priority = ( <z> + 0.1 ) }) |
| element | Text " "; scale 1; completion_text_params (= { Type = TextElement font = <menu_font> parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . light_brown ) shadow shadow_offs = (5, 5) shadow_rgba = [0, 0, 0, 255] z_priority = ( <z> + 0.1 ) }) |
| element | Text <difficulty_text>; scale 2; completion_text_params (= { Type = TextElement font = <menu_font> parent = fail_completion_stacker just = [center, center] rgba = ( ( g_menu_colors ) . light_brown ) shadow shadow_offs = (5, 5) shadow_rgba = [0, 0, 0, 255] z_priority = ( <z> + 0.1 ) }) |

### menu_guitar_battle_help.qb


#### `create_battle_helper_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id battle_explanation_container; parent root_window |
| element | Type SpriteElement; id battle_explanation_screen; parent battle_explanation_container; texture bg_texture (= battle_mode_BG); pos (640, 360); dims (1280, 720); just [center, center]; rgba [223, 223, 223, 255]; z_priority 0 |
| element | Type vmenu; id bullet_spacer; parent battle_explanation_container; pos (545, 205); just [left, top]; internal_just [left, top] |
| element | Type containerelement; parent bullet_spacer; dims (100, 100); just [left, top] |
| element | Type textblockelement; parent container_id (= <id>); font text_a4; Text ( boss_structure (= ( battle_explanation_text . <boss_song> )) . bullets [i (= 0)] . Text ); pos (0, 0); dims (480, 0); just [left, top]; internal_just [left, top]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); alpha 0; z_priority 50; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; local_id Text; line_spacing 0.9; internal_scale 0.625; allow_expansion; shadow |
| element | Type SpriteElement; parent container_id (= <id>); pos (12, 7); scale 0.5; just [right, top]; rgba [255, 255, 255, 255]; alpha 0; z_priority 40; local_id gem; material ( battle_explanation_bullet_materials [<mod>] ) |
| RunScriptOnScreenElement | idx 0; container_id container_id (= <id>) |
| element | Type SpriteElement; id who_wants_to_battle_image; parent battle_explanation_container; texture ( boss_structure (= ( battle_explanation_text . <boss_song> )) . image ); pos (640, 360); dims (1280, 720); just [center, center]; rgba [255, 255, 255, 255]; alpha 1; z_priority 5 |
| sprite | parent battle_explanation_container; pos (760, 145); dims (384, 96); just [center, bottom]; z 50; tex battle_help_flourish |
| DoMorph | id <arg> id; alpha 0.5 |
| sprite | parent battle_explanation_container; pos (760, 125); dims (384, 96); just [center, top]; z 50; tex battle_help_flourish; flip_h |
| DoMorph | id <arg> id; alpha 0.5 |
| element | Type TextElement; id who_wants_to_battle_text; parent battle_explanation_container; font text_a10; Text ( boss_structure (= ( battle_explanation_text . <boss_song> )) . Title ); pos (760, 100); scale 1; just [center, top]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z_priority 51; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; font_spacing 5; exclusive_device 0; shadow |
| element | Type TextElement; parent bullet_spacer; font text_a4; Text ( boss_structure (= ( battle_explanation_text . <boss_song> )) . prompt ); pos (575, 580); scale 0.7; just [left, top]; rgba g_menu_colors.black (= [0, 0, 0, 255]); alpha 0; z_priority 50; shadow_offs (2, 2); shadow_rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); shadow |
| RunScriptOnScreenElement | id <id> wait_and_show_ready |

#### `battle_fly_in_anim`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> gem_id; pos ( gem_final_pos (= <pos>) + (-600, 0) ); alpha 1 |
| DoMorph | id <arg> gem_id; pos gem_final_pos (= <pos>); time 0.35000002; motion ease_in |
| DoMorph | id <arg> text_id; rgba [255, 255, 255, 255]; alpha 1; time 0.2; motion ease_in |
| DoMorph | id <arg> text_id; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); time 0.1; motion ease_out |

#### `wait_and_show_ready`

| Call | Values |
| --- | --- |
| DoMorph | alpha 0 |
| DoMorph | rgba [255, 255, 255, 255]; alpha 1; time 0.2; motion ease_in |
| DoMorph | rgba g_menu_colors.black (= [0, 0, 0, 255]); time 0.1; motion ease_in |
| DoMorph | rgba [255, 255, 255, 255]; alpha 1; time 0.2; motion ease_in |
| DoMorph | rgba g_menu_colors.black (= [0, 0, 0, 255]); time 0.1; motion ease_in |

### menu_guitar_select.qb


#### `create_select_guitar_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid scrolling_select_guitar_p1; vmenuid vmenu_select_guitar_p1; use_backdrop 0; no_focus 1 |
| menu | menu_pos (120, 190); scrollid scrolling_select_guitar_p1; vmenuid vmenu_select_guitar_p1; use_backdrop 0; exclusive_device 1; no_focus 1 |
| menu | menu_pos (700, 120); scrollid scrolling_select_guitar_p2; vmenuid vmenu_select_guitar_p2; use_backdrop 0; exclusive_device 1; no_focus 1 |
| element | Type containerelement; id select_guitar_container; parent root_window; pos (392, 6) |
| element | Type SpriteElement; id gs_frame_header_01; parent select_guitar_container; texture window_header_01; pos (0, 115); just [center, bottom]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 1 |
| element | Type SpriteElement; parent select_guitar_container; texture store_frame_bottom_bg; pos (0, 510); dims (242, 128); just [center, top]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 4 |
| text | parent select_guitar_container; font fontgrid_title_gh3; Text gs_select_text (= SELECT GUITAR); pos ( gs_element_offsets [0] ); scale (0.6, 0.55); just [center, center]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z 1 |
| sprite | id gs_brand_background; parent select_guitar_container; pos ( gs_element_offsets [2] ); dims (266, 128); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z 1; tex Char_Select_Frame_BG |
| element | Type TextElement; parent select_guitar_container; font fontgrid_title_gh3; Text <instrument_brand>; pos ( ( gs_element_offsets [2] ) + (0, 8) ); scale 1; just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z 2; shadow_offs (2, 2); shadow_rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); shadow |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| element | Type textblockelement; parent select_guitar_container; font text_a4; Text <instrument_name2>; pos ( gs_element_offsets [3] ); dims (440, 300); scale (0.55, 0.55); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 2; line_spacing 0.9 |
| text | id gs_guitar_logo_ID_p1; parent select_guitar_container; font fontgrid_title_gh3; Text <instrument_logo>; pos ( gs_element_offsets [5] ); scale 0.8; just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z 5 |
| element | Type windowelement; id gs_instrument_info_scroll_window; parent select_guitar_container; pos ( gs_element_offsets [4] ); dims (388, 245) |
| element | Type containerelement; id select_guitar_container; parent root_window; pos (460, 500) |
| text | id gs_select_guitar_text_p1; parent select_guitar_container; font fontgrid_title_gh3; Text gs_select_text (= SELECT GUITAR); pos (0, -30); scale (0.5, 0.43); just [center, center]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 1 |
| sprite | id gs_brand_background_p1; parent select_guitar_container; pos (0, 30); dims (266, 128); just [center, center]; rgba g_menu_colors.light_brown (= [240, 225, 200, 255]); z 1; tex Char_Select_Frame_BG |
| text | parent select_guitar_container; font text_a4; Text <instrument_brand>; pos (0, 10); scale 1; just [center, center]; rgba g_menu_colors.fill_rgba (= [50, 25, 40, 230]); z 2; noshadow |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| text | id gs_guitar_logo_ID_p1; parent select_guitar_container; font text_a4; Text <instrument_logo>; pos (0, 40); scale 0.6; just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z 2; noshadow |
| text | parent select_guitar_container; font text_a4; Text <instrument_name2>; pos (2, 93); scale (1, 0.5); just [center, center]; rgba g_menu_colors.light_brown (= [240, 225, 200, 255]); z 2; noshadow |
| element | Type containerelement; id select_guitar_container_p2; parent root_window; pos (810, 500) |
| text | id gs_select_guitar_text_p2; parent select_guitar_container_p2; font fontgrid_title_gh3; Text gs_select_text (= SELECT GUITAR); pos (0, -30); scale (0.5, 0.43); just [center, center]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 1 |
| sprite | id gs_brand_background_p2; parent select_guitar_container_p2; pos (0, 30); dims (266, 128); just [center, center]; rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]); z 1; tex Char_Select_Frame_BG |
| text | parent select_guitar_container_p2; font text_a4; Text <instrument_brand>; pos (0, 10); scale 1; just [center, center]; rgba g_menu_colors.fill_rgba (= [50, 25, 40, 230]); z 2; noshadow |
| SetScreenElementProps | id <gs_guitar_brand_ID_p2>; scale 1 |
| text | id gs_guitar_logo_ID_p2; parent select_guitar_container_p2; font text_a4; Text <instrument_logo>; pos (0, 40); scale 0.6; just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z 2; noshadow |
| text | parent select_guitar_container_p2; font text_a4; Text <instrument_name2>; pos (2, 93); scale (1, 0.5); just [center, center]; rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]); z 2; noshadow |

#### `gs_scroll_up_or_down`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id gs_guitar_brand_ID_p1 (= null); Text <instrument_brand> |
| SetScreenElementProps | id gs_guitar_finish_ID_p1 (= null); Text <instrument_name2> |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| SetScreenElementProps | id <gs_guitar_finish_ID_p1>; scale 1 |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| SetScreenElementProps | id <gs_guitar_finish_ID_p1>; scale (1, 0.5) |
| SetScreenElementProps | id gs_guitar_logo_ID_p1; Text <instrument_logo> |
| SetScreenElementProps | id gs_guitar_brand_ID_p2 (= null); Text <instrument_brand> |
| SetScreenElementProps | id gs_guitar_finish_ID_p2 (= null); Text <instrument_name2> |
| SetScreenElementProps | id <gs_guitar_brand_ID_p2>; scale 1 |
| SetScreenElementProps | id <gs_guitar_finish_ID_p2>; scale (1, 0.5) |
| SetScreenElementProps | id gs_guitar_logo_ID_p2; Text <instrument_logo> |

#### `select_guitar_menu_lose_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]) |

#### `select_guitar_change_blurb_text`

| Call | Values |
| --- | --- |
| element | Type windowelement; id gs_instrument_info_scroll_window; parent select_guitar_container; pos ( gs_element_offsets [4] ); dims (388, 250) |

#### `select_guitar_scroll_instrument_info`

| Call | Values |
| --- | --- |
| element | Type textblockelement; parent <parent>; font text_a4; Text gs_instrument_blurb_text (= DEFAULT INSTRUMENT BLURB); pos (0, 0); dims ( <x_dims> * (1, 0) ); scale (0.58, 0.6); just [left, top]; internal_just [center, center]; rgba ( ( g_menu_colors ) . <color> ); z_priority <z>; line_spacing 1.125; allow_expansion |
| DoMorph | id <arg> text_id; pos (0, 0); alpha 0 |
| DoMorph | id <arg> text_id; alpha 1; time 1.5 |
| DoMorph | id <arg> text_id; pos ( diff (= ( <height> - parent_height (= <height>) + 0.1 + pixels_per_line (= ( <height> / line_nums (= ( <array_size> + 0.01 )) )) )) * (0, -1) ); time ( rate (= 1) * lines_to_scroll (= ( diff (= ( <height> - parent_height (= <height>) + 0.1 + pixels_per_line (= ( <height> / line_nums (= ( <array_size> + 0.01 )) )) )) / pixels_per_line (= ( <height> / line_nums (= ( <array_size> + 0.01 )) )) )) ) |
| DoMorph | id <arg> text_id; alpha 0; time 1.5 |

#### `select_guitar_create_finish_menu`

| Call | Values |
| --- | --- |
| menu | internal_just [center, top]; menu_pos (388, 270); scrollid scrolling_guitar_finish_menu_p1; vmenuid vmenu_guitar_finish_menu_p1; use_backdrop 0; exclusive_device 1 |
| menu | dims (200, 200); menu_pos (296, 330); scrollid scrolling_guitar_finish_menu_p1; vmenuid vmenu_guitar_finish_menu_p1; use_backdrop 0; text_left |
| menu | internal_just [center, top]; menu_pos (786, 490); scrollid scrolling_guitar_finish_menu_p2; vmenuid vmenu_guitar_finish_menu_p2; use_backdrop 0; exclusive_device 1 |
| element | Type containerelement; id select_finish_container; parent root_window; pos (296, 330); internal_just [center, top] |
| SetScreenElementProps | id gs_brand_background; texture Char_Select_Frame_BG2; rgba [210, 120, 155, 255] |
| SetScreenElementProps | id gs_guitar_brand_ID_p1 (= null); shadow_rgba g_menu_colors.frame_rgba (= [255, 153, 205, 255]) |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| element | Type SpriteElement; id gs_triangle_top; parent select_finish_container; texture guitar_select_triangle; pos (94, -8); scale 0.5; just [center, center]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); alpha 0.3; z_priority 4 |
| element | Type SpriteElement; id gs_triangle_bottom; parent select_finish_container; texture guitar_select_triangle; pos (94, 192); scale 0.5; just [center, center]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); alpha 0.3; z_priority 4; flip_h |
| sprite | id gs_bookend1_ID; parent select_finish_container; pos (-52, 0); dims (24, 32); just [left, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 4; tex character_hub_hilite_bookend; flip_v |
| sprite | id gs_bookend2_ID; parent select_finish_container; pos (248, 0); dims (24, 32); just [right, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 4; tex character_hub_hilite_bookend |
| sprite | id gs_whiteTexHighlight_ID; parent select_finish_container; pos (-37, 8); dims (264, 32); just [left, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 2; tex hilite_bar_01 |
| SetScreenElementProps | id gs_triangle_top hide preserve_flip |
| SetScreenElementProps | id gs_triangle_bottom hide preserve_flip |
| element | Type TextElement; id <gs_finish_menu_item_id>; parent vparent (= vmenu_guitar_finish_menu_p2); font text_a4; Text <instrument_finish>; scale (0.7, 0.7); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id gs_select_guitar_text_p1; Text 'SELECT FINISH' |
| SetScreenElementProps | id gs_brand_background_p1; pos (0, 58) |
| SetScreenElementProps | id gs_guitar_logo_ID_p1 hide |
| SetScreenElementProps | id gs_guitar_brand_ID_p1 (= null); Text <instrument_brand>; pos (0, -13); scale (0.75, 0.5); rgba g_menu_colors.light_brown (= [240, 225, 200, 255]) |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| SetScreenElementProps | id gs_guitar_finish_ID_p1 (= null); Text <instrument_finish>; pos (0, 48); scale (1, 0.8); rgba g_menu_colors.fill_rgba (= [50, 25, 40, 230]) |
| element | Type TextElement; parent vparent (= vmenu_guitar_finish_menu_p2); font text_a4; Text <instrument_finish>; scale (0.7, 0.7); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); exclusive_device exclusive_dev (= player2_device (= 1)) hide |
| SetScreenElementProps | id gs_select_guitar_text_p2; Text 'SELECT FINISH' |
| SetScreenElementProps | id gs_brand_background_p2; pos (0, 58) |
| SetScreenElementProps | id gs_guitar_logo_ID_p2 hide |
| SetScreenElementProps | id gs_guitar_brand_ID_p2 (= null); Text <instrument_brand>; pos (0, -13); scale (0.75, 0.5); rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]) |
| SetScreenElementProps | id <gs_guitar_brand_ID_p2>; scale 1 |
| SetScreenElementProps | id gs_guitar_finish_ID_p2 (= null); Text <instrument_finish>; pos (0, 48); scale (1, 0.8); rgba g_menu_colors.fill_rgba (= [50, 25, 40, 230]) |
| element | Type TextElement; parent vparent (= vmenu_guitar_finish_menu_p2); font text_a4; Text <instrument_finish>; scale (0.7, 0.7); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); exclusive_device exclusive_dev (= player2_device (= 1)) hide |

#### `select_guitar_go_back_from_finish_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id gs_brand_background; texture Char_Select_Frame_BG; dims (266, 128); rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]) |
| SetScreenElementProps | id gs_guitar_brand_ID_p1 (= null); shadow_rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]) |
| SetScreenElementProps | id gs_guitar_brand_ID_p1 (= null); Text <instrument_brand> |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| SetScreenElementProps | id gs_guitar_finish_ID_p1 (= null); Text <instrument_name2> |
| SetScreenElementProps | id gs_guitar_logo_ID_p1; Text <instrument_logo> |
| SetScreenElementProps | id gs_select_guitar_text_p1; Text <gs_select_text> |
| SetScreenElementProps | id gs_brand_background_p1; pos (0, 30) |
| SetScreenElementProps | id gs_guitar_brand_ID_p1 (= null); Text <instrument_brand>; pos (0, 10); scale 1; rgba g_menu_colors.fill_rgba (= [50, 25, 40, 230]) |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| SetScreenElementProps | id gs_guitar_finish_ID_p1 (= null); Text <instrument_name2>; pos (2, 93); scale (0.75, 0.5); rgba g_menu_colors.light_brown (= [240, 225, 200, 255]) |
| SetScreenElementProps | id <gs_guitar_finish_ID_p1>; scale 1 |
| SetScreenElementProps | id gs_guitar_logo_ID_p1; Text <instrument_logo> |
| SetScreenElementProps | id gs_guitar_logo_ID_p1 Unhide |
| SetScreenElementProps | id gs_select_guitar_text_p2; Text <gs_select_text> |
| SetScreenElementProps | id gs_brand_background_p2; pos (0, 30) |
| SetScreenElementProps | id gs_guitar_brand_ID_p2 (= null); Text <instrument_brand>; pos (0, 10); scale 1; rgba g_menu_colors.fill_rgba (= [50, 25, 40, 230]) |
| SetScreenElementProps | id <gs_guitar_brand_ID_p2>; scale 1 |
| SetScreenElementProps | id gs_guitar_finish_ID_p2 (= null); Text <instrument_name2>; pos (2, 93); scale (0.75, 0.5); rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]) |
| SetScreenElementProps | id <gs_guitar_finish_ID_p2>; scale 1 |
| SetScreenElementProps | id gs_guitar_logo_ID_p2; Text <instrument_logo> |
| SetScreenElementProps | id gs_guitar_logo_ID_p2 Unhide |

#### `select_guitar_finish_highlight`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id gs_guitar_brand_ID_p1 (= null); Text <instrument_brand> |
| SetScreenElementProps | id gs_guitar_finish_ID_p1 (= null); Text <instrument_name2> |
| SetScreenElementProps | id gs_guitar_logo_ID_p1; Text <instrument_logo> |
| SetScreenElementProps | id gs_triangle_bottom; alpha 1; preserve_flip |
| SetScreenElementProps | id gs_triangle_bottom; alpha 0.3; preserve_flip |
| SetScreenElementProps | id gs_triangle_top; alpha 1; preserve_flip |
| SetScreenElementProps | id gs_triangle_top; alpha 0.3; preserve_flip |
| SetScreenElementProps | id gs_bookend1_ID; pos l_pos (= ( (-61, 7) + offset (= ( ( gs_highlight_index ) * (0, 34) )) )) preserve_flip |
| SetScreenElementProps | id gs_bookend2_ID; pos (250, 7) |
| SetScreenElementProps | id gs_whiteTexHighlight_ID; pos (-37, 8) |
| SetScreenElementProps | id gs_guitar_finish_ID_p1 (= null); Text <instrument_finish> |
| SetScreenElementProps | id gs_guitar_brand_ID_p1 (= null); Text <instrument_brand> |
| SetScreenElementProps | id <gs_guitar_brand_ID_p1>; scale 1 |
| SetScreenElementProps | id gs_guitar_finish_ID_p2 (= null); Text <instrument_finish> |
| SetScreenElementProps | id gs_guitar_brand_ID_p2 (= null); Text <instrument_brand> |
| SetScreenElementProps | id <gs_guitar_brand_ID_p2>; scale 1 |

#### `fit_finish_text`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <gs_guitar_finish_ID_p1>; scale (1, 0.8) |
| SetScreenElementProps | id <gs_guitar_finish_ID_p2>; scale (1, 0.8) |

### menu_main.qb


#### `create_main_menu_backdrop`

| Call | Values |
| --- | --- |
| backdrop | texture GH3_Main_Menu_BG |
| element | Type containerelement; id main_menu_text_container; parent root_window; pos (874, 360); just [left, top]; z_priority 3 |
| element | Type containerelement; id main_menu_bg_container; parent root_window; pos (0, 0); z_priority 3 |
| element | Type SpriteElement; id main_menu_godrays1; parent main_menu_bg_container; texture main_menu_bg2; pos (400, 330); dims (1280, 1280); just [center, center]; alpha 0; z_priority 1; blend add |
| RunScriptOnScreenElement | id <id>; time 30 |
| element | Type SpriteElement; id main_menu_godrays2; parent main_menu_bg_container; texture main_menu_bg2; pos (400, 330); dims (1280, 1280); just [center, center]; alpha 0; z_priority 1; blend add flip_v |
| RunScriptOnScreenElement | id <id>; time 60 |
| element | Type SpriteElement; parent main_menu_bg_container; texture main_menu_illustrations; pos (55, 0); dims (720, 720); just [left, top]; alpha 0.9; z_priority 2 |
| element | Type SpriteElement; parent main_menu_bg_container; texture main_menu_logo; pos (870, 65); scale 1; just [center, top]; z_priority 2 |

#### `create_main_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (874, 360); focus_color dk_violet_red; unfocus_color md_violet_grey; scrollid main_menu_scrolling_menu; vmenuid vmenu_main_menu; use_backdrop 0 |
| element | Type containerelement; id main_menu_career; parent vmenu_main_menu |
| element | id main_menu_career_text; parent main_menu_career; Text "CAREER"; text_params (= { Type = TextElement font = text_a5 scale = ( ( text_x_scale (= 0.8) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( ( g_menu_colors ) . md_violet_grey ) shadow shadow_offs = (3, 3) shadow_rgba = ( ( g_menu_colors ) . Block ) z_priority = 60 }) |
| element | Type containerelement; id main_menu_career_HL; parent main_menu_career; pos (0, -8); alpha 0 |
| element | Type SpriteElement; id main_menu_career_HLBar; parent main_menu_career_HL; texture hilite_bar_01; dims (240, 45); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_career_BEL; parent main_menu_career_HL; texture character_hub_hilite_bookend; pos BEL_pos (= ( ( ( ( HLBar_dims (= (240, 45)) . (-1, 0) ) / 2 ) * (1, 0) ) + (-16, 0) )) flip_v; dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_career_BER; parent main_menu_career_HL; texture character_hub_hilite_bookend; pos (136, 0); dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| DoScreenElementMorph | id main_menu_career_HL; scale (1, 0.01); relative_scale |
| element | Type containerelement; id main_menu_quickplay; parent vmenu_main_menu |
| element | id main_menu_quickplay_text; parent main_menu_quickplay; Text "QUICKPLAY"; pos (0, 45); text_params (= { Type = TextElement font = text_a5 scale = ( ( text_x_scale (= 0.8) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( ( g_menu_colors ) . md_violet_grey ) shadow shadow_offs = (3, 3) shadow_rgba = ( ( g_menu_colors ) . Block ) z_priority = 60 }) |
| element | Type containerelement; id main_menu_quickplay_HL; parent main_menu_career; pos (0, 37); alpha 0 |
| element | Type SpriteElement; id main_menu_quickplay_HLBar; parent main_menu_quickplay_HL; texture hilite_bar_01; dims (240, 45); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_quickplay_BEL; parent main_menu_quickplay_HL; texture character_hub_hilite_bookend; pos BEL_pos (= ( ( ( ( HLBar_dims (= (240, 45)) . (-1, 0) ) / 2 ) * (1, 0) ) + (-16, 0) )) flip_v; dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_quickplay_BER; parent main_menu_quickplay_HL; texture character_hub_hilite_bookend; pos (136, 0); dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| DoScreenElementMorph | id main_menu_quickplay_HL; scale (1, 0.01); relative_scale |
| element | Type containerelement; id main_menu_multiplayer; parent vmenu_main_menu |
| element | id main_menu_multiplayer_text; parent main_menu_multiplayer; Text "MULTIPLAYER"; pos (0, 90); text_params (= { Type = TextElement font = text_a5 scale = ( ( text_x_scale (= 0.8) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( ( g_menu_colors ) . md_violet_grey ) shadow shadow_offs = (3, 3) shadow_rgba = ( ( g_menu_colors ) . Block ) z_priority = 60 }) |
| element | Type containerelement; id main_menu_multiplayer_HL; parent main_menu_career; pos (0, 82); alpha 0 |
| element | Type SpriteElement; id main_menu_multiplayer_HLBar; parent main_menu_multiplayer_HL; texture hilite_bar_01; dims (240, 45); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_multiplayer_BEL; parent main_menu_multiplayer_HL; texture character_hub_hilite_bookend; pos BEL_pos (= ( ( ( ( HLBar_dims (= (240, 45)) . (-1, 0) ) / 2 ) * (1, 0) ) + (-16, 0) )) flip_v; dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_multiplayer_BER; parent main_menu_multiplayer_HL; texture character_hub_hilite_bookend; pos (136, 0); dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| DoScreenElementMorph | id main_menu_multiplayer_HL; scale (1, 0.01); relative_scale |
| element | Type containerelement; id main_menu_training; parent vmenu_main_menu |
| element | id main_menu_training_text; parent main_menu_training; Text "TRAINING"; pos (0, 135); text_params (= { Type = TextElement font = text_a5 scale = ( ( text_x_scale (= 0.8) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( ( g_menu_colors ) . md_violet_grey ) shadow shadow_offs = (3, 3) shadow_rgba = ( ( g_menu_colors ) . Block ) z_priority = 60 }) |
| element | Type containerelement; id main_menu_training_HL; parent main_menu_career; pos (0, 127); alpha 0 |
| element | Type SpriteElement; id main_menu_training_HLBar; parent main_menu_training_HL; texture hilite_bar_01; dims (240, 45); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_training_BEL; parent main_menu_training_HL; texture character_hub_hilite_bookend; pos BEL_pos (= ( ( ( ( HLBar_dims (= (240, 45)) . (-1, 0) ) / 2 ) * (1, 0) ) + (-16, 0) )) flip_v; dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_training_BER; parent main_menu_training_HL; texture character_hub_hilite_bookend; pos (136, 0); dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| DoScreenElementMorph | id main_menu_training_HL; scale (1, 0.01); relative_scale |
| element | Type containerelement; id main_menu_leaderboards; parent vmenu_main_menu |
| element | id main_menu_leaderboards_text; parent main_menu_leaderboards; Text "Xbox LIVE"; pos (0, 180); text_params (= { Type = TextElement font = text_a5 scale = ( ( text_x_scale (= 0.8) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( ( g_menu_colors ) . md_violet_grey ) shadow shadow_offs = (3, 3) shadow_rgba = ( ( g_menu_colors ) . Block ) z_priority = 60 }) |
| element | id main_menu_leaderboards_text; parent main_menu_leaderboards; Text "ONLINE"; pos (0, 180); text_params (= { Type = TextElement font = text_a5 scale = ( ( text_x_scale (= 0.8) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( ( g_menu_colors ) . md_violet_grey ) shadow shadow_offs = (3, 3) shadow_rgba = ( ( g_menu_colors ) . Block ) z_priority = 60 }) |
| element | Type containerelement; id main_menu_leaderboards_HL; parent main_menu_career; pos (0, 172); alpha 0 |
| element | Type SpriteElement; id main_menu_leaderboards_HLBar; parent main_menu_leaderboards_HL; texture hilite_bar_01; dims (240, 45); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_leaderboards_BEL; parent main_menu_leaderboards_HL; texture character_hub_hilite_bookend; pos BEL_pos (= ( ( ( ( HLBar_dims (= (240, 45)) . (-1, 0) ) / 2 ) * (1, 0) ) + (-16, 0) )) flip_v; dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_leaderboards_BER; parent main_menu_leaderboards_HL; texture character_hub_hilite_bookend; pos (136, 0); dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| DoScreenElementMorph | id main_menu_leaderboards_HL; scale (1, 0.01); relative_scale |
| element | Type containerelement; id main_menu_options; parent vmenu_main_menu |
| element | id main_menu_options_text; parent main_menu_options; Text "OPTIONS"; pos (0, 225); text_params (= { Type = TextElement font = text_a5 scale = ( ( text_x_scale (= 0.8) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( ( g_menu_colors ) . md_violet_grey ) shadow shadow_offs = (3, 3) shadow_rgba = ( ( g_menu_colors ) . Block ) z_priority = 60 }) |
| element | Type containerelement; id main_menu_options_HL; parent main_menu_career; pos (0, 217); alpha 0 |
| element | Type SpriteElement; id main_menu_options_HLBar; parent main_menu_options_HL; texture hilite_bar_01; dims (240, 45); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_options_BEL; parent main_menu_options_HL; texture character_hub_hilite_bookend; pos BEL_pos (= ( ( ( ( HLBar_dims (= (240, 45)) . (-1, 0) ) / 2 ) * (1, 0) ) + (-16, 0) )) flip_v; dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| element | Type SpriteElement; id main_menu_options_BER; parent main_menu_options_HL; texture character_hub_hilite_bookend; pos (136, 0); dims (32, 46); rgba mm_hilite_color (= g_menu_colors.lt_plum (= [240, 200, 250, 255])); alpha 1 |
| DoScreenElementMorph | id main_menu_options_HL; scale (1, 0.01); relative_scale |
| element | Type containerelement; id main_menu_debug_menu; parent vmenu_main_menu |
| element | id main_menu_debug_menu_text; parent main_menu_debug_menu; Text "DEBUG MENU"; pos (0, 270); scale (0.5, 0.5); text_params (= { Type = TextElement font = text_a5 scale = ( ( text_x_scale (= 0.8) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( ( g_menu_colors ) . md_violet_grey ) shadow shadow_offs = (3, 3) shadow_rgba = ( ( g_menu_colors ) . Block ) z_priority = 60 }) |

#### `main_menu_highlight`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <text_id> no_shadow |
| DoScreenElementMorph | id <text_id>; rgba menu_focus_color (= [170, 80, 115, 255]); time 0 |
| DoScreenElementMorph | id <hl_id>; scale (1, 1); alpha 0.6; time 0 |
| RunScriptOnScreenElement | id <hl_id> |

#### `main_menu_unhighlight`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <text_id> shadow; shadow_offs (3, 3); shadow_rgba g_menu_colors.black (= [0, 0, 0, 255]) |
| DoScreenElementMorph | id <text_id>; rgba menu_unfocus_color (= [135, 100, 60, 255]); time 0.15 |
| DoScreenElementMorph | id <hl_id>; scale 1; alpha 0.2 |
| DoScreenElementMorph | id <hl_id>; scale 0.9; alpha 0; time 0.6; motion ease_out |

#### `wiggle_hilite`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; pos { (0, 2) relative } |
| DoMorph | id <arg> id; pos { (0, -3) relative } |
| DoMorph | id <arg> id; pos { (0, 1) relative } |

#### `glow_new_downloads_text`

| Call | Values |
| --- | --- |
| DoMorph | id new_downloads_text_glow; alpha 0; time <time> |
| DoMorph | id new_downloads_text_glow; alpha 1; time <time> |

#### `glow_menu_element`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; alpha 1; time <tween>; motion smooth |
| DoMorph | id <arg> id; alpha 0; time <tween>; motion smooth |

#### `rotate_menu_element`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; alpha 0; rot_angle 0 |
| DoMorph | id <arg> id; alpha random:((1, 1), (4, 10)) 0.25 jump:5 0.5; rot_angle 90; time rot_interval (= ( <time> / 4 )) |
| DoMorph | id <arg> id; alpha random:((1, 1), (4, 10)) 1 jump:5 0; rot_angle 180; time rot_interval (= ( <time> / 4 )) |
| DoMorph | id <arg> id; alpha random:((1, 1), (4, 10)) 0.25 jump:5 0.5; rot_angle 270; time rot_interval (= ( <time> / 4 )) |
| DoMorph | id <arg> id; alpha 0; rot_angle 359; time rot_interval (= ( <time> / 4 )) |
| DoMorph | id <arg> id; alpha 0; rot_angle 0 |
| DoMorph | id <arg> id; alpha random:((1, 1), (4, 10)) 0.25 jump:5 0.5; rot_angle -90; time rot_interval (= ( <time> / 4 )) |
| DoMorph | id <arg> id; alpha random:((1, 1), (4, 10)) 1 jump:5 0; rot_angle -180; time rot_interval (= ( <time> / 4 )) |
| DoMorph | id <arg> id; alpha random:((1, 1), (4, 10)) 0.25 jump:5 0.5; rot_angle -270; time rot_interval (= ( <time> / 4 )) |
| DoMorph | id <arg> id; alpha 0; rot_angle -359; time rot_interval (= ( <time> / 4 )) |

### menu_manage_band.qb


#### `create_manage_band_menu`

| Call | Values |
| --- | --- |
| menu | rot_angle -2; menu_pos (732, 322); scrollid mb_scroll; vmenuid mb_vmenu; use_backdrop 0; spacing 1 |
| backdrop | texture Venue_BG |
| element | Type containerelement; id mb_helper_container; parent root_window; pos (0, 0) |
| element | Type containerelement; id mb_menu_container; parent mb_vmenu; pos (0, 0); not_focusable |
| element | Type SpriteElement; id light_overlay; parent mb_helper_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 99 |
| element | Type SpriteElement; id ticket_image; parent mb_helper_container; texture band_name_ticket; pos (640, 360); dims (1280, 720); just [center, center]; rgba [255, 255, 255, 255]; z_priority 1 |
| element | Type SpriteElement; id mb_random_image; parent mb_helper_container; texture band_name_graphic03; pos (1150, 345); scale (2.05, 2.05); rgba [255, 255, 255, 255]; z_priority 2; relative_scale |
| SetScreenElementProps | id mb_random_image; texture band_name_graphic01 |
| SetScreenElementProps | id mb_random_image; texture band_name_graphic02 |
| SetScreenElementProps | id mb_random_image; texture band_name_graphic03 |
| element | Type SpriteElement; id ticket_overlay; parent mb_helper_container; texture band_name_ticket_bar_overlay; pos (734, 360); dims (684, 680); just [center, center]; rgba [255, 255, 255, 255]; z_priority 2 |
| element | Type TextElement; parent mb_helper_container; font text_a10_large; Text "MANAGE BAND"; pos (725, 190); scale 1.75; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); z_priority 3; rot_angle -2 |
| element | Type TextElement; parent mb_helper_container; font choose_band_menu_font (= text_a3); Text <the_bands_name>; pos (725, 300); scale (1.75, 1.25); rgba g_menu_colors.pink (= [170, 80, 115, 255]); z_priority 3; rot_angle -2 |
| element | Type SpriteElement; id mb_hlBarID; parent mb_helper_container; texture white; pos (408, 385); dims (650, 58); just [top, left]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); alpha 0.8; z_priority 3; rot_angle -2 |
| element | Type TextElement; id mb_rename_band_id; parent mb_menu_container; font choose_band_menu_font (= text_a3); Text "RENAME BAND"; just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| element | Type TextElement; parent mb_vmenu; font choose_band_menu_font (= text_a3); Text ""; scale 1.3; just [center, top] |
| element | Type TextElement; id mb_delete_band_id; parent mb_menu_container; font choose_band_menu_font (= text_a3); Text "DELETE BAND"; pos (0, 56); just [center, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]) |
| element | Type TextElement; parent mb_vmenu; font choose_band_menu_font (= text_a3); Text ""; just [center, top] |

#### `manage_band_highlighter`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; pos ( <pos> + (0, -8) ); rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]) |
| DoScreenElementMorph | id <id>; scale 1.3; time 0.2; motion ease_out |
| SetScreenElementProps | id <id>; pos ( <pos> + (0, 8) ); rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]) |
| DoScreenElementMorph | id <id>; scale 1; time 0.2; motion ease_out |

### menu_mp_select_mode.qb


#### `create_mp_select_mode_menu`

| Call | Values |
| --- | --- |
| menu | internal_just [center, center]; menu_pos (500, 462); focus_color pinkish_red; unfocus_color black; scrollid scrolling_mp_select_mode_menu; vmenuid vmenu_mp_select_mode_menu; exclusive_device exclusive_mp_controllers (= [0 , 0]); no_focus 1; padding_scale 0.9 |
| SetScreenElementProps | id vmenu_mp_select_mode_menu; rot_angle -3 |
| backdrop | texture Multiplayer_2p_BG |
| element | Type containerelement; id mpsm_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; id record; parent mpsm_container; texture Multiplayer_2p_LP; pos (850, 340); dims (540, 540); just [center, center]; z_priority 1.1 |
| element | Type SpriteElement; parent mpsm_container; texture Multiplayer_2p_Jacket_02; pos (600, 360); dims (600, 600); just [center, center]; z_priority 1.2; rot_angle -3 |
| element | Type SpriteElement; id blood_splat_01; parent mpsm_container; texture Multiplayer_2p_Hilite_01; pos (3040, 3060); dims (164, 164); just [0, 0.7]; rgba [20, 180, 20, 0]; z_priority 3 |
| element | Type SpriteElement; id blood_splat_02; parent mpsm_container; texture Multiplayer_2p_Hilite_02; pos (3040, 3060); dims (164, 164); just [0.25, 0.4]; rgba [20, 180, 20, 0]; z_priority 3 |
| element | Type TextElement; id multiplayer_text; parent mpsm_container; font menu_mp_select_mode_font (= text_a4); Text title_text (= "multiplayer"); pos (588, 105); scale (1.5, 1.3); rgba [220, 220, 220, 250]; rot_angle -3; font_spacing 2 |
| element | Type TextElement; parent mpsm_container; font menu_mp_select_mode_font (= text_a4); Text "CHOOSE MODE"; pos (623, 140); scale (0.8, 0.8); just [right, top]; rgba [100, 100, 100, 250]; rot_angle -3; font_spacing 2 |
| element | Type SpriteElement; parent mpsm_container; texture Multiplayer_2p_Flourish; pos ( mp_text_center (= ( <screenelementpos> + (0, 0.5) * <height> )) + left_flourish_offset (= ( (-0.5, 0) * <width> + (0, -5) )) ); dims (83.2, 41.6); just [right, center]; rgba [220, 220, 220, 250]; z_priority 4; rot_angle -3; flip_v |
| element | Type SpriteElement; parent mpsm_container; texture Multiplayer_2p_Flourish; pos ( mp_text_center (= ( <screenelementpos> + (0, 0.5) * <height> )) + right_flourish_offset (= ( (0.5, 0) * <width> + (0, -20) )) ); dims (83.2, 41.6); just [left, center]; rgba [220, 220, 220, 250]; z_priority 4; rot_angle -3 |
| element | id sm_faceofftext_id; Text "FACE-OFF"; text_params (= { Type = TextElement parent = vmenu_mp_select_mode_menu font = ( menu_mp_select_mode_font ) scale = scale (= 0.85) rgba = ( menu_unfocus_color ) rot_angle = 0 just = [center, center] }) |
| element | Text "PRO FACE-OFF"; text_params (= { Type = TextElement parent = vmenu_mp_select_mode_menu font = ( menu_mp_select_mode_font ) scale = scale (= 0.85) rgba = ( menu_unfocus_color ) rot_angle = 0 just = [center, center] }) |
| element | Text "BATTLE"; text_params (= { Type = TextElement parent = vmenu_mp_select_mode_menu font = ( menu_mp_select_mode_font ) scale = scale (= 0.85) rgba = ( menu_unfocus_color ) rot_angle = 0 just = [center, center] }) |
| element | Text "CO-OP"; text_params (= { Type = TextElement parent = vmenu_mp_select_mode_menu font = ( menu_mp_select_mode_font ) scale = scale (= 0.85) rgba = ( menu_unfocus_color ) rot_angle = 0 just = [center, center] }) |
| element | Text "CO-OP"; text_params (= { Type = TextElement parent = vmenu_mp_select_mode_menu font = ( menu_mp_select_mode_font ) scale = scale (= 0.85) rgba = ( menu_unfocus_color ) rot_angle = 0 just = [center, center] }) |

#### `menu_select_multiplayer_mode_record_rotate`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id record; rot_angle ( new_rot_angle (= ( new_rot_angle (= ( new_rot_angle (= ( <rot_angle> + ( record_angle_change ) )) - 360 )) + 360 )) ) |

#### `menu_select_multiplayer_mode_focus`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; pos ( <pos> + (0, -1.5) ) |
| DoMorph | id <arg> id; scale 1.05; time 0.25 |

#### `menu_select_multiplayer_mode_unfocus`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; pos ( <pos> + (0, 1.5) ) |
| DoMorph | id <arg> id; scale 0.85; time 0.25 |

#### `menu_select_multiplayer_mode_attach_random_blood_splat`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id blood_splat_01; rgba [0, 0, 0, 0] |
| SetScreenElementProps | id blood_splat_02; rgba [0, 0, 0, 0] |
| SetScreenElementProps | id <splat_id>; pos splat_placement (= ( <screenelementpos> + (0, -1) * 12 + (0, 1) * ( <bottom> * <height> ) + (1, 0) * ( <width> * <horiz_ratio> ) )); rgba [100, 100, 100, 100]; rot_angle <random_rot> |

### menu_newspaper.qb


#### `create_newspaper_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id practice_sectiontext; alpha 0 |
| menu | scrollid newspaper_scroll; vmenuid newspaper_vmenu; use_backdrop 0; exclusive_device 0 |
| element | Type containerelement; id newspaper_container; parent root_window; pos (0, 0) |
| backdrop | texture song_summary_bg_2p |
| backdrop | texture Song_Summary_BG_HELL_2P |
| text | parent newspaper_container; font text_a11; Text "EPIC BATTLE"; pos (256, 264); scale 0.75; just [left, top]; rgba winner_color (= g_ss_p1_orangeish (= [210, 165, 110, 255])); rot -7.5; noshadow |
| element | Type TextElement; id who_won; parent newspaper_container; font text_a11; Text <who_won_text>; pos (262, 302); scale 0.75; just [left, top]; rgba winner_color (= g_ss_p1_orangeish (= [210, 165, 110, 255])); rot_angle -7.5 |
| element | Type textblockelement; parent newspaper_container; font fontgrid_title_gh3; Text 'FINAL BLOW:'; pos (320, 415); dims (300, 300); scale 0.45000002; just [left, top]; rgba [223, 223, 223, 255]; rot_angle -7.5 |
| element | Type textblockelement; parent newspaper_container; font fontgrid_title_gh3; Text final_blow_attack_text (= <uppercasestring>); pos (345, 486); dims (600, 200); scale 0.4; just [left, top]; internal_just [left, top]; rgba [223, 223, 223, 255]; rot_angle -7.5 |
| element | Type SpriteElement; id <card_checksum>; parent newspaper_container; texture final_blow_attack_icon (= ( battlemode_powerups [select (= final_blow_powerup (= ( <player_status> . final_blow_powerup )))] . card_texture )); pos (286, 472); dims (42, 42); just [left, top]; rgba [255, 255, 255, 255]; rot_angle -7.5 |
| element | Type textblockelement; parent newspaper_container; font text_a11; Text who_won_text (= "It's a TIE!"); pos (270, 345); dims (250, 200); scale 0.7; just [left, bottom]; internal_just [left, bottom]; rgba winner_color (= g_ss_p1_orangeish (= [210, 165, 110, 255])); rot_angle -7.5; line_spacing 0.85 |
| element | Type SpriteElement; parent newspaper_container; texture ss_logo (= Song_Summary_Logo_METALWORLD); pos (158, 25); just [top, left] |
| element | Type SpriteElement; parent newspaper_container; texture ss_sidebar (= Song_Summary_Sidebar_METALWORLD); pos (862, 140); just [top, left] |
| element | Type textblockelement; id ss_song_title_text_block_id; parent newspaper_container; font text_a11; Text <uppercasestring>; pos (270, 352); dims (400, 134); scale (0.55, 0.55); just [left, top]; internal_just [left, top]; rgba g_ss_2p_song_title_whiteish (= [220, 220, 220, 255]); rot_angle -7.5; line_spacing 0.85; noshadow |
| element | Type textblockelement; id ss_artist_text_block_id; parent newspaper_container; font text_a4; Text band_name (= <uppercasestring>); pos (280, 416); dims (420, 134); scale (0.45000002, 0.45000002); just [left, top]; internal_just [left, top]; rgba band_name_color (= g_ss_p1_orangeish (= [210, 165, 110, 255])); rot_angle -7.5; line_spacing 0.85 |
| element | Type TextElement; parent newspaper_container; font text_a11; Text <p1_difficulty_text>; pos (298, 522); scale (0.5, 0.55); just [top, left]; rgba g_ss_p1_orangeish (= [210, 165, 110, 255]); rot_angle -7.5; noshadow |
| SetScreenElementProps | id <id>; font_spacing 2; space_spacing 2 |
| element | Type TextElement; parent newspaper_container; font text_a11; Text <p2_difficulty_text>; pos (302, 552); scale (0.5, 0.55); just [top, left]; rgba g_ss_p2_violetish (= [180, 155, 205, 255]); rot_angle -7.5; noshadow |
| SetScreenElementProps | id <id>; font_spacing 2; space_spacing 2 |
| sprite | id np_circle_1; parent newspaper_container; pos (729, 321); rgba g_ss_p1_orangeish (= [210, 165, 110, 255]); z 8; rot_angle 180; tex Song_Summary_Circle_2p |
| sprite | id np_circle_2; parent newspaper_container; pos (864, 260); rgba g_ss_p2_violetish (= [180, 155, 205, 255]); z 8; tex Song_Summary_Circle_2p |
| element | Type TextElement; parent newspaper_container; font text_a11; Text "1"; pos (691, 265); scale (0.9, 0.6); just [top, left]; rgba g_ss_2p_song_title_whiteish (= [220, 220, 220, 255]); z_priority 9 |
| element | Type TextElement; parent newspaper_container; font text_a11; Text "2"; pos (887, 265); scale (0.9, 0.6); just [top, left]; rgba g_ss_2p_song_title_whiteish (= [220, 220, 220, 255]); z_priority 9 |
| sprite | id np_left_wing; parent newspaper_container; pos (820, 260); z 7; tex Song_Summary_Wing_2p |
| sprite | id np_right_wing; parent newspaper_container; pos (908, 260); z 7; tex Song_Summary_Wing_2p_Flipped |
| sprite | parent newspaper_container; pos (714, 260); z 6; tex Song_Summary_Guitar_Winner_2p |
| sprite | parent newspaper_container; pos (820, 260); z 6; tex Song_Summary_Guitar_Loser_2p; flip_v |
| sprite | parent newspaper_container; pos (754, 260); z 6; tex Song_Summary_Guitar_Winner_2p; flip_v |
| sprite | parent newspaper_container; pos (712, 260); z 6; tex Song_Summary_Guitar_Loser_2p |
| sprite | id ss_p1_note_streak_fill; parent newspaper_container; pos (660, 304); rgba ss_notestreak_fill_color (= g_ss_metal_dk (= [44, 26, 14, 255])); tex Song_Summary_Notestreak_Fill |
| sprite | id ss_p2_note_streak_fill; parent newspaper_container; pos (925, 434); rgba ss_notestreak_fill_color (= g_ss_metal_dk (= [44, 26, 14, 255])); rot_angle 182; tex Song_Summary_Notestreak_Fill |
| text | id ss_p1_note_streak; parent newspaper_container; font text_a4; Text <p1_note_streak_text>; pos (693, 303); scale 1.5; rgba ss_notestreak_color (= g_ss_offwhite (= [230, 230, 230, 255])) noshadow; z 4 |
| text | id ss_p1_note_streak_text; parent newspaper_container; font text_a11; Text "note streak"; pos (720, 390); scale (0.55, 0.7); just [center, center]; rgba ss_notestreak_text_color (= g_ss_metal_lt (= [224, 185, 140, 255])) noshadow; z 4 |
| text | id ss_p2_note_streak; parent newspaper_container; font text_a4; Text <p2_note_streak_text>; pos (838, 303); scale 1.5; rgba ss_notestreak_color (= g_ss_offwhite (= [230, 230, 230, 255])) noshadow; z 4 |
| text | id ss_p2_note_streak_text; parent newspaper_container; font text_a11; Text "note streak"; pos (862, 390); scale (0.55, 0.7); just [center, center]; rgba ss_notestreak_text_color (= g_ss_metal_lt (= [224, 185, 140, 255])) noshadow; z 4 |
| sprite | id ss_p1_score_fill; parent newspaper_container; pos (656, 420); rgba ss_score_color (= g_ss_metal_md (= [172, 48, 53, 255])); tex Song_Summary_Score_BG_2p |
| sprite | id ss_p2_score_fill; parent newspaper_container; pos (918, 452); rgba ss_score_color (= g_ss_metal_md (= [172, 48, 53, 255])); rot_angle 181; tex Song_Summary_Score_BG_2p |
| sprite | id ss_p1_score_fill; parent newspaper_container; pos (656, 420); rgba g_ss_HELL_darker_reddish (= [130, 45, 35, 255]); tex Song_Summary_Score_BG_2p |
| sprite | id ss_p2_score_fill; parent newspaper_container; pos (918, 452); rgba g_ss_HELL_darker_reddish (= [130, 45, 35, 255]); rot_angle 181; tex Song_Summary_Score_BG_2p |
| text | id ss_p1_score_text; parent newspaper_container; font text_a11; Text "Score"; pos (678, 415); scale (0.7, 0.5); rgba g_ss_2p_song_title_whiteish noshadow; z 4; rot -2 |
| text | id ss_p2_score_text; parent newspaper_container; font text_a11; Text "Score"; pos (814, 415); scale (0.7, 0.5); rgba g_ss_2p_song_title_whiteish noshadow; z 4; rot -2 |
| text | id ss_p1_score; parent newspaper_container; font text_a4; Text p1_score_text (= "n/a"); pos (716, 460); scale (0.8, 1); just [center, center]; rgba ss_score_color (= g_ss_metal_md (= [172, 48, 53, 255])); z 3; noshadow |
| text | id ss_p2_score; parent newspaper_container; font text_a4; Text <p2_score_text>; pos (852, 460); scale (0.8, 1); just [center, center]; rgba ss_score_color (= g_ss_metal_md (= [172, 48, 53, 255])); z 3; noshadow |
| text | id ss_p1_percent_sign; parent newspaper_container; font text_a4; Text "%"; pos (728, 486); scale (0.7, 0.5); rgba ss_percent_color (= g_ss_metal_dk (= [44, 26, 14, 255])); z 4; rot 50; noshadow |
| text | id ss_p1_notes_hit; parent newspaper_container; font text_a4; Text <p1_notes_hit>; pos (670, 464); scale (0.7, 1.47); rgba ss_percent_color (= g_ss_metal_dk (= [44, 26, 14, 255])) noshadow; z 4 |
| text | id ss_p2_percent_sign; parent newspaper_container; font text_a4; Text "%"; pos (852, 486); scale (0.7, 0.5); rgba ss_percent_color (= g_ss_metal_dk (= [44, 26, 14, 255])); z 4; rot 50; noshadow |
| text | id ss_p2_notes_hit; parent newspaper_container; font text_a4; Text <p2_notes_hit>; pos (794, 464); scale (0.7, 1.47); rgba ss_percent_color (= g_ss_metal_dk (= [44, 26, 14, 255])) noshadow; z 4 |
| text | id ss_p1_notes_text; parent newspaper_container; font text_a3; Text "\u0NOTES"; pos (734, 492); scale (0.4, 0.7); rgba ss_percent_color (= g_ss_metal_dk (= [44, 26, 14, 255])) noshadow; z 4 |
| SetScreenElementProps | id <id>; font_spacing 4 |
| text | id ss_p1_hit_text; parent newspaper_container; font text_a3; Text "\u0HIT"; pos (735, 517); scale (0.4, 0.6); rgba ss_percent_color (= g_ss_metal_dk (= [44, 26, 14, 255])) noshadow; z 4 |
| SetScreenElementProps | id <id>; font_spacing 6 |
| text | id ss_p2_notes_text; parent newspaper_container; font text_a3; Text "\u0NOTES"; pos (858, 492); scale (0.4, 0.7); rgba ss_percent_color (= g_ss_metal_dk (= [44, 26, 14, 255])) noshadow; z 4 |
| SetScreenElementProps | id <id>; font_spacing 4 |
| text | id ss_p2_hit_text; parent newspaper_container; font text_a3; Text "\u0HIT"; pos (859, 517); scale (0.4, 0.6); rgba ss_percent_color (= g_ss_metal_dk (= [44, 26, 14, 255])) noshadow; z 4 |
| SetScreenElementProps | id <id>; font_spacing 6 |
| sprite | id np_icon_thumb; parent newspaper_container; pos (714, 590); dims (64, 64); just [center, center]; rgba g_ss_p1_orangeish (= [210, 165, 110, 255]); tex Song_Summary_Icon_Winner_2p |
| sprite | id np_icon_skull; parent newspaper_container; pos (809, 554); dims (64, 64); rgba g_ss_p2_violetish (= [180, 155, 205, 255]); tex Song_Summary_Icon_Loser_2p |
| sprite | id np_icon_thumb; parent newspaper_container; pos (848, 580); dims (64, 64); just [center, center]; rgba g_ss_p2_violetish (= [180, 155, 205, 255]); tex Song_Summary_Icon_Winner_2p; flip_v |
| sprite | id np_icon_skull; parent newspaper_container; pos (690, 554); dims (64, 64); rgba g_ss_p1_orangeish (= [210, 165, 110, 255]); tex Song_Summary_Icon_Loser_2p; flip_v |
| sprite | id <hilite_id>; parent newspaper_container; pos (848, 580); dims (220, 220); just 0; z 1; tex <hilite_tex> |
| sprite | parent newspaper_container; pos (225, 34); dims (640, 640); z -1; tex Mag_Photo |
| backdrop | texture Newspaper_BG |
| backdrop | texture Song_Summary_BG_HELL |
| element | Type SpriteElement; parent newspaper_container; texture ss_logo (= Song_Summary_Logo_METALWORLD); pos (158, 33); just [left, top]; z_priority -1 |
| element | Type SpriteElement; parent newspaper_container; texture ss_sidebar (= Song_Summary_Sidebar_METALWORLD); pos (863, 140); just [left, top] |
| element | Type textblockelement; id ss_song_title_text_block_id; parent newspaper_container; font text_a11; Text <song_title>; pos (262, 345); dims (285, 130); scale 0.75; just [left, bottom]; internal_just [left, bottom]; rgba g_ss_offwhite (= [230, 230, 230, 255]); rot_angle -7.5; line_spacing 0.85; internal_scale 0.75 |
| element | Type textblockelement; id ss_artist_text_block_id; parent newspaper_container; font text_a4; Text band_name (= <uppercasestring>); pos (262, 350); dims (420, 134); scale (0.5, 0.55); just [left, top]; internal_just [left, top]; rgba band_name_color (= g_ss_orangeish (= [200, 135, 55, 255])); rot_angle -7.5; line_spacing 0.85 |
| element | Type textblockelement; id ss_artist_text_block_id; parent newspaper_container; font text_a4; Text ""; pos (262, 350); dims (420, 134); scale (0.5, 0.55); just [left, top]; internal_just [left, top]; rgba band_name_color (= g_ss_orangeish (= [200, 135, 55, 255])); rot_angle -7.5; line_spacing 0.85 |
| sprite | parent newspaper_container; pos (267, 460); dims (336, 168); tex ss_percent_fill (= Song_Summary_Percent_Fill_METALWORLD) |
| text | parent newspaper_container; font text_a4; Text "%"; pos (364, 500); rgba ss_percent_color (= g_ss_metal_lt (= [224, 185, 140, 255])); z 4; rot -10; noshadow |
| text | parent newspaper_container; font text_a4; Text <p1_notes_hit>; pos (300, 503); scale (1.2, 1.6); rgba ss_percent_color (= g_ss_metal_lt (= [224, 185, 140, 255])); z 4; rot -10; noshadow |
| text | parent newspaper_container; font text_a3; Text "\u0NOTES HIT"; pos (403, 522); scale (0.44, 0.7); rgba np_notes_hit_color (= g_ss_HELL_lighter_reddish (= [220, 200, 190, 255])); z 4; rot -10; noshadow |
| SetScreenElementProps | id <id>; font_spacing 6; space_spacing 1 |
| SetScreenElementProps | id <id>; scale 1 |
| element | Type TextElement; parent newspaper_container; font text_a5; Text "CO-OP"; pos (800, 300); scale (1.2, 1.2); just [center, center]; rgba g_menu_colors.grey150 (= [150, 150, 150, 255]); z_priority 2; rot_angle -10 |
| sprite | parent newspaper_container; pos (674, 90); dims (268, 67); rgba ss_score_fill_L_color (= g_ss_metal_dk (= [44, 26, 14, 255])); tex Song_Summary_Score_Fill_L |
| sprite | parent newspaper_container; pos (684, 123); scale 0.65000004; rgba star_color (= ss_star_good_color (= g_ss_metal_lt (= [224, 185, 140, 255]))); z 4; rot_angle 0; tex Song_Summary_Score_Star |
| text | id np_score_text; parent newspaper_container; font text_a4; Text p1_score_text (= "n/a"); pos (926, 116); scale (0.9, 0.65000004); just [right, center]; rgba ss_score_color (= g_ss_metal_lt (= [224, 185, 140, 255])); z 3; noshadow |
| text | parent newspaper_container; font text_a11; Text <difficulty_text>; pos (946, 133); scale (0.7, 0.6); just [left, bottom]; rgba ss_score_text_color (= g_ss_metal_md (= [172, 48, 53, 255])) noshadow; z 4 |
| SetScreenElementProps | id <id>; font_spacing 3 |
| text | id np_score_text; parent newspaper_container; font text_a4; Text <notes_hit_out_of_total>; pos (911, 117); scale (0.9, 0.65000004); just [right, center]; rgba ss_score_color (= g_ss_metal_lt (= [224, 185, 140, 255])); z 3; rot -2; noshadow |
| SetScreenElementProps | id <id>; scale (0.9, 0.65000004) |
| text | parent newspaper_container; font text_a11; Text "NOTES"; pos (946, 98); scale (0.7, 0.6); rgba ss_score_text_color (= g_ss_metal_md (= [172, 48, 53, 255])) noshadow; z 4 |
| SetScreenElementProps | id <id>; scale (0.7, 0.6) |
| sprite | parent newspaper_container; pos (934, 83); dims (134, 67); rgba ss_score_fill_R_color (= g_grey (= [128, 128, 128, 255])); tex Song_Summary_Score_Fill_R |
| sprite | parent newspaper_container; pos (719, 359); rgba ss_notestreak_fill_color (= g_ss_metal_md (= [172, 48, 53, 255])); tex Song_Summary_Notestreak_Fill |
| text | parent newspaper_container; font text_a4; Text <p1_note_streak_text>; pos (752, 358); scale 1.5; rgba ss_notestreak_color (= g_ss_metal_lt (= [224, 185, 140, 255])) noshadow; z 4 |
| text | parent newspaper_container; font text_a11; Text "note streak"; pos (732, 425); scale (0.44, 0.55); rgba ss_notestreak_text_color (= g_ss_metal_dk (= [44, 26, 14, 255])) noshadow; z 4 |
| SetScreenElementProps | id <id>; scale 1; font_spacing 5; space_spacing 3 |
| sprite | parent newspaper_container; pos (225, 34); dims (640, 640); z -1; tex Mag_Photo |

#### `np_scroll_text_horizontal`

| Call | Values |
| --- | --- |
| element | Type containerelement; id np_scroll_text_container; parent <parent>; pos (0, 0) |
| text | id <nID>; parent np_scroll_text_container; font <font>; Text <band_name>; pos <pos>; scale 1; rgba <band_rgba> |
| text | id <nID>; parent np_scroll_text_container; font <font>; Text <song_name>; pos pos (= ( <pos> + (1, 0) * band_width (= <width>) )); scale 1; rgba <song_rgba> |
| text | id <nID>; parent np_scroll_text_container; font <font>; Text <band_name>; pos pos (= ( pos (= ( <pos> + (1, 0) * band_width (= <width>) )) + ( (1, 0) * song_width (= <width>) ) )); scale 1; rgba <band_rgba> |
| text | id <nID>; parent np_scroll_text_container; font <font>; Text <song_name>; pos pos (= ( pos (= ( pos (= ( <pos> + (1, 0) * band_width (= <width>) )) + ( (1, 0) * song_width (= <width>) ) )) + ( (1, 0) * band_width (= <width>) ) )); scale 1; rgba <song_rgba> |
| DoScreenElementMorph | id np_scroll_text_container; pos end_pos (= ( start_pos (= <pos>) - ( ( band_width (= <width>) + song_width (= <width>) ) * (1, 0) ) )); time <time> |
| SetScreenElementProps | id np_scroll_text_container; pos start_pos (= <pos>) |

#### `np_create_text`

| Call | Values |
| --- | --- |
| element | Type textblockelement; parent <parent>; font fontgrid_title_gh3; Text <Text>; pos <pos>; dims <dims>; scale <scale>; just <just>; internal_just <internal_just>; rgba <rgba>; z_priority 3; rot_angle <rot> |
| element | Type TextElement; parent <parent>; font fontgrid_title_gh3; Text <Text>; pos <pos>; scale <scale>; just <just>; internal_just <internal_just>; rgba <rgba>; z_priority 3; rot_angle <rot> |

#### `np_create_options_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id newspaper_scroll; pos <pos> |
| text | id np_option_0; parent newspaper_container; font <menu_font> noshadow; Text "CONTINUE"; pos ( ( g_np_option_props [4] . pos ) + menu_offset (= (0, 0)) ); scale (0.85, 0.7); rot ( g_np_option_props [4] . rot ) |
| text | id np_option_1; parent newspaper_container; font <menu_font> noshadow; Text "RESTART"; pos ( ( g_np_option_props [5] . pos ) + menu_offset (= (0, 0)) ); scale (0.8, 0.7); rot ( g_np_option_props [5] . rot ) |
| text | id np_option_2; parent newspaper_container; font <menu_font> noshadow; Text "CHANGE SPEED"; pos ( ( g_np_option_props [6] . pos ) + menu_offset (= (0, 0)) ); scale (0.8, 0.7); rot ( g_np_option_props [6] . rot ) |
| text | id np_option_3; parent newspaper_container; font <menu_font> noshadow; Text "CHANGE SECTION"; pos ( ( g_np_option_props [7] . pos ) + menu_offset (= (0, 0)) ); scale (0.8, 0.7); rot ( g_np_option_props [7] . rot ) |
| text | id np_option_4; parent newspaper_container; font <menu_font> noshadow; Text "QUIT"; pos ( ( g_np_option_props [8] . pos ) + menu_offset (= (0, 0)) ); scale (0.8, 0.7); rot ( g_np_option_props [8] . rot ) |
| text | id np_option_0; parent newspaper_container; font <menu_font> noshadow; Text "CONTINUE"; pos ( ( g_np_option_props [0] . pos ) + menu_offset (= (0, 0)) ); scale (0.85, 0.7); rot ( g_np_option_props [0] . rot ) |
| SetScreenElementProps | id <id>; font_spacing 2; space_spacing 4 |
| text | id np_option_1; parent newspaper_container; font <menu_font> noshadow; Text "RETRY SONG"; pos ( ( g_np_option_props [1] . pos ) + menu_offset (= (0, 0)) ); scale (0.8, 0.7); rot ( g_np_option_props [1] . rot ) |
| SetScreenElementProps | id <id>; font_spacing 2; space_spacing 4 |
| text | id np_option_2; parent newspaper_container; font <menu_font> noshadow; Text "MORE STATS"; pos ( ( g_np_option_props [2] . pos ) + menu_offset (= (0, 0)) ); scale (0.8, 0.7); rot ( g_np_option_props [2] . rot ) |
| SetScreenElementProps | id <id>; font_spacing 2; space_spacing 4 |
| text | id np_option_1; parent newspaper_container; font <menu_font> noshadow; Text "MORE STATS"; pos ( ( g_np_option_props [1] . pos ) + menu_offset (= (0, 0)) ); scale (0.8, 0.7); rot ( g_np_option_props [2] . rot ) |
| SetScreenElementProps | id <id>; font_spacing 2; space_spacing 4 |
| sprite | id ss_menu_hilite_id; parent newspaper_container; pos initial_hl_pos (= ( ( g_np_option_props [0] . pos ) + ( g_np_option_props [0] . offset ) + menu_offset (= (0, 0)) )); dims (320, 40); rgba ss_hilite_color (= g_ss_metal_dk (= [44, 26, 14, 255])); z 1; rot_angle ( ( g_np_option_props [g_np_options_index] . rot ) + 0.5 ); tex Song_Summary_Menu_Hilite |
| sprite | id ss_menu_icon_id; parent newspaper_container; pos ( initial_hl_pos (= ( ( g_np_option_props [0] . pos ) + ( g_np_option_props [0] . offset ) + menu_offset (= (0, 0)) )) + ( g_np_menu_icon_offset ) ); dims (80, 80); z 3; rot_angle ( g_np_option_props [g_np_options_index] . rot ); tex ss_menu_icon (= Song_Summary_Menu_Icon_metalworld) |
| element | Type TextElement; parent newspaper_vmenu; font <menu_font> |
| element | Type TextElement; parent newspaper_vmenu; font <menu_font> |
| element | Type TextElement; parent newspaper_vmenu; font <menu_font> |
| element | Type TextElement; parent newspaper_vmenu; font <menu_font> |
| element | Type TextElement; parent newspaper_vmenu; font <menu_font> |
| element | Type TextElement; parent newspaper_vmenu; font <menu_font> |
| element | Type TextElement; parent newspaper_vmenu; font <menu_font> |
| element | Type TextElement; parent newspaper_vmenu; font <menu_font> |

#### `np_scroll_down`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id ss_menu_hilite_id; pos ( ( g_np_option_props [g_np_options_index] . pos ) + ( g_np_option_props [g_np_options_index] . offset ) + menu_offset (= (0, 0)) ); rot_angle ( ( g_np_option_props [g_np_options_index] . rot ) + 0.5 ); time 0.05 |
| DoScreenElementMorph | id ss_menu_icon_id; pos ( ( g_np_option_props [g_np_options_index] . pos ) + ( g_np_option_props [g_np_options_index] . offset ) + ( g_np_menu_icon_offset ) + menu_offset (= (0, 0)) ); rot_angle ( g_np_option_props [g_np_options_index] . rot ); time 0.05 |

#### `np_scroll_up`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id ss_menu_hilite_id; pos ( ( g_np_option_props [g_np_options_index] . pos ) + ( g_np_option_props [g_np_options_index] . offset ) + menu_offset (= (0, 0)) ); rot_angle ( ( g_np_option_props [g_np_options_index] . rot ) + 0.5 ); time 0.05 |
| DoScreenElementMorph | id ss_menu_icon_id; pos ( ( g_np_option_props [g_np_options_index] . pos ) + ( g_np_option_props [g_np_options_index] . offset ) + ( g_np_menu_icon_offset ) + menu_offset (= (0, 0)) ); rot_angle ( g_np_option_props [g_np_options_index] . rot ); time 0.05 |

#### `scale_textblock`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ( <children> [i (= 0)] ); scale text_scale (= ( ( (1, 0) * width_scale (= ( block_width (= ( <width> * 1 )) / <width> )) ) + ( (0, 1) * 1 ) )) |

#### `np_set_section_color`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <section_id>; rgba <color> |

#### `np_2p_flap_wings`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id np_left_wing; just [0.9688, 0.68750006] |
| SetScreenElementProps | id np_right_wing; just [-0.9688, 0.68750006] |
| DoScreenElementMorph | id np_left_wing; rot_angle 20; time 0.6; motion ease_out |
| DoScreenElementMorph | id np_right_wing; rot_angle -20; time 0.6; motion ease_out |
| DoScreenElementMorph | id np_left_wing; rot_angle -20; time 0.6; motion ease_in |
| DoScreenElementMorph | id np_right_wing; rot_angle 20; time 0.6; motion ease_in |

#### `np_2p_thumb_zoom`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id np_icon_thumb; pos (240, -30); scale thumb_orig_scale (= 12) relative_scale preserve_flip; alpha 0.25 |
| DoScreenElementMorph | id np_icon_thumb; pos thumb_final_pos (= <pos>); scale 1; alpha 1; time 0.4; relative_scale |
| DoScreenElementMorph | id np_icon_thumb; scale thumb_bounce_scale (= 1.5) relative_scale; time 0.5; motion ease_in |
| DoScreenElementMorph | id np_icon_thumb; scale 1; time 0.5; motion ease_out; relative_scale |

#### `np_2p_fade_to_grey`

| Call | Values |
| --- | --- |
| sprite | id ss_stroke_1; parent newspaper_container; pos (934, 280); scale 0.125; rgba g_ss_AP_reddish (= [200, 60, 55, 255]); z 80; rot_angle 25; tex Song_Summary_Brushstroke_2p; relative_scale |
| DoScreenElementMorph | id ss_stroke_1; pos (926, 270); scale 10; time 0.15; motion ease_in; relative_scale |
| sprite | id ss_stroke_2; parent newspaper_container; pos (824, 250); scale 0.125; rgba [255, 0, 0, 255]; z 80; rot_angle -10; tex Song_Summary_Brushstroke_2p; flip_v flip_h; relative_scale |
| DoScreenElementMorph | id ss_stroke_2; pos (814, 250); scale 12; time 0.125; motion ease_out; relative_scale |
| DoScreenElementMorph | id ss_p1_note_streak_fill; rgba [128, 128, 128, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_note_streak; rgba [210, 210, 210, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_note_streak_text; rgba [220, 220, 220, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_score_fill; rgba [128, 128, 128, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_score_text; rgba [220, 220, 220, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_score; rgba [128, 128, 128, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_notes_hit; rgba [128, 128, 128, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_percent_sign; rgba [64, 64, 64, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_notes_text; rgba [64, 64, 64, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_hit_text; rgba [64, 64, 64, 255]; time 2 |
| DoScreenElementMorph | id np_circle_1; rgba [192, 192, 192, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_note_streak_fill; rgba [128, 118, 118, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_note_streak; rgba [210, 200, 200, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_note_streak_text; rgba [220, 210, 210, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_score_fill; rgba [128, 118, 118, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_score_text; rgba [220, 210, 210, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_score; rgba [128, 118, 118, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_notes_hit; rgba [128, 118, 118, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_percent_sign; rgba [64, 54, 54, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_notes_text; rgba [64, 54, 54, 255]; time 2 |
| DoScreenElementMorph | id ss_p1_hit_text; rgba [64, 54, 54, 255]; time 2 |
| DoScreenElementMorph | id np_circle_1; rgba [192, 182, 182, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_note_streak_fill; rgba [128, 128, 128, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_note_streak; rgba [210, 210, 210, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_note_streak_text; rgba [220, 220, 220, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_score_fill; rgba [128, 128, 128, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_score_text; rgba [220, 220, 220, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_score; rgba [128, 128, 128, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_notes_hit; rgba [128, 128, 128, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_percent_sign; rgba [64, 64, 64, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_notes_text; rgba [64, 64, 64, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_hit_text; rgba [64, 64, 64, 255]; time 2 |
| DoScreenElementMorph | id np_circle_2; rgba [192, 192, 192, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_note_streak_fill; rgba [128, 118, 118, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_note_streak; rgba [210, 200, 200, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_note_streak_text; rgba [220, 210, 210, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_score_fill; rgba [128, 118, 118, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_score_text; rgba [220, 210, 210, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_score; rgba [128, 118, 118, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_notes_hit; rgba [128, 118, 118, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_percent_sign; rgba [64, 54, 54, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_notes_text; rgba [64, 54, 54, 255]; time 2 |
| DoScreenElementMorph | id ss_p2_hit_text; rgba [64, 54, 54, 255]; time 2 |
| DoScreenElementMorph | id np_circle_2; rgba [192, 182, 182, 255]; time 2 |
| DoScreenElementMorph | id np_icon_skull; rgba [192, 192, 192, 255]; time 2 |
| DoScreenElementMorph | id ss_stroke_1; alpha 0; time 0.25 |
| DoScreenElementMorph | id ss_stroke_2; alpha 0; z 1; time 0.25 |

#### `np_2p_hilites_p1`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ss_hilite2_p1; alpha 0; rot_angle 0 |
| SetScreenElementProps | id ss_hilite3_p1; alpha 0; rot_angle 0 |
| DoScreenElementMorph | id ss_hilite2_p1; alpha 1; rot_angle 360; time <time> |
| DoScreenElementMorph | id ss_hilite3_p1; alpha 1; rot_angle 180; time <time> |

#### `np_2p_hilites_p2`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ss_hilite2_p2; alpha 0; rot_angle 0 |
| SetScreenElementProps | id ss_hilite3_p2; alpha 0; rot_angle 0 |
| DoScreenElementMorph | id ss_hilite2_p2; alpha 1; rot_angle 360; time <time> |
| DoScreenElementMorph | id ss_hilite3_p2; alpha 1; rot_angle 180; time <time> |

### menu_no_band_name.qb


#### `create_no_band_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (550, 530); scrollid nb_scroll; vmenuid nb_vmenu; use_backdrop 0 |
| element | Type containerelement; id no_band_container; parent root_window; pos (0, 0) |
| element | Type TextElement; parent no_band_container; font header_font (= fontgrid_title_gh3); Text "ENTER A BAND NAME"; pos (640, 218); scale (1.25, 1.15); just [center, top]; rgba [130, 50, 50, 255]; z_priority 11; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type textblockelement; parent no_band_container; font menu_font (= fontgrid_title_gh3); Text no_band_text (= ( no_band_name_messages [<random_carp>] )); pos (640, 375); dims (580, 300); scale (0.8, 0.7); just [center, center]; rgba [210, 210, 210, 250]; z_priority 10; font_spacing 1 |
| sprite | parent no_band_container; pos (480, 485); dims (320, 64); z 10; tex Dialog_BG |
| sprite | parent no_band_container; pos (480, 554); dims (320, 64); z 10; tex Dialog_BG flip_h |
| sprite | parent no_band_container; pos (492, 541); scale (75, 6); rgba offwhite (= [223, 223, 223, 255]); z 10; tex white |
| sprite | parent no_band_container; pos (480, 534); scale (1.575, 1.5); z 10.01; rot_angle 5; tex Dialog_Frame_Joiner |
| sprite | parent no_band_container; pos (750, 538); scale (1.575, 1.5); z 10.01; rot_angle -5; tex Dialog_Frame_Joiner; flip_v |
| sprite | id hi_right; parent no_band_container; pos (770, 533); scale (1, 1); z 10.02; tex Dialog_Highlight |
| sprite | id hi_left; parent no_band_container; pos (500, 533); scale (1, 1); z 10.02; tex Dialog_Highlight flip_v |
| element | Type TextElement; parent nb_vmenu; font header_font (= fontgrid_title_gh3); Text "CONTINUE"; just [left, top]; rgba [130, 50, 50, 255]; z_priority 10.01; font_spacing 1 |

#### `menu_no_band_continue_highlight`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos (480, 530); flip_v |
| SetScreenElementProps | id hi_right; pos (740, 530) |

### menu_options.qb


#### `create_options_menu`

| Call | Values |
| --- | --- |
| backdrop | texture Venue_BG |
| element | Type containerelement; id om_container; parent root_window; pos (-20, -20); scale 1.1 |
| sprite | parent om_container; pos (640, 340); dims (600, 600); just [center, center]; rot_angle 3; tex options_main_poster |
| sprite | id om_black_bg; parent om_container; pos (500, 210); dims (180, 30); just [center, center]; rgba [50, 0, 0, 255]; z 9; rot_angle 3; tex options_main_highlight |
| text | parent om_container; font text_A11_Large; Text "OPTIONS"; pos (700, 105); scale 1.9; just [center, center]; rgba [0, 0, 20, 255]; z 10; rot rot (= 3) noshadow |
| text | parent om_container; font text_A11_Large; Text "OPTIONS"; pos (695, 110); scale 1.9; just [center, center]; rgba [191, 237, 226, 255]; z 9; rot rot (= 3) noshadow |
| element | Type SpriteElement; id options_monster_wings; parent om_container; texture options_main_monster_wings; pos (730, 330); dims (256, 256); just [center, center]; z_priority 15; rot_angle 3 |
| RunScriptOnScreenElement | id options_monster_wings anim_float; params { lag = 0.2 } |
| element | Type SpriteElement; id options_monster; parent om_container; texture options_main_monster; pos (735, 330); dims (256, 256); just [center, center]; z_priority 16; rot_angle 3 |
| RunScriptOnScreenElement | id options_monster anim_float |
| element | id om_text_1; Text "AUDIO"; pos (500, 210); scale 0.8; text_params (= { parent = om_container Type = TextElement font = ( options_menu_font ) rgba = ( menu_unfocus_color ) scale = font_size (= 0.95) rot_angle = rot (= 3) z_priority = 10 exclusive_device = ( primary_controller ) }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id om_text_2; Text "CALIBRATE LAG"; pos (503, 255); scale 0.7; text_params (= { parent = om_container Type = TextElement font = ( options_menu_font ) rgba = ( menu_unfocus_color ) scale = font_size (= 0.95) rot_angle = rot (= 3) z_priority = 10 exclusive_device = ( primary_controller ) }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id om_text_3; Text "CONTROLLER"; pos (497, 298); scale 0.7; text_params (= { parent = om_container Type = TextElement font = ( options_menu_font ) rgba = ( menu_unfocus_color ) scale = font_size (= 0.95) rot_angle = rot (= 3) z_priority = 10 exclusive_device = ( primary_controller ) }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id om_text_4; Text "MANAGE BAND"; pos (498, 342); scale 0.7; text_params (= { parent = om_container Type = TextElement font = ( options_menu_font ) rgba = ( menu_unfocus_color ) scale = font_size (= 0.95) rot_angle = rot (= 3) z_priority = 10 exclusive_device = ( primary_controller ) }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id om_text_5; Text "SAVE / LOAD"; pos (500, 388); scale 0.8; text_params (= { parent = om_container Type = TextElement font = ( options_menu_font ) rgba = ( menu_unfocus_color ) scale = font_size (= 0.95) rot_angle = rot (= 3) z_priority = 10 exclusive_device = ( primary_controller ) }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id om_text_6; Text "VIDEOS"; pos (490, 433); scale 0.9; text_params (= { parent = om_container Type = TextElement font = ( options_menu_font ) rgba = ( menu_unfocus_color ) scale = font_size (= 0.95) rot_angle = rot (= 3) z_priority = 10 exclusive_device = ( primary_controller ) }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id om_text_7; Text "THE VAULT"; pos (485, 474); scale 0.6; text_params (= { parent = om_container Type = TextElement font = ( options_menu_font ) rgba = ( menu_unfocus_color ) scale = font_size (= 0.95) rot_angle = rot (= 3) z_priority = 10 exclusive_device = ( primary_controller ) }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id om_text_8; Text "TOP ROCKERS"; pos (490, 520); scale 0.8; text_params (= { parent = om_container Type = TextElement font = ( options_menu_font ) rgba = ( menu_unfocus_color ) scale = font_size (= 0.95) rot_angle = rot (= 3) z_priority = 10 exclusive_device = ( primary_controller ) }) |
| SetScreenElementProps | id <id>; scale 1 |
| element | id om_text_9; Text "CHEATS"; pos (480, 561); scale 0.6; text_params (= { parent = om_container Type = TextElement font = ( options_menu_font ) rgba = ( menu_unfocus_color ) scale = font_size (= 0.95) rot_angle = rot (= 3) z_priority = 10 exclusive_device = ( primary_controller ) }) |
| SetScreenElementProps | id <id>; scale 1 |
| sprite | parent om_container; pos (420, 590); scale 0.5; z 20; tex tape_H_03 |
| sprite | parent <id>; pos (5, 5); rgba [0, 0, 0, 128]; z 19; tex tape_H_03 |
| sprite | parent om_container; pos (325, 100); scale 0.5; z 20; rot_angle -20; tex tape_H_04 |
| sprite | parent <id>; pos (5, 5); rgba [0, 0, 0, 128]; z 19; tex tape_H_04 |
| sprite | parent om_container; pos (840, 380); scale 0.5; z 20; tex tape_V_02 |
| sprite | parent <id>; pos (5, 5); rgba [0, 0, 0, 128]; z 19; tex tape_V_02 |
| sprite | parent om_container; pos (0, 0); dims (1280, 720); z 50; tex Venue_Overlay |

#### `anim_float`

| Call | Values |
| --- | --- |
| DoMorph | pos { (0, 20) relative }; time 0.5; motion ease_in |
| DoMorph | pos { (0, -40) relative }; time 0.5; motion ease_out |
| DoMorph | pos { (0, 40) relative }; time 0.5; motion ease_in |

#### `options_menu_hilight`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id om_black_bg; pos <bg_pos>; dims <bg_dims> |

### menu_outfit_select.qb


#### `create_select_outfit_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (120, 190); scrollid scrolling_select_outfit_p1; vmenuid vmenu_select_outfit_p1; use_backdrop 0 |
| menu | menu_pos (120, 190); scrollid scrolling_select_outfit_p1; vmenuid vmenu_select_outfit_p1; use_backdrop 0; exclusive_device 1 |
| menu | menu_pos (700, 120); scrollid scrolling_select_outfit_p2; vmenuid vmenu_select_outfit_p2; use_backdrop 0; exclusive_device 1 |
| element | Type containerelement; id select_outfit_container_p1; parent root_window; pos (392, 6) |
| element | Type SpriteElement; id os_frame_header_01; parent select_outfit_container_p1; texture window_header_01; pos (0, 115); just [center, bottom]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 1 |
| element | Type TextElement; parent select_outfit_container_p1; font fontgrid_title_gh3; Text "SELECT OUTFIT"; pos ( gs_element_offsets [0] ); scale (0.6, 0.55); just [center, center]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z_priority 1 |
| element | Type SpriteElement; id os_name_background; parent select_outfit_container_p1; texture Char_Select_Frame_BG; pos ( gs_element_offsets [2] ); dims (266, 128); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 1 |
| element | Type TextElement; id os_outfit_name_ID_p1; parent select_outfit_container_p1; font fontgrid_title_gh3; Text <uppercasestring>; pos ( ( gs_element_offsets [2] ) + (-1, 8) ); scale (1, 1); just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z_priority 2; shadow_offs (2, 2); shadow_rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); shadow |
| element | Type textblockelement; id os_outfit_style_ID_p1; parent select_outfit_container_p1; font text_a4; Text <uppercasestring>; pos ( gs_element_offsets [3] ); dims (440, 300); scale (0.55, 0.55); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z 2 |
| element | Type containerelement; id select_outfit_container_p1; parent root_window; pos (460, 500) |
| text | id os_select_outfit_text_p1; parent select_outfit_container_p1; font fontgrid_title_gh3; Text "SELECT OUTFIT"; pos (0, -30); scale (0.5, 0.43); just [center, center]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 1 |
| sprite | id os_name_background_p1; parent select_outfit_container_p1; pos (0, 30); dims (266, 128); just [center, center]; rgba g_menu_colors.light_brown (= [240, 225, 200, 255]); z 1; tex Char_Select_Frame_BG |
| text | id os_outfit_name_ID_p1; parent select_outfit_container_p1; font text_a4; Text <uppercasestring>; pos (0, 20); scale (1, 1); just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z 2; noshadow |
| text | id os_outfit_style_ID_p1; parent select_outfit_container_p1; font text_a4; Text <uppercasestring>; pos (2, 93); scale (0.75, 0.5); just [center, center]; rgba g_menu_colors.light_brown (= [240, 225, 200, 255]); z 2; noshadow |
| element | Type containerelement; id select_outfit_container_p2; parent root_window; pos (810, 500) |
| text | id os_select_outfit_text_p2; parent select_outfit_container_p2; font fontgrid_title_gh3; Text "SELECT OUTFIT"; pos (0, -30); scale (0.5, 0.43); just [center, center]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 1 |
| sprite | id os_name_background_p2; parent select_outfit_container_p2; pos (0, 30); dims (266, 128); just [center, center]; rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]); z 1; tex Char_Select_Frame_BG |
| text | id os_outfit_name_ID_p2; parent select_outfit_container_p2; font text_a4; Text <uppercasestring>; pos (0, 20); scale 1; just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z 2; noshadow |
| text | id os_outfit_style_ID_p2; parent select_outfit_container_p2; font text_a4; Text <uppercasestring>; pos (2, 93); scale (0.75, 0.5); just [center, center]; rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]); z 2; noshadow |

#### `os_scroll_up_or_down`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id os_outfit_name_ID_p1; Text <uppercasestring> |
| SetScreenElementProps | id os_outfit_style_ID_p1; Text <uppercasestring> |
| SetScreenElementProps | id os_outfit_name_ID_p1; scale (1, 1) |
| SetScreenElementProps | id os_outfit_name_ID_p1; scale (1, 1) |
| SetScreenElementProps | id os_outfit_name_ID_p2; Text <uppercasestring> |
| SetScreenElementProps | id os_outfit_style_ID_p2; Text <uppercasestring> |
| SetScreenElementProps | id os_outfit_name_ID_p2; scale 1 |

#### `select_outfit_create_style_menu`

| Call | Values |
| --- | --- |
| menu | internal_just [center, top]; menu_pos (388, 270); scrollid scrolling_outfit_style_menu_p1; vmenuid vmenu_outfit_style_menu_p1; use_backdrop 0; exclusive_device 1 |
| menu | internal_just [center, top]; menu_pos (296, 320); scrollid scrolling_outfit_style_menu_p1; vmenuid vmenu_outfit_style_menu_p1; use_backdrop 0; text_left |
| menu | internal_just [center, top]; menu_pos (786, 490); scrollid scrolling_outfit_style_menu_p2; vmenuid vmenu_outfit_style_menu_p2; use_backdrop 0; exclusive_device 1 |
| element | Type containerelement; id select_style_container; parent root_window; pos (296, 320); internal_just [center, top] |
| SetScreenElementProps | id os_name_background; texture Char_Select_Frame_BG2; rgba [210, 120, 155, 255] |
| SetScreenElementProps | id os_outfit_name_ID_p1; shadow_rgba g_menu_colors.frame_rgba (= [255, 153, 205, 255]) |
| sprite | id os_bookend1_ID; parent select_style_container; dims (24, 32); just [left, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 4; tex character_hub_hilite_bookend; flip_v |
| sprite | id os_bookend2_ID; parent select_style_container; dims (24, 32); just [right, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 4; tex character_hub_hilite_bookend |
| sprite | id os_whiteTexHighlight_ID; parent select_style_container; pos (-37, 8); dims (264, 32); just [left, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z 2; tex hilite_bar_01 |
| element | Type TextElement; id <os_style_menu_item_id>; parent vparent (= vmenu_outfit_style_menu_p2); font text_a4; Text <uppercasestring>; scale (0.7, 0.7); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]) |
| SetScreenElementProps | id <id>; scale (1, 1) |
| element | Type TextElement; parent vparent (= vmenu_outfit_style_menu_p2); font text_a4; Text <uppercasestring> not_focusable; scale (0.7, 0.7); just [center, top]; rgba [128, 128, 128, 75] |
| SetScreenElementProps | id <id>; scale (1, 1) |
| SetScreenElementProps | id os_select_outfit_text_p1; Text 'SELECT STYLE' |
| SetScreenElementProps | id os_name_background_p1; pos (0, 58) |
| SetScreenElementProps | id os_outfit_name_ID_p1; Text <uppercasestring>; pos (0, -13); scale (0.75, 0.5); rgba g_menu_colors.light_brown (= [240, 225, 200, 255]) |
| SetScreenElementProps | id os_outfit_style_ID_p1; Text <uppercasestring>; pos (0, 48); scale 1; rgba g_menu_colors.black (= [0, 0, 0, 255]) |
| element | Type TextElement; parent vparent (= vmenu_outfit_style_menu_p2); font text_a4; Text <uppercasestring>; scale (0.7, 0.7); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); exclusive_device exclusive_dev (= player2_device (= 1)) hide |
| SetScreenElementProps | id os_select_outfit_text_p2; Text 'SELECT STYLE' |
| SetScreenElementProps | id os_name_background_p2; pos (0, 58) |
| SetScreenElementProps | id os_outfit_name_ID_p2; Text <uppercasestring>; pos (0, -13); scale (0.75, 0.5); rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]) |
| SetScreenElementProps | id os_outfit_style_ID_p2; Text <uppercasestring>; pos (0, 48); scale 1; rgba g_menu_colors.black (= [0, 0, 0, 255]) |
| element | Type TextElement; parent vparent (= vmenu_outfit_style_menu_p2); font text_a4; Text <uppercasestring>; scale (0.7, 0.7); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); exclusive_device exclusive_dev (= player2_device (= 1)) hide |

#### `destroy_select_style_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id os_name_background; texture Char_Select_Frame_BG; dims (266, 128); rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]) |
| SetScreenElementProps | id os_outfit_name_ID_p1; shadow_rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]) |
| SetScreenElementProps | id os_outfit_name_ID_p1; Text <uppercasestring> |
| SetScreenElementProps | id os_outfit_style_ID_p1; Text <uppercasestring> |
| SetScreenElementProps | id os_outfit_name_ID_p1; scale (1, 1) |
| SetScreenElementProps | id os_select_outfit_text_p1; Text 'SELECT OUTFIT' |
| SetScreenElementProps | id os_name_background_p1; pos (0, 30) |
| SetScreenElementProps | id os_outfit_name_ID_p1; Text <uppercasestring>; pos (0, 20); scale 1; rgba g_menu_colors.black (= [0, 0, 0, 255]) |
| SetScreenElementProps | id os_outfit_style_ID_p1; Text <uppercasestring>; pos (2, 93); scale (0.75, 0.5); rgba g_menu_colors.light_brown (= [240, 225, 200, 255]) |
| SetScreenElementProps | id os_select_outfit_text_p2; Text 'SELECT OUTFIT' |
| SetScreenElementProps | id os_name_background_p2; pos (0, 30) |
| SetScreenElementProps | id os_outfit_name_ID_p2; Text <uppercasestring>; pos (0, 20); scale 1; rgba g_menu_colors.black (= [0, 0, 0, 255]) |
| SetScreenElementProps | id os_outfit_style_ID_p2; Text <uppercasestring>; pos (2, 93); scale (0.75, 0.5); rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]) |

#### `select_outfit_style_highlight`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id os_outfit_name_ID_p1; Text <uppercasestring> |
| SetScreenElementProps | id os_outfit_style_ID_p1; Text <uppercasestring> |
| SetScreenElementProps | id os_bookend1_ID; pos l_pos (= ( (-61, 7) + offset (= ( <index> * (0, 34.1) )) )) preserve_flip |
| SetScreenElementProps | id os_bookend2_ID; pos r_pos (= ( (250, 7) + offset (= ( <index> * (0, 34.1) )) )) |
| SetScreenElementProps | id os_whiteTexHighlight_ID; pos hl_pos (= ( (-37, 8) + offset (= ( <index> * (0, 34.1) )) )) |
| SetScreenElementProps | id os_outfit_style_ID_p1; Text <uppercasestring> |
| SetScreenElementProps | id os_outfit_style_ID_p1; scale (1, 1) |
| SetScreenElementProps | id os_outfit_style_ID_p2; Text <uppercasestring> |
| SetScreenElementProps | id os_outfit_style_ID_p2; scale 1 |

### menu_pause.qb


#### `create_pause_menu`

| Call | Values |
| --- | --- |
| menu | rot_angle 2; menu_pos (640, 270); focus_color light_brown; unfocus_color brown; scrollid scrolling_pause; vmenuid vmenu_pause; spacing -35; use_backdrop 0; exclusive_device 0 |
| element | Type SpriteElement; parent pause_menu_frame_container; texture menu_pause_frame_banner; pos (640, 570); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 10100 |
| element | Type TextElement; parent <id>; font text_a6; Text pause_player_text (= "OPTIONS"); pos (125, 53); scale 0.8; rgba g_menu_colors.black (= [0, 0, 0, 255]) |
| element | Type containerelement; id bunny_container; parent pause_menu_frame_container; pos (380, 170); just [left, top]; z_priority 10000 |
| element | Type SpriteElement; id <bunny_id>; parent bunny_container; texture <bunny_tex>; pos (160, 170); dims (300, 300); just [right, bottom]; rgba [255, 255, 255, 255]; z_priority 10003; rot_angle 5 |
| DoScreenElementMorph | id <bunny_id>; alpha 0 |
| element | Type SpriteElement; id pause_bunny_shadow; parent bunny_container; texture GH3_Pause_bunny; pos (20, -110); dims (500, 500); just [center, top]; rgba [0, 0, 0, 128]; z_priority 10004 |
| element | Type SpriteElement; id pause_bunny; parent bunny_container; texture GH3_Pause_bunny; pos (0, -130); dims (500, 500); just [center, top]; rgba [255, 255, 255, 255]; z_priority 10005 |
| RunScriptOnScreenElement | id bunny_container bunny_hover; params { hover_origin = (380, 170) } |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 100) }) |
| element | Type TextElement; id pause_resume; parent <id>; font fontgrid_title_gh3; Text "RESUME"; scale (0.82, 0.82); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 100) }) |
| element | Type TextElement; id pause_restart; parent <id>; font fontgrid_title_gh3; Text "RESTART"; scale (0.82, 0.82); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 100) }) |
| element | Type TextElement; id pause_options; parent <id>; font fontgrid_title_gh3; Text "OPTIONS"; scale (0.82, 0.82); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 100) }) |
| element | Type TextElement; id pause_change_speed; parent <id>; font fontgrid_title_gh3; Text "CHANGE SPEED"; scale (0.82, 0.82); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 100) }) |
| element | Type TextElement; id pause_change_section; parent <id>; font fontgrid_title_gh3; Text "CHANGE SECTION"; scale (0.82, 0.82); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 100) }) |
| element | Type TextElement; id pause_new_song; parent <id>; font fontgrid_title_gh3; Text "NEW SONG"; scale (0.82, 0.82); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 100) }) |
| element | Type TextElement; id pause_quit; parent <id>; font fontgrid_title_gh3; Text "QUIT"; scale (0.82, 0.82); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 105) }) |
| element | Type TextElement; id pause_resume; parent <id>; font fontgrid_title_gh3; Text "RESUME"; scale (0.8, 0.8); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 105) }) |
| element | Type TextElement; id pause_restart; parent <id>; font fontgrid_title_gh3; Text "RESTART"; scale (0.8, 0.8); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 105) }) |
| element | Type TextElement; id pause_practice; parent <id>; font fontgrid_title_gh3; Text "PRACTICE"; scale (0.8, 0.8); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 105) }) |
| element | Type TextElement; id pause_options; parent <id>; font fontgrid_title_gh3; Text "OPTIONS"; scale (0.8, 0.8); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 105) }) |
| element | Type TextElement; id pause_quit; parent <id>; font fontgrid_title_gh3; Text "QUIT"; scale (0.8, 0.8); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | container_params (= { Type = containerelement parent = vmenu_pause dims = (0, 105) }) |
| element | Type TextElement; id pause_debug_menu; parent <id>; font fontgrid_title_gh3; Text "DEBUG"; scale (0.8, 0.8); just [center, top]; rgba [136, 95, 50, 100]; z_priority 10000; exclusive_device 0 |
| element | Type containerelement; parent vmenu_pause; pos (0, 20); dims (0, 100) |
| element | Type TextElement; id options_audio; parent <id>; font fontgrid_title_gh3; Text "SET AUDIO"; scale (0.8, 0.8); just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | Type containerelement; parent vmenu_pause; dims (0, 100) |
| element | Type TextElement; id options_calibrate_lag; parent <id>; font fontgrid_title_gh3; Text "CALIBRATE LAG"; scale (0.8, 0.8); just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | Type containerelement; parent vmenu_pause; dims (0, 100) |
| element | Type TextElement; id options_calibrate_whammy; parent <id>; font fontgrid_title_gh3; Text "CALIBRATE WHAMMY"; scale (0.8, 0.8); just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| element | Type containerelement; parent vmenu_pause; dims (0, 100) |
| element | Type TextElement; id pause_options_lefty; parent lefty_container (= <id>); font fontgrid_title_gh3; Text lefty_flip_text (= "P2 LEFTY FLIP:"); scale (0.8, 0.8); just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; exclusive_device 0; shadow |
| sprite | parent lefty_container (= <id>); just [center, center]; z 10010; tex lefty_tex (= Options_Controller_X) |
| element | Type SpriteElement; id pause_helper_text_bg; parent pause_menu_frame_container; texture Control_pill_body; pos (640, 606); just [center, center]; rgba [90, 85, 100, 255]; z_priority 9992 |
| element | Type TextElement; parent pause_menu_frame_container; font text_a6 shadow; Text <player_paused_text>; pos (640, 609); scale (0.45000002, 0.6); just [center, center]; rgba [170, 120, 100, 255]; z_priority 10000; shadow_offs (1, 1) |
| element | Type SpriteElement; parent pause_menu_frame_container; texture Control_pill_end; pos ( (640, 606) - <width> * (0.5, 0) ); just [right, center]; rgba [90, 85, 100, 255]; z_priority 9992; flip_v |
| element | Type SpriteElement; parent pause_menu_frame_container; texture Control_pill_end; pos ( (640, 606) + <width> * (0.5, 0) ); just [left, center]; rgba [90, 85, 100, 255]; z_priority 9992 |

#### `bunny_hover`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <bunnyid>; pos <flame_origin> |
| DoMorph | id bunny_container; pos (360, 130); scale 1.05; rot_angle -25; time 1; motion ease_out |
| DoMorph | id bunny_container; pos (390, 170); scale 0.95; rot_angle -20; time 1; motion ease_in |
| DoMorph | id bunny_container; pos (360, 130); scale 1.05; rot_angle -15; time 1; motion ease_out |
| DoMorph | id bunny_container; pos (390, 170); scale 0.95; rot_angle -20; time 1; motion ease_in |

#### `swap_bunny_flame`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <bunnyid>; alpha 1 |

#### `reset_bunny_alpha`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <bunnyid>; alpha 0 |

#### `create_simple_frame`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <container_id>; parent <parent>; pos ( (0, 0) + <center_offset> ); just [left, top]; z_priority <z> |
| element | Type SpriteElement; id pause_gradient; parent <container_id>; texture gradient_128; pos (0, 0); dims (1280, 720); just [left, top]; rgba [0, 0, 0, 180]; z_priority ( <z> + 1 ) |
| element | Type SpriteElement; id graphic_test; parent <container_id>; texture <texture>; pos center_pos (= ( (640, 360) + <center_offset> )); scale <scale>; just [center, center]; z_priority ( <z> + 2 ) |

### menu_popup.qb


#### `create_popup_warning_menu`

| Call | Values |
| --- | --- |
| menu | internal_just [center, center]; menu_pos (642, 496); focus_color pink; unfocus_color dk_violet_grey; scrollid pu_warning_scroll; vmenuid pu_warning_vmenu; spacing -45; exclusive_device player_device (= exclusive_mp_controllers (= [0 , 0])) |
| element | Type containerelement; id popup_warning_container; parent root_window; pos (0, 0); just [left, top] |
| sprite | parent popup_warning_container; pos (640, 360); dims (1280, 720); just [center, center]; z 96; tex Venue_BG |
| sprite | parent popup_warning_container; pos (416, 100); dims (224, 224); z 100; tex Dialog_Title_BG flip_v |
| sprite | parent popup_warning_container; pos (640, 100); dims (224, 224); z 100; tex Dialog_Title_BG |
| element | Type vmenu; id options_bg_id; parent popup_warning_container; pos (640, 488); just [center, top]; internal_just [center, center] |
| sprite | parent options_bg_id; z 100; tex Dialog_BG |
| sprite | parent options_bg_id; z 100; tex Dialog_BG flip_h |

#### `create_popup_warning_text`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent popup_warning_container; font popup_warning_menu_font (= fontgrid_title_gh3); Text <Title>; pos (640, 217); scale title_scale (= ( <title_props> . scale )); just [center, center]; rgba [200, 200, 200, 255]; z_priority ( <z> + 2 ); shadow_offs (4, 4); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type textblockelement; parent popup_warning_container; font popup_warning_menu_font (= fontgrid_title_gh3); pos (640, 375); dims (700, 400); scale 0.6; just [center, center]; rgba g_menu_colors.light_brown (= [240, 225, 200, 255]); z_priority ( <z> + 2 ) <textblock>; shadow_offs (5, 5); shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; parent popup_warning_container; font popup_warning_menu_font (= fontgrid_title_gh3); pos (640, 430); scale 0.85; just [center, center]; rgba g_menu_colors.light_brown (= [240, 225, 200, 255]); z_priority ( <z> + 2 ) <TextElement>; shadow_offs (5, 5); shadow_rgba [0, 0, 0, 255]; shadow |

#### `create_popup_warning_menu_option`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent <parent>; dims (0, 90) |
| element | Type hmenu; parent container_id (= <id>); just [center, center]; internal_just [center, top] |
| element | Type containerelement; parent spacer_id (= <id>); dims (64, 64); local_id hi_left_spacer |
| element | Type SpriteElement; parent <id>; texture Dialog_Highlight; pos (58, 7); just [right, top]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); alpha 0; z_priority ( <z> + 0.3 ); local_id hi_left; flip_v |
| element | Type TextElement; parent spacer_id (= <id>); font popup_warning_menu_font (= fontgrid_title_gh3); just [center, center]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority ( <z> + 1 ) ( <option> ); font_spacing 0; local_id Text |
| element | Type containerelement; parent spacer_id (= <id>); dims (64, 64); local_id hi_right_spacer |
| element | Type SpriteElement; parent <id>; texture Dialog_Highlight; pos (0, 7); just [left, top]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); alpha 0; z_priority ( <z> + 1 ); local_id hi_right |

#### `create_popup_warning_menu_options`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id ( <children> [i (= 0)] ); dims ( largest_width (= <width>) * (1, 0) + <height> * (0, 1) + (44, 0) ); preserve_flip |

#### `menu_popup_focus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id { <id> child = { 0 child = { hi_right_spacer child = 0 } } } |
| DoScreenElementMorph | id { <id> child = { 0 child = { hi_left_spacer child = 0 } } } |

#### `menu_popup_unfocus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id { <id> child = { 0 child = { hi_right_spacer child = 0 } } } |
| DoScreenElementMorph | id { <id> child = { 0 child = { hi_left_spacer child = 0 } } } |

### menu_practice_end.qb


#### `create_practice_end_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (480, 255); scrollid scrolling_pause; vmenuid vmenu_pause; spacing -12; use_backdrop 0 |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "RESTART"; scale 1.1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "CHANGE SPEED"; scale 1.1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "CHANGE SECTION"; scale 1.1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "NEW SONG"; scale 1.1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "EXIT"; scale 1.1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |

### menu_practice_pause.qb


#### `create_practice_pause_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (0, 245); scrollid scrolling_pause; vmenuid vmenu_pause; spacing -12; use_backdrop 0 |
| SetScreenElementProps | id vmenu_pause; dims (1280, 720); internal_just [center, top] |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "RESUME"; scale 1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "RESTART"; scale 1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "CHANGE SPEED"; scale 1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "CHANGE SECTION"; scale 1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; parent vmenu_pause; font fontgrid_title_gh3; Text "NEW SONG"; scale 1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |
| element | Type TextElement; id quit_id; parent vmenu_pause; font fontgrid_title_gh3; Text "QUIT"; scale 1; just [left, top]; rgba [210, 130, 0, 250]; z_priority 100; shadow_offs (3, 3) shadow_rgba [0, 0, 0, 255]; shadow |

### menu_press_any_button.qb


#### `create_press_any_button_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id pab_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; id pab_menu_backdrop; parent pab_container; texture boot_copyright_bg; pos (640, 360); dims (1280, 720); just [center, center]; rgba [255, 255, 255, 255]; z_priority 0 |

#### `create_attract_mode_text`

| Call | Values |
| --- | --- |
| element | Type containerelement; id am_container; parent root_window; pos (0, 0) |
| element | Type TextElement; parent am_container; font fontgrid_title_gh3; Text Text (= "JUST PUSH ANY BUTTON TO PLAY..."); pos (640, 637); scale 0.9; just [center, bottom]; rgba [220, 220, 220, 255]; shadow_offs (3, 3); shadow_rgba g_menu_colors.violet_focus (= [70, 0, 80, 255]); shadow |
| element | Type SpriteElement; parent am_container; texture main_menu_logo; pos (640, 465); scale 0.9; just [center, center] |

#### `check_for_any_input`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id controller_fader; parent root_window; texture black; pos (640, 360); dims (1280, 720); just [center, center]; rgba [0, 0, 0, 255]; alpha 0.7; z_priority 509000 |

#### `menu_press_any_button_create_obvious_text`

| Call | Values |
| --- | --- |
| element | Type textblockelement; parent pab_container; font text_a5; Text Text (= "JUST PUSH ANY BUTTON TO PLAY..."); pos (665, 425); dims (500, 200); scale 0.7; just [left, top]; internal_just [center, top]; rgba [160, 160, 195, 255]; allow_expansion |

### menu_quickplay_select_mode.qb


#### `create_select_quickplay_mode`

| Call | Values |
| --- | --- |
| backdrop | texture Venue_BG |
| element | Type containerelement; id mqsm_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; parent mqsm_container; texture toprockers_poster; pos (740, 30); dims (620, 620); just [right, top]; z_priority 1.2; rot_angle -3 |
| element | id single_quickplay_text; parent mqsm_container; Text "SINGLE QUICKPLAY"; pos (432, 120); scale 1; rgba g_menu_colors.violet_focus (= [70, 0, 80, 255]); text_params (= { Type = textblockelement line_spacing = 0.75 dims = (420, 100) font = text_a6 just = [center, center] rot_angle = -3 }) |
| element | id coop_quickplay_text; parent mqsm_container; Text "MULTIPLAYER CO-OP"; pos (462, 593); scale 0.7; rgba g_menu_colors.brown_unfocus (= [145, 120, 75, 255]); text_params (= { Type = textblockelement line_spacing = 0.75 dims = (420, 100) font = text_a6 just = [center, center] rot_angle = -3 }) |
| menu | menu_pos (640, 260); scrollid scrolling_select_quickplay_mode; vmenuid vmenu_select_quickplay_mode; use_backdrop 0; exclusive_device <primary_controller> |
| element | Type containerelement; parent vmenu_select_quickplay_mode; dims (100, 100); exclusive_device <primary_controller> |
| element | Type containerelement; parent vmenu_select_quickplay_mode; dims (100, 100); exclusive_device <primary_controller> |
| menu | internal_just [left, center]; menu_pos (710, 200); scrollid scrolling_tr_select_difficulty_mode; vmenuid vmenu_tr_select_difficulty_mode; use_backdrop 0; exclusive_device <primary_controller> |
| element | Type SpriteElement; id <bar_id>; parent mqsm_container; texture white; pos (850, 243); dims (300, 40); rgba g_menu_colors.dk_violet_bar (= [45, 40, 50, 255]); alpha 0.7; z_priority 1.2 |
| element | id easy_text; Text "EASY"; exclusive_device 0; text_params (= { Type = TextElement parent = vmenu_tr_select_difficulty_mode scale = 1 font = text_a6 rgba = [150, 150, 150, 100] }) |
| element | id medium_text; Text "MEDIUM"; exclusive_device 0; text_params (= { Type = TextElement parent = vmenu_tr_select_difficulty_mode scale = 1 font = text_a6 rgba = [150, 150, 150, 100] }) |
| element | id hard_text; Text "HARD"; exclusive_device 0; text_params (= { Type = TextElement parent = vmenu_tr_select_difficulty_mode scale = 1 font = text_a6 rgba = [150, 150, 150, 100] }) |
| element | id expert_text; Text "EXPERT"; exclusive_device 0; text_params (= { Type = TextElement parent = vmenu_tr_select_difficulty_mode scale = 1 font = text_a6 rgba = [150, 150, 150, 100] }) |

#### `mqsm_focus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; scale 1; rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]); time 0.15 |

#### `mqsm_focus_flash`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; scale 1; rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]); time 0.15; motion ease_out |
| DoScreenElementMorph | id <id>; scale 0.9; rgba g_menu_colors.violet_focus (= [70, 0, 80, 255]); time 0.15; motion ease_in |

#### `mqsm_unfocus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; scale 0.7; rgba g_menu_colors.brown_unfocus (= [145, 120, 75, 255]); time 0.15 |

#### `mqsm_focus_difficulty_menu`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id single_quickplay_text; scale 1; rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]); time 0.15 |
| DoScreenElementMorph | id coop_quickplay_text; alpha 0.6; time 0.15 |
| DoScreenElementMorph | id coop_quickplay_text; scale 1; rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]); time 0.15 |
| DoScreenElementMorph | id single_quickplay_text; alpha 0.6; time 0.15 |
| DoScreenElementMorph | id <bar_id>; rgba g_menu_colors.dk_violet_bar (= [45, 40, 50, 255]); time 0.3 |
| DoScreenElementMorph | id easy_text; rgba g_menu_colors.white (= [230, 230, 230, 255]); time 0.3 |
| DoScreenElementMorph | id medium_text; rgba g_menu_colors.white (= [230, 230, 230, 255]); time 0.3 |
| DoScreenElementMorph | id hard_text; rgba g_menu_colors.white (= [230, 230, 230, 255]); time 0.3 |
| DoScreenElementMorph | id expert_text; rgba g_menu_colors.white (= [230, 230, 230, 255]); time 0.3 |

#### `mqsm_unfocus_difficulty_menu`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id single_quickplay_text; alpha 1; time 0.15 |
| DoScreenElementMorph | id coop_quickplay_text; alpha 1; time 0.15 |
| DoScreenElementMorph | id <bar_id>; rgba g_menu_colors.dk_violet_bar (= [45, 40, 50, 255]); time 0.3 |
| DoScreenElementMorph | id easy_text; rgba g_menu_colors.grey150 (= [150, 150, 150, 255]); alpha 0.4; time 0.3 |
| DoScreenElementMorph | id medium_text; rgba g_menu_colors.grey150 (= [150, 150, 150, 255]); alpha 0.4; time 0.3 |
| DoScreenElementMorph | id hard_text; rgba g_menu_colors.grey150 (= [150, 150, 150, 255]); alpha 0.4; time 0.3 |
| DoScreenElementMorph | id expert_text; rgba g_menu_colors.grey150 (= [150, 150, 150, 255]); alpha 0.4; time 0.3 |

#### `mqsm_diff_highlight`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <bar_id>; rgba g_menu_colors.lt_violet_bar (= [180, 150, 175, 255]); time 0.2 |
| DoScreenElementMorph | id <text_id>; rgba g_menu_colors.violet_focus (= [70, 0, 80, 255]); time 0.2 |

#### `mqsm_diff_unhighlight`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <bar_id>; rgba g_menu_colors.dk_violet_bar (= [45, 40, 50, 255]); time 0.2 |
| DoScreenElementMorph | id <text_id>; rgba g_menu_colors.white (= [230, 230, 230, 255]); time 0.2 |

### menu_select_controller.qb


#### `create_select_controller_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id msc_container; parent root_window; pos (0, 0) |
| backdrop | texture Controller_2p_BG |
| element | Type SpriteElement; id msc_light_overlay; parent msc_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 99 |
| element | Type SpriteElement; id sc_title; parent msc_container; texture msc_title_tex (= Select_Controller_Title_I); pos (660, 200) |
| element | Type TextElement; parent msc_container; font text_a11; Text "Move the desired controller"; pos (620, 570); scale 0.7; just [center, center]; rgba g_menu_colors.white (= [230, 230, 230, 255]); z 100; shadow_offs (2, 2); shadow_rgba g_menu_colors.black (= [0, 0, 0, 255]); shadow |
| element | Type TextElement; parent msc_container; font text_a11; Text "to your side of the screen."; pos (620, 610); scale 0.7; just [center, center]; rgba g_menu_colors.white (= [230, 230, 230, 255]); z 100; shadow_offs (2, 2); shadow_rgba g_menu_colors.black (= [0, 0, 0, 255]); shadow |
| element | Type containerelement; id arrow1_container; parent msc_container; pos (450, 270); rot_angle -20 |
| element | Type SpriteElement; id arrow1; parent arrow1_container; texture controller_2p_arrow; pos (0, 0); dims (64, 128); just [left, top]; rgba [180, 80, 20, 255] |
| element | Type SpriteElement; id arrow1_shadow; parent arrow1_container; texture controller_2p_arrow; pos (-4, 8); dims (64, 128); just [left, top]; rgba g_menu_colors.black (= [0, 0, 0, 255]); alpha 0.75 |
| element | Type containerelement; id arrow2_container; parent msc_container; pos (705, 445); rot_angle -20 |
| element | Type SpriteElement; id arrow2; parent arrow2_container; texture controller_2p_arrow; pos (0, 0); dims (64, 128); just [left, top]; rgba [90, 50, 165, 255]; flip_v flip_h |
| element | Type SpriteElement; id arrow2_shadow; parent arrow2_container; texture controller_2p_arrow; pos (-4, 4); dims (64, 128); just [left, top]; rgba g_menu_colors.black (= [0, 0, 0, 255]); alpha 0.75; flip_v flip_h |

#### `cs_bounce_arrows`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id arrow1_container; pos ( <old_pos> + (15, 25) ); time 0.5; motion ease_out |
| DoScreenElementMorph | id arrow2_container; pos ( <old_pos> ); time 0.5; motion ease_out |
| DoScreenElementMorph | id arrow1_container; pos ( <old_pos> ); time 0.5; motion ease_in |
| DoScreenElementMorph | id arrow2_container; pos ( <old_pos> + (15, 25) ); time 0.5; motion ease_in |

#### `menu_select_controller_add_controllable_icon`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <controller_icon_id>; parent msc_container; texture c_texture (= controller_2p_controller_PS3); pos c_pos (= ( menu_select_controller_icon_positions [( <controller_index> + 2 )] . c )); dims (128, 256); just [center, center]; rgba <grey>; z_priority 10; rot_angle ( menu_select_controller_icon_rotations [<controller_index>] ); exclusive_device <controller_index> |
| SetScreenElementProps | id <id>; alpha 0 |

#### `fall_controller`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; pos hipos (= ( <pos> - (0, 720) )); alpha 1 |
| DoMorph | id <arg> id; pos ( <pos> + (0, 50) ); time 0.5; motion ease_in |
| DoMorph | id <arg> id; pos ( <pos> - (0, 25) ); rot_angle random_range (-10, 10); time 0.1; motion ease_out |
| DoMorph | id <arg> id; pos <pos>; rot_angle random_range (-5, 5); time 0.1; motion ease_in |

#### `grey_out_controller`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <controller_icon_id>; pos c_pos (= ( menu_select_controller_icon_positions [( <controller_index> + 2 )] . c )); scale 0.5; alpha 0.75; time 0.25; motion ease_in; relative_scale |
| SetScreenElementProps | id <controller_icon_id>; rgba grey (= [150, 150, 150, 255]) |

#### `light_up_controller`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <controller_icon_id>; rgba white (= [255, 255, 255, 255]) |
| RunScriptOnScreenElement | pos new_pos (= ( menu_select_controller_icon_positions [index (= 1)] . c )); scale 1.5; alpha 1 |

#### `controller_move_and_jiggle`

| Call | Values |
| --- | --- |
| DoMorph | pos <pos>; scale <scale>; alpha <alpha> relative_scale; time 0.25; motion ease_in |
| DoMorph | pos { (5, 0) relative }; time 0.1; motion ease_in |
| DoMorph | pos { (-10, 0) relative }; time 0.05 |
| DoMorph | pos { (5, 0) relative }; time 0.1; motion ease_out |

### menu_select_difficulty.qb


#### `create_select_difficulty_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (260, 235); scrollid scrolling_select_difficulty; vmenuid vmenu_select_difficulty; use_backdrop 0; spacing 20; exclusive_device 0 |
| SetScreenElementProps | id vmenu_select_difficulty; internal_just [left, top] |
| element | Type containerelement; id sd_container; parent root_window; pos (0, 0) |
| backdrop | texture Venue_BG |
| sprite | parent sd_container; pos (640, 0); dims (920, 720); just [center, top]; z 1; tex Difficulty_1p_BG |
| element | Type SpriteElement; id sd_white_p1; parent sd_container; texture white; pos ( g_sd_hilite_props [p1_diff_index (= 8)] . pos ); dims (285, 37); just [top, left]; rgba [171, 189, 177, 255]; alpha 0.9 |
| sprite | parent sd_container; pos (1150, 0); dims (180, 128); z 50; rot_angle 90; tex Toprockers_Tape_1 |
| sprite | parent sd_container; pos (1155, 3); dims (180, 128); rgba [0, 0, 0, 100]; z 49; rot_angle 90; tex Toprockers_Tape_1 |
| sprite | parent sd_container; pos (260, 550); dims (180, 128); z 50; rot_angle 90; tex Toprockers_Tape_2 |
| sprite | parent sd_container; pos (264, 555); dims (180, 128); rgba [0, 0, 0, 100]; z 49; rot_angle 90; tex Toprockers_Tape_2 |
| element | Type TextElement; id easy_title_text; parent vmenu_select_difficulty; font menu_font (= text_a6); Text "EASY"; just [left, top]; rgba [60, 35, 20, 255]; font_spacing 0 |
| element | Type TextElement; parent sd_container; font main_menu_font (= fontgrid_title_gh3); Text ( <diff_completion_text> [0] ); pos (465, 290); scale 0.5; just [right, center]; rgba [122, 98, 122, 255]; z_priority 100 |
| element | Type TextElement; id medium_title_text; parent vmenu_select_difficulty; font menu_font (= text_a6); Text "MEDIUM"; just [left, top]; rgba [60, 35, 20, 255]; font_spacing 0 |
| element | Type TextElement; parent sd_container; font main_menu_font (= fontgrid_title_gh3); Text ( <diff_completion_text> [1] ); pos (465, 360); scale 0.5; just [right, center]; rgba [122, 98, 122, 255]; z_priority 100 |
| element | Type TextElement; id hard_title_text; parent vmenu_select_difficulty; font menu_font (= text_a6); Text "HARD"; just [left, top]; rgba [60, 35, 20, 255]; font_spacing 0 |
| element | Type TextElement; parent sd_container; font main_menu_font (= fontgrid_title_gh3); Text ( <diff_completion_text> [2] ); pos (465, 430); scale 0.5; just [right, center]; rgba [122, 98, 122, 255]; z_priority 100 |
| element | Type TextElement; id expert_title_text; parent vmenu_select_difficulty; font menu_font (= text_a6); Text "EXPERT"; just [left, top]; rgba [60, 35, 20, 255]; font_spacing 0 |
| element | Type TextElement; parent sd_container; font main_menu_font (= fontgrid_title_gh3); Text ( <diff_completion_text> [3] ); pos (465, 500); scale 0.5; just [right, center]; rgba [122, 98, 122, 255]; z_priority 100 |
| element | Type SpriteElement; parent sd_container; texture select_diff_tex (= difficulty_title_it); pos (757, 491); dims (192, 192); just [center, center]; rgba [255, 255, 255, 255]; z_priority 80 |
| sprite | parent sd_container; pos (0, 0); dims (1280, 720); rgba [105, 56, 7, 160]; z 50; tex Instrument_2p_Overlay |

#### `create_mp_select_difficulty_menu`

| Call | Values |
| --- | --- |
| backdrop | texture Venue_BG |
| menu | font menu_font (= text_a6); menu_pos (240, 280); scrollid scrolling_select_difficulty; vmenuid vmenu_select_difficulty; use_backdrop 0; font_size 1; exclusive_device 0; no_focus 0 |
| menu | font menu_font (= text_a6); menu_pos (850, 280); scrollid scrolling_select_difficulty2; vmenuid vmenu_select_difficulty2; use_backdrop 0; font_size 1; exclusive_device 1; no_focus 0 |
| element | Type containerelement; id sd_container; parent root_window; pos (0, 0) |
| sprite | parent sd_container; pos (640, 0); dims (915, 720); just [center, top]; z 1; tex Difficulty_2p_BG |
| text | parent sd_container; font menu_font (= text_a6); Text "player"; pos (260, 160); scale 1; rgba [171, 189, 177, 255]; noshadow |
| SetScreenElementProps | id <id>; scale 1 |
| text | parent sd_container; font menu_font (= text_a6); Text "player"; pos (870, 160); scale 1; rgba [171, 189, 177, 255]; noshadow |
| SetScreenElementProps | id <id>; scale 1 |
| text | parent sd_container; font text_A11_Large; Text '1'; pos (320, 180); scale 1; rgba [171, 189, 177, 255]; noshadow |
| text | parent sd_container; font text_A11_Large; Text '2'; pos (930, 180); scale 1; rgba [171, 189, 177, 255]; noshadow |
| element | Type SpriteElement; id sd_white_p1; parent sd_container; texture white; pos ( g_sd_hilite_props [p1_diff_index (= 0)] . pos ); dims (215, 48); just [left, top]; rgba [171, 189, 177, 240]; alpha 0.9 |
| element | Type SpriteElement; id sd_white_p2; parent sd_container; texture white; pos ( g_sd_hilite_props [p2_diff_index (= 4)] . pos ); dims (215, 48); just [left, top]; rgba [171, 189, 177, 240]; alpha 0.9 |
| sprite | parent sd_container; pos (1150, 0); dims (212, 128); z 50; rot_angle 90; tex Toprockers_Tape_1 |
| sprite | parent sd_container; pos (1155, 3); dims (212, 128); rgba [0, 0, 0, 100]; z 49; rot_angle 90; tex Toprockers_Tape_1 |
| sprite | parent sd_container; pos (230, 550); dims (212, 128); z 50; rot_angle 90; tex Toprockers_Tape_2 |
| sprite | parent sd_container; pos (235, 553); dims (212, 128); rgba [0, 0, 0, 100]; z 49; rot_angle 90; tex Toprockers_Tape_2 |
| text | id sd_songs_completed_p1; parent sd_container; font text_a6; pos (635, 592); scale 0.75; just [center, center]; rgba [220, 180, 90, 255]; z 15; rot 0; noshadow |
| text | id sd_combined_diff_text; parent sd_container; font text_a6; pos (640, 500); scale 1.25; just [center, center]; rgba [200, 160, 70, 255]; z 15; noshadow |
| element | Type TextElement; parent vmenu_select_difficulty; font menu_font (= text_a6); Text "EASY"; just [left, top]; rgba [60, 35, 20, 255]; exclusive_device 0 |
| element | Type TextElement; parent vmenu_select_difficulty; font menu_font (= text_a6); Text "MEDIUM"; just [left, top]; rgba [60, 35, 20, 255]; exclusive_device 0 |
| element | Type TextElement; parent vmenu_select_difficulty; font menu_font (= text_a6); Text "HARD"; just [left, top]; rgba [60, 35, 20, 255]; exclusive_device 0 |
| element | Type TextElement; parent vmenu_select_difficulty; font menu_font (= text_a6); Text "EXPERT"; just [left, top]; rgba [60, 35, 20, 255]; exclusive_device 0 |
| element | Type TextElement; parent vmenu_select_difficulty2; font menu_font (= text_a6); Text "EASY"; just [left, top]; rgba [60, 35, 20, 255]; exclusive_device 1 |
| element | Type TextElement; parent vmenu_select_difficulty2; font menu_font (= text_a6); Text "MEDIUM"; just [left, top]; rgba [60, 35, 20, 255]; exclusive_device 1 |
| element | Type TextElement; parent vmenu_select_difficulty2; font menu_font (= text_a6); Text "HARD"; just [left, top]; rgba [60, 35, 20, 255]; exclusive_device 1 |
| element | Type TextElement; id elxpert_title_text; parent vmenu_select_difficulty2; font menu_font (= text_a6); Text "EXPERT"; just [left, top]; rgba [60, 35, 20, 255]; exclusive_device 1 |
| sprite | parent sd_container; pos (0, 0); dims (1280, 720); rgba [105, 56, 7, 160]; z 50; tex Instrument_2p_Overlay |
| element | Type SpriteElement; parent sd_container; texture select_diff_tex (= difficulty_title_it); pos (640, 491); dims (160, 160); just [center, center]; rgba [255, 255, 255, 255]; z_priority 80 |

#### `sd_highlight_menuitem`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | pos ( g_sd_hilite_props [<index>] . pos ); time 0.05; player <player> |
| RunScriptOnScreenElement | pos ( g_sd_hilite_props [<index>] . pos ); time 0.05; player <player> |
| SetScreenElementProps | id sd_combined_diff_text; Text difficulty_text (= ( <difficulty_text> + "!" )); scale 1 |
| SetScreenElementProps | id sd_songs_completed_p1; Text ( <diff_completion_text> [difficulty_index (= min (= menu_select_difficulty_p1_difficulty_index (= 0)))] ) |
| SetScreenElementProps | id sd_songs_completed_p1; scale 0.75 |

#### `sd_create_score_balancing_notice`

| Call | Values |
| --- | --- |
| element | Type containerelement; id score_balancing_container; parent sd_container; pos (0, 0) |
| element | Type SpriteElement; id score_balancing_text_bg; parent score_balancing_container; texture Control_pill_body; pos (640, 556); just [center, center]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); z_priority 20 |
| element | Type TextElement; parent score_balancing_container; font text_a6; Text <score_balancing_text>; pos (640, 559); scale (0.45000002, 0.6); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 21 |
| element | Type SpriteElement; parent score_balancing_container; texture Control_pill_end; pos ( pos (= (640, 556)) - <width> * (0.5, 0) ); just [right, center]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); z_priority 20; flip_v |
| element | Type SpriteElement; parent score_balancing_container; texture Control_pill_end; pos ( pos (= (640, 556)) + <width> * (0.5, 0) ); just [left, center]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); z_priority 20 |

#### `temp_selected_difficulty`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id vmenu_select_difficulty disable_pad_handling |
| SetScreenElementProps | id vmenu_select_difficulty2 disable_pad_handling |

#### `menu_sd_back_up`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id vmenu_select_difficulty enable_pad_handling |
| SetScreenElementProps | id vmenu_select_difficulty2 enable_pad_handling |

#### `menu_sd_move_highlight`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <hilight_container>; pos <pos>; time <time> |
| DoScreenElementMorph | id <hilight_container>; pos <pos> |

### menu_select_practice_mode.qb


#### `create_select_practice_mode_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id spm_container; parent root_window; pos (0, 0); exclusive_device 0 |
| backdrop | texture Venue_BG |
| sprite | id spm_poster; parent spm_container; texture practice_poster_2; pos (640, 340); dims (600, 600); just [center, center]; rot_angle -5 |
| sprite | parent spm_container; pos (710, 240); dims (192, 75); just [center, center]; rgba [0, 0, 0, 255]; z 5; rot_angle -5; tex practice_typebar_1 |
| sprite | parent spm_container; pos (555, 320); dims (220, 75); just [center, center]; rgba [0, 0, 0, 255]; z 5; rot_angle -5; tex practice_typebar_2 |
| sprite | parent spm_container; pos (775, 60); dims (160, 64); just [center, center]; z 7; rot_angle -20; tex Tape_H_02 |
| sprite | parent <id>; pos (5, 5); rgba [0, 0, 0, 128]; z 6; tex Tape_H_02 |
| sprite | parent spm_container; pos (500, 640); dims (160, 64); just [center, center]; z 7; rot_angle 20; tex Tape_H_02; flip_v |
| sprite | parent <id>; pos (5, 5); rgba [0, 0, 0, 128]; z 6; tex Tape_H_02 |
| sprite | parent spm_container; pos (430, 120); dims (160, 96); just [center, center]; z 7; rot_angle 280; tex tape_V_02 |
| sprite | parent <id>; pos (-5, 5); rgba [0, 0, 0, 128]; z 6; tex tape_V_02 |
| element | Type TextElement; id tutorials_text; parent spm_container; font text_a6; Text tutorial_text (= "tutorials*"); pos (555, 320); scale 0.7; just [center, center]; z_priority 10; rot_angle -5 |
| text | id practice_text; parent spm_container; font text_a6; Text 'practice'; pos (710, 245); scale 0.7; just [center, center]; z 10; rot -5 |
| text | parent spm_container; font text_a11; Text 'Select training mode'; pos (655, 540); just [center, center]; rgba [255, 195, 20, 255]; z 10; rot -5; noshadow |

#### `update_training_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id spm_poster; texture practice_poster_1 |
| SetScreenElementProps | id tutorials_text; scale 0.75; rgba [150, 140, 200, 255] |
| SetScreenElementProps | id practice_text; scale 0.6; rgba [145, 145, 145, 255] |
| SetScreenElementProps | id spm_poster; texture practice_poster_2 |
| SetScreenElementProps | id tutorials_text; scale 0.6; rgba [145, 145, 145, 255] |
| SetScreenElementProps | id practice_text; scale 0.75; rgba [220, 25, 30, 255] |

#### `practice_mode_footnote`

| Call | Values |
| --- | --- |
| element | Type containerelement; id footnote_overlay; parent spm_container; pos (0, 0); just [left, top]; alpha 0 |
| element | Type containerelement; id practice_mode_footer; parent footnote_overlay; pos (640, 645); just [center, bottom]; alpha 1; z_priority 1000 |
| element | Type containerelement; id footer_gradient; parent practice_mode_footer; pos (0, -17); just [center, bottom]; alpha 1; z_priority 1000; rot_angle 90 |
| element | Type SpriteElement; parent footer_gradient; texture gradient_128; pos (0, 0); dims (33, 600); just [center, bottom]; rgba [0, 0, 0, 100]; alpha 1 |
| element | Type SpriteElement; parent footer_gradient; texture gradient_128; pos (0, 0); dims (33, 600); just [center, top]; rgba [20, 0, 10, 100]; alpha 1; flip_h |
| element | Type TextElement; id practice_mode_footer_text; parent practice_mode_footer; font text_a11; Text "*CONNECT A GUITAR HERO® GUITAR CONTROLLER TO ACCESS TUTORIALS"; pos (0, -2); scale (0.7, 0.6); just [center, bottom]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); alpha 1; z_priority 1002; shadow_offs (1, 1); shadow_rgba [0, 0, 0, 255]; font_spacing 0.8; shadow |
| SetScreenElementProps | id practice_mode_footer_text; Text <Text> |
| DoScreenElementMorph | id footnote_overlay; alpha 1; time 0.25 |
| RunScriptOnScreenElement | id practice_mode_footer_text alert_footnote |
| DoScreenElementMorph | id footnote_overlay; alpha 0; time 0.25 |

#### `alert_footnote`

| Call | Values |
| --- | --- |
| DoMorph | alpha 0.5; time 0.05 |
| DoMorph | alpha 1; time 0.05 |

### menu_setlist.qb


#### `display_as_made_famous_by`

| Call | Values |
| --- | --- |
| element | Type containerelement; id setlist_original_artist; parent root_window; alpha 0; rot_angle <rot_angle> |
| sprite | parent setlist_original_artist; pos <pos>; dims (130, 50); just [center, top]; rgba [0, 0, 0, 255]; z 500; tex white |
| sprite | parent setlist_original_artist; pos ( <pos> + (0, 25) ); dims (130, 25); just [center, top]; rgba [223, 223, 223, 255]; z 501; tex white |
| text | parent setlist_original_artist; font text_a3; Text "AS MADE"; pos ( <pos> ); scale (0.8, 0.5); just [center, top]; rgba [223, 223, 223, 255]; z 502; noshadow |
| text | parent setlist_original_artist; font text_a3; Text "FAMOUS BY"; pos ( <pos> + (0, 25) ); scale (0.72499996, 0.5); just [center, top]; rgba [0, 0, 0, 255]; z 502; noshadow |
| DoScreenElementMorph | id setlist_original_artist; alpha 1; time <time> |

#### `set_song_icon`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id sl_clipart; texture song_icon (= setlist_icon_generic) |
| DoScreenElementMorph | id sl_clipart; alpha 1; rot_angle mini_rot (= random_range (0, 8)); time 0.25 |
| SetScreenElementProps | id sl_clipart_shadow; texture song_icon (= setlist_icon_generic) |
| DoScreenElementMorph | id sl_clipart_shadow; alpha 1; rot_angle mini_rot (= random_range (0, 8)); time 0.25 |
| SetScreenElementProps | id sl_clip; rot_angle rot_clip_b (= ( rot_clip_a (= <rot_angle>) + 10 )) |
| DoScreenElementMorph | id sl_clip; alpha 1; rot_angle rot_clip_a (= <rot_angle>); time 0.25 |

#### `clear_setlist_clip_and_art`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id sl_clipart; alpha 0 |
| SetScreenElementProps | id sl_clipart_shadow; alpha 0 |
| SetScreenElementProps | id sl_clip; alpha 0 |

#### `displaySprite`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id <id>; parent <parent>; texture <tex>; pos <pos>; dims <dims>; scale <scale> rot_struct (= { }); just <just>; internal_just <internal_just>; rgba <rgba>; alpha <alpha>; z_priority <z>; blend <blendmode> |

#### `displayText`

| Call | Values |
| --- | --- |
| element | Type TextElement; id <id>; parent <parent>; font <font>; Text <Text>; pos <pos>; scale <scale>; just <just>; rgba <rgba>; z_priority <z>; rot_angle <rot>; font_spacing <font_spacing> |

#### `create_setlist_scrolling_menu`

| Call | Values |
| --- | --- |
| menu | z -1; focus_color black; unfocus_color dk_violet_grey; scrollid scrolling_setlist; vmenuid vmenu_setlist; tierlist g_gh3_setlist (= null); use_backdrop 0; on_choose setlist_choose_song; on_right setlist_debug_completesong; on_l3 setlist_debug_unlockall; on_left nullscript; exclusive_device 0; no_focus 1; no_wrap |

#### `setlist_scroll`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <textid> no_shadow |
| SetScreenElementProps | id sl_clipart; pos ( <pos> - (0, 80) ) |
| SetScreenElementProps | id sl_clipart_shadow; pos ( <pos> - (0, 80) ) |
| SetScreenElementProps | id sl_clip; pos ( <pos> - (0, 80) ) |
| SetScreenElementProps | id sl_highlight; pos ( <pos> - (0, 80) ) |
| SetScreenElementProps | id sl_clipart; pos ( <pos> + (0, 80) ) |
| SetScreenElementProps | id sl_clipart_shadow; pos ( <pos> + (0, 80) ) |
| SetScreenElementProps | id sl_clip; pos ( <pos> + (0, 80) ) |
| SetScreenElementProps | id sl_highlight; pos ( <pos> + (0, 80) ) |
| SetScreenElementProps | id <textid> shadow |
| SetScreenElementProps | id scrolling_setlist; pos <setlist_begin_text> |
| SetScreenElementProps | id scrolling_setlist; pos <setlist_begin_text> |
| SetScreenElementProps | id setlist_menu; pos <setlist_background_pos> |
| SetScreenElementProps | id setlist_bg_container; pos <setlist_background_pos> |
| SetScreenElementProps | id setlist_loops_menu; pos <setlist_background_pos> |
| SetScreenElementProps | id sl_clip; rot_angle 0 |
| SetScreenElementProps | id sl_clip; rot_angle <rot> |
| sprite | parent setlist_menu; pos <setlist_background_loop_pos>; dims (1280, 1308); z 3.1; tex Setlist_BG_Loop |
| sprite | parent setlist_loops_menu; pos <setlist_page1_loop_pos>; dims <setlist_page1_dims>; z <setlist_page1_z>; tex Setlist_Page1_Loop |
| sprite | parent setlist_loops_menu; pos <setlist_page2_pos>; dims <setlist_page2_dims>; z <setlist_page2_z>; tex Setlist_Page2_Loop |
| sprite | parent setlist_menu; pos (0, 0); dims (896, 16); z 0.1 |
| sprite | parent setlist_menu; pos (0, 0); dims (896, 16); z 0.1 |

#### `setlist_footnote`

| Call | Values |
| --- | --- |
| element | Type containerelement; id setlist_overlay; parent root_window; pos (0, 0); just [left, top]; alpha <alpha> |
| element | Type containerelement; id setlist_footer; parent setlist_overlay; pos (640, 645); just [center, bottom]; alpha 1; z_priority 1000 |
| element | Type containerelement; id footer_gradient; parent setlist_footer; pos (0, -17); just [center, bottom]; alpha 1; z_priority 1000; rot_angle 90 |
| element | Type SpriteElement; parent footer_gradient; texture gradient_128; pos (0, 0); dims (33, 600); just [center, bottom]; rgba [0, 0, 0, 100]; alpha 1 |
| element | Type SpriteElement; parent footer_gradient; texture gradient_128; pos (0, 0); dims (33, 600); just [center, top]; rgba [20, 0, 10, 100]; alpha 1; flip_h |
| element | Type TextElement; id setlist_footer_text; parent setlist_footer; font text_a11; Text "*COVER OF LISTED BAND'S HIT"; pos (0, -1); scale (0.7, 0.6); just [center, bottom]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); alpha 1; z_priority 1002; shadow_offs (1, 1); shadow_rgba [0, 0, 0, 255]; font_spacing 0.8; shadow |
| SetScreenElementProps | id setlist_footer_text; Text <Text> |
| DoScreenElementMorph | id setlist_overlay; alpha 1; time 0.25 |
| SetScreenElementProps | id setlist_footer_text; Text "*COVER OF LISTED BAND'S HIT" |
| DoScreenElementMorph | id setlist_overlay; alpha 0.85; time 0.25 |

#### `setlist_display_random_bg_image`

| Call | Values |
| --- | --- |
| sprite | parent setlist_bg_container; pos imagepos (= ( ( setlist_random_images_highest_num * (0, 300) ) + ( (0, 1) * <randdown> ) + loffset (= ( setlist_random_bg_images [<randimage>] . loffset )) )); dims (512, 512); z 2; rot_angle <randrot>; blendmode subtract |
| sprite | parent setlist_bg_container; pos imagepos (= ( ( setlist_random_images_highest_num * (0, 300) ) + ( (0, 1) * <randdown> ) + loffset (= ( setlist_random_bg_images [<randimage>] . loffset )) )); dims (512, 512); z 2; rot_angle <randrot>; blendmode subtract |
| sprite | parent setlist_bg_container; pos imagepos (= ( ( setlist_random_images_highest_num * (0, 300) ) + ( (0, 1) * <randdown> ) + loffset (= ( setlist_random_bg_images [<randimage>] . loffset )) )); dims (512, 512); z 2; rot_angle <randrot>; blendmode subtract |
| sprite | parent setlist_bg_container; pos imagepos (= ( ( setlist_random_images_highest_num * (0, 300) ) + ( (0, 1) * <randdown> ) + loffset (= ( setlist_random_bg_images [<randimage>] . loffset )) )); dims mydims (= ( setlist_random_bg_images [<randimage>] . dims )); just just (= [center, center]); z z_priority (= 6) imageflag (= { flip_v }); rot_angle <randrot> |
| sprite | parent setlist_bg_container; pos imagepos (= ( ( setlist_random_images_highest_num * (0, 300) ) + ( (0, 1) * <randdown> ) + loffset (= ( setlist_random_bg_images [<randimage>] . loffset )) )); dims mydims (= ( setlist_random_bg_images [<randimage>] . dims )); just just (= [center, center]); z z_priority (= 6) imageflag (= { flip_v }); rot_angle <randrot> |

#### `change_tab`

| Call | Values |
| --- | --- |
| element | Type containerelement; id setlist_loops_menu; parent root_window; pos (0, 0); just [left, top] |
| sprite | parent setlist_loops_menu; pos <setlist_page1_loop_pos>; dims <setlist_page1_dims>; z <setlist_page1_z>; tex Setlist_Page1_Loop |
| sprite | parent setlist_loops_menu; pos <setlist_page1_loop_pos>; dims <setlist_page1_dims>; z <setlist_page1_z>; tex Setlist_Page1_Loop |
| sprite | parent setlist_loops_menu; pos (240, 603); dims (819, 666); z 0; tex Setlist_Page2_Loop |
| SetScreenElementProps | id setlist_bg_container; pos (0, 0) |
| SetScreenElementProps | id sl_page2_head; z_priority <setlist_page2_z> |
| SetScreenElementProps | id sl_page1_head; z_priority <setlist_page1_z> |

#### `create_sl_assets`

| Call | Values |
| --- | --- |
| element | Type containerelement; id setlist_menu; parent root_window; pos (0, 0); just [left, top] |
| element | Type windowelement; id setlist_scroll_text_window; parent setlist_menu; pos (400, 465); dims (430, 3240) |
| element | Type containerelement; id setlist_bg_container; parent root_window; pos (0, 0); just [left, top] |
| sprite | id sl_bg_head; parent setlist_menu; pos (0, 0); dims (1280, 676); z 3.1; tex Setlist_BG_Head |
| sprite | id sl_bg_loop; parent setlist_menu; pos <setlist_background_loop_pos>; dims (1280, 1352); z 3.1; tex Setlist_BG_Loop |
| sprite | parent setlist_menu; pos (850, -70); dims (640, 768); alpha 0.15; z 3.175; rot_angle 10; tex Setlist_Shoeprint; blendmode subtract; flip_v |
| sprite | id sl_page2_head; parent setlist_menu; pos <setlist_page2_pos>; dims (819, 553); z <setlist_page2_z>; tex Setlist_Page2_Head |
| sprite | id sl_page1_head; parent setlist_menu; pos (160, 0); dims (922, 768); z <setlist_page1_z>; tex Setlist_Page1_Head; flip_h |
| sprite | parent setlist_menu; pos (320, 12); dims (8, 6400); z 0.1; tex Setlist_Page1_Line_Red |
| sprite | id sl_page1_head_lines; parent setlist_menu; pos (176, 64); dims (896, 320); z 0.1; tex Setlist_Page1_Head_Lines |
| sprite | parent setlist_menu; pos (176, 420); dims (878, 16); z 0.1 |
| sprite | parent setlist_menu; pos (176, 460); dims (878, 16); z 0.1 |
| element | Type SpriteElement; id sl_page1_title; parent setlist_menu; texture setlist_header_tex (= Setlist_Page1_Title_it); pos (330, 220); dims (512, 128); just [top, left]; rgba [100, 230, 255, 255]; alpha 0.7; z_priority 0.2; rot_angle 0; blend subtract |
| text | id sl_text_1; parent setlist_menu; Text <uppercasestring>; pos (300, 383); scale (1, 1); rgba g_menu_colors.pink (= [170, 80, 115, 255]); z setlist_text_z noshadow |
| element | Type TextElement; id sl_text_1; parent setlist_menu; font text_a10; Text 'The Vault'; pos (330, 220); scale 2; just [left, top]; rgba [50, 30, 20, 255]; z_priority <setlist_text_z> |
| sprite | parent setlist_menu; pos (320, 216); dims (8, 6400); z -0.2; tex Setlist_Page1_Line_Red |
| text | parent setlist_menu; Text <uppercasestring>; pos (300, 547); scale (1, 1); rgba g_menu_colors.pink (= [170, 80, 115, 255]); z setlist_text_z noshadow |
| element | Type TextElement; id <textid>; parent setlist_menu; font text_a5; Text <song_title>; pos (340, 597); scale (0.85, 0.85); just [left, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); z_priority 4.1; shadow_offs (1, 1); shadow_rgba [0, 0, 0, 255]; font_spacing 0.5; no_shadow |
| element | Type SpriteElement; parent setlist_menu; texture star (= random:((1, 1, 1), (8, 24, 40)) ( setlist_loop_stars [0] ) jump:35 ( setlist_loop_stars [1] ) jump:15 ( setlist_loop_stars [2] )); pos (985, 607); scale 0.9; just [center, center]; rgba [200, 220, 233, 255]; z_priority 4.1; rot_angle ( random_range (-20, 20) ) |
| element | Type TextElement; parent setlist_menu; font text_a5; Text <score_text>; pos (1000, 637); scale (0.75, 0.75); just [right, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); alpha 0.8; z_priority 4.1; noshadow |
| element | Type TextElement; id <artistid>; parent setlist_menu; font text_a5; Text song_artist (= <uppercasestring>); pos (400, 637); scale (0.6, 0.6); just [top, left]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); alpha 0.5; z_priority 4.1; font_spacing 1 |
| element | Type TextElement; id empty_bonus_song_title; parent setlist_menu; font text_a5; Text "(You haven't purchased any songs yet)"; pos (650, 470); scale 1; just [center, center]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); z_priority 50; font_spacing 1 |
| element | Type TextElement; parent setlist_menu; font text_a5; Text <completeText>; pos (640, 715); scale (0.6, 0.6); just [center, top]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z_priority 4.1 |
| text | parent setlist_menu; Text <total_score_text>; pos (640, 797); scale 0.7; just [center, top]; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]); z 4.1; noshadow |
| SetScreenElementProps | id id_song0 shadow |
| element | Type containerelement; id sl_fixed; parent root_window; pos (0, 0); just [left, top] |
| sprite | id sl_clipart; parent sl_fixed; pos (160, 390); dims (160, 160); rgba [200, 200, 200, 255]; z 4.2 |
| sprite | id sl_clipart_shadow; parent sl_fixed; pos (163, 393); dims (160, 160); rgba [0, 0, 0, 128]; z 4.1 |
| sprite | id sl_clip; parent sl_fixed; pos (175, 440); dims (141, 102); just [-0.5, -0.9]; z 4.2999999; tex Setlist_Clip |
| element | Type SpriteElement; id sl_highlight; parent sl_fixed; texture white; pos (326, 428); dims (710, 80); just [left, top]; rgba [200, 185, 95, 110]; z_priority 4 |
| element | Type SpriteElement; id sl_highlight; parent sl_fixed; texture white; pos (326, 428); dims (710, 80); just [left, top]; rgba [255, 250, 250, 200]; z_priority 4 |
| sprite | id sl_overshadow; parent root_window; pos (0, 0); dims (1280, 720); rgba [105, 65, 7, 160]; z 5; tex Setlist_Overshadow |

#### `setlist_menu_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <id>; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]) |
| SetScreenElementProps | id <id>; rgba g_menu_colors.dk_violet_grey (= [110, 100, 120, 255]) |

#### `setlist_show_helperbar`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent setlist_menu; font buttonsxenon; Text ( buttons_text (= ["\b7" "\b6" "\b8"]) [i (= 0)] ); pos button_text_pos (= ( setlist_button_positions (= [(580, 90) (260, 65)]) [i (= 0)] )); scale 1; just [left, top]; rgba [128, 128, 128, 255]; z_priority 50 |
| element | Type TextElement; parent setlist_menu; font text_a5; Text ( tabs_text (= ["setlist" "the, Vault"]) [i (= 0)] ); pos tab_text_pos (= ( setlist_text_positions (= [(300, 70) (624, 102)]) [i (= 0)] )); scale 1; just [left, top]; rgba [0, 0, 0, 255]; z_priority 50 |

### menu_song_ended.qb


#### `create_song_ended_menu`

| Call | Values |
| --- | --- |
| menu | menu_pos (640, 453); scrollid song_ended_scrolling_menu; vmenuid song_ended_vmenu; use_backdrop 0; spacing -55; exclusive_device 0 |
| SetScreenElementProps | id song_ended_vmenu; internal_just [center, center] |
| element | Type containerelement; id song_ended_static_text_container; parent root_window; pos (0, 0); internal_just [center, center]; z_priority 2 |
| sprite | parent song_ended_static_text_container; pos (416, 100); dims (224, 224); z 10000; tex Dialog_Title_BG flip_v |
| sprite | parent song_ended_static_text_container; pos (640, 100); dims (224, 224); z 10000; tex Dialog_Title_BG |
| element | Type TextElement; parent song_ended_static_text_container; font menu_font (= fontgrid_title_gh3); Text "SONG ENDED"; pos { song_ended_off (= (640, 217)) relative }; scale 1.2; just [center, center]; rgba [223, 223, 223, 255]; z_priority 10000.1; shadow_offs (3, 3); shadow_rgba [0, 0, 0, 255]; shadow |
| sprite | id hi_right; parent song_ended_static_text_container; pos (770, 533); scale (1, 1); just [left, center]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z 10000.3; tex Dialog_Highlight |
| sprite | id hi_left; parent song_ended_static_text_container; pos (500, 533); scale (1, 1); just [right, center]; rgba g_menu_colors.pink (= [170, 80, 115, 255]); z 10000.3; tex Dialog_Highlight flip_v |
| sprite | parent song_ended_static_text_container; pos (460, 478); dims (360, 68); z 10000; tex Dialog_BG |
| sprite | parent song_ended_static_text_container; pos (460, 546); dims (360, 68); z 10000; tex Dialog_BG flip_h |
| element | Type containerelement; parent song_ended_vmenu; dims (0, 100) |
| element | Type TextElement; id song_ended_new_song_text; parent <id>; font menu_font (= fontgrid_title_gh3); Text "NEW SONG"; scale (0.9, 1); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000.1 |
| element | Type containerelement; parent song_ended_vmenu; dims (0, 100) |
| element | Type TextElement; id song_ended_main_menu_text; parent <id>; font menu_font (= fontgrid_title_gh3); Text "MAIN MENU"; scale (0.9, 1); just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 10000.1 |

#### `menu_se_retry_highlight_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos ( (635, 480) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 480) + <width> * (0.5, 0) ) |

#### `menu_se_newsong_highlight_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos ( (635, 520) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 520) + <width> * (0.5, 0) ) |

#### `menu_se_quit_highlight_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id hi_left; pos ( (635, 565) - <width> * (0.5, 0) ); flip_v |
| SetScreenElementProps | id hi_right; pos ( (645, 565) + <width> * (0.5, 0) ) |

### menu_store.qb


#### `create_store_window_frame`

| Call | Values |
| --- | --- |
| element | Type containerelement; id store_frame_container; parent root_window |
| element | Type SpriteElement; parent store_frame_container; texture store_frame_bottom_bg; pos (895, 531); dims (225, 128); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority ( <z> + 50 ) |
| element | Type containerelement; id store_hilite_container; parent store_frame_container; pos <hilite_pos> |
| element | Type SpriteElement; parent store_hilite_container; texture hilite_bar_01; dims ( <hilite_dims> + (0, 10) ); just [center, center]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z_priority ( <z> + 3 ) |
| element | Type SpriteElement; parent store_hilite_container; texture character_hub_hilite_bookend; pos ( <hilite_dims> . (1, 0) * (0.5, 0) - <hilite_off> ); dims (40, 50); just [left, center]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z_priority ( <z> + 2 ) |
| element | Type SpriteElement; parent store_hilite_container; texture character_hub_hilite_bookend; pos ( ( <hilite_dims> . (-1, 0) * (0.5, 0) ) + <hilite_off> ); dims (40, 50); just [right, center]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z_priority ( <z> + 2 ); flip_v |
| element | Type SpriteElement; id frame_header_01; parent store_frame_container; texture window_header_01; pos (895, 125); just [center, bottom]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority <z> |
| element | Type SpriteElement; parent store_frame_container; texture Char_Select_Frame_BG; pos box_pos (= ( pos (= (0, 0) dims = (128, 128) hilite_pos = (0, 0) hilite_off = (0, 0) hilite_dims = (125, 10) frame_rgba = ( ( g_menu_colors ) . frame_rgba ) z = 10) - ( <dims> . (0, 1) ) * (0, 0.5) + (-5, 90) )); dims box_dims (= ( ( <dims> . (1, 0) * (1, 0) ) + (0, 128) )); just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority ( <z> + 3 ) |

#### `create_store_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_cash_text; pos (892, 517) |
| menu | z 50; menu_pos (897, 180); focus_color pink; unfocus_color dk_violet_grey; scrollid ms_scroll; vmenuid ms_vmenu |
| element | Type containerelement; id store_guitars; parent ms_vmenu |
| element | id store_guitars_text; parent store_guitars; Text "GUITARS"; text_params (= { Type = TextElement font = ( store_menu_font ) scale = ( ( text_x_scale (= 1) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( menu_unfocus_color ) no_shadow }) |
| element | Type containerelement; id store_finishes; parent ms_vmenu |
| element | id store_finishes_text; parent store_finishes; Text "FINISHES"; pos (0, 45); text_params (= { Type = TextElement font = ( store_menu_font ) scale = ( ( text_x_scale (= 1) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( menu_unfocus_color ) no_shadow }) |
| element | Type containerelement; id store_songs; parent ms_vmenu |
| element | id store_songs_text; parent store_songs; Text "SONGS"; pos (0, 90); text_params (= { Type = TextElement font = ( store_menu_font ) scale = ( ( text_x_scale (= 1) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( menu_unfocus_color ) no_shadow }) |
| element | Type containerelement; id store_characters; parent ms_vmenu |
| element | id store_characters_text; parent store_characters; Text "CHARACTERS"; pos (0, 135); text_params (= { Type = TextElement font = ( store_menu_font ) scale = ( ( text_x_scale (= 1) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( menu_unfocus_color ) no_shadow }) |
| element | Type containerelement; id store_outfits; parent ms_vmenu |
| element | id store_outfits_text; parent store_outfits; Text "OUTFITS"; pos (0, 180); text_params (= { Type = TextElement font = ( store_menu_font ) scale = ( ( text_x_scale (= 1) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( menu_unfocus_color ) no_shadow }) |
| element | Type containerelement; id store_styles; parent ms_vmenu |
| element | id store_styles_text; parent store_styles; Text "STYLES"; pos (0, 225); text_params (= { Type = TextElement font = ( store_menu_font ) scale = ( ( text_x_scale (= 1) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( menu_unfocus_color ) no_shadow }) |
| element | Type containerelement; id store_videos; parent ms_vmenu |
| element | id store_videos_text; parent store_videos; Text "VIDEOS"; pos (0, 270); text_params (= { Type = TextElement font = ( store_menu_font ) scale = ( ( text_x_scale (= 1) * (1, 0) ) + ( text_y_scale (= 1) * (0, 1) ) ) rgba = ( menu_unfocus_color ) no_shadow }) |

#### `menu_store_focus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <text_id>; rgba menu_focus_color (= [170, 80, 115, 255]); time 0 |
| DoMorph | id store_hilite_container; pos <hilite_pos>; time 0.05; motion ease_out |

#### `menu_store_unfocus`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <text_id>; rgba menu_unfocus_color (= [135, 100, 60, 255]); time 0.11 |

#### `setup_store_hub`

| Call | Values |
| --- | --- |
| element | Type containerelement; id store_container; parent root_window; pos (0, 0); just [left, top] |
| element | Type TextElement; id store_cash_text; parent store_container; font text_a4; Text ""; pos <cash_pos>; just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 61; shadow_offs (2, 2); shadow_rgba g_menu_colors.black (= [0, 0, 0, 255]); shadow |

#### `store_update_band_cash`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_cash_text; Text ( <user_cash_amount> ) |

#### `create_store_songs_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_cash_text; pos (892, 517) |
| element | Type containerelement; id select_guitar_container; parent root_window; pos (893, -100) |
| element | Type containerelement; id store_songs_container; parent root_window; pos (900, 210) |
| element | Type windowelement; id store_info_scroll_window; parent root_window; pos (780, 300); dims (300, 200) |
| menu | scrollid ss_scroll; vmenuid ss_vmenu |
| element | id store_songs_menu_holder; Text ""; text_params (= { parent = ss_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) |
| element | Type TextElement; id store_song_artist; parent store_songs_container; font store_menu_font (= fontgrid_title_gh3); Text ""; pos (-5, -52); scale 1; just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z_priority ( text_params (= { parent = ss_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) . z_priority ); shadow_offs (2, 2); shadow_rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); shadow |
| element | Type textblockelement; id store_song_title; parent store_songs_container; font text_a6; Text ""; pos (-5, 36); dims (380, 180); scale 0.6; just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority ( text_params (= { parent = ss_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) . z_priority ) |
| element | Type SpriteElement; id store_songs_album_frame; parent store_songs_container; texture store_song_record_frame; pos (-505, 127); dims (300, 295); just [center, center]; z_priority 1 |
| element | Type SpriteElement; id store_songs_album_cover; parent store_songs_container; pos (-512, 128); just [center, center]; z_priority 1 |
| element | Type SpriteElement; parent store_songs_container; texture Char_Select_Hilite1; pos (-460, 128); dims (730, 500); rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority 0 |
| element | Type SpriteElement; id store_songs_album_45; parent store_songs_container; texture store_song_45; pos (-380, 128); z_priority 1 |
| RunScriptOnScreenElement | id store_songs_album_45 rotate_element_360; params { id = store_songs_album_45 time = 2 } |

#### `store_scroll_info`

| Call | Values |
| --- | --- |
| element | Type textblockelement; id store_info_block_text_id; parent <parent>; font text_a5; Text <info_block_text>; pos (0, 0); dims <dims>; scale (0.58, 0.6); just [left, top]; internal_just [left, top]; rgba g_menu_colors.md_violet_grey (= [190, 180, 200, 255]); z_priority <z>; line_spacing 1.25 |
| DoScreenElementMorph | id this_id (= <id>); pos end_pos (= ( <height> * (0, -1.5) )); time <scroll_time> |
| SetScreenElementProps | id this_id (= <id>); pos (0, 0) |

#### `set_store_song_title`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_song_title; Text ( <song_title> ) |
| SetScreenElementProps | id store_song_artist; Text ( song_artist (= <uppercasestring>) ) |

#### `store_songs_left`

| Call | Values |
| --- | --- |
| DoMorph | id store_songs_album_45; rot_angle random_range (180, -30) |
| RunScriptOnScreenElement | id store_songs_album_45 rotate_element_360; params { id = store_songs_album_45 time = 2 element_angle = -360 } |

#### `store_songs_right`

| Call | Values |
| --- | --- |
| DoMorph | id store_songs_album_45; rot_angle random_range (30, 180) |
| RunScriptOnScreenElement | id store_songs_album_45 rotate_element_360; params { id = store_songs_album_45 time = 2 } |

#### `create_store_character_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_cash_text; pos (892, 517) |
| element | Type containerelement; id select_guitar_container; parent root_window; pos (893, -100) |
| element | Type windowelement; id store_info_scroll_window; parent root_window; pos <store_window_pos>; dims <store_window_dims> |
| element | Type containerelement; id name_text_container; parent root_window; pos (896, 128); just [center, top] |
| element | Type TextElement; id character_name_text; parent name_text_container; font text_a4; Text "empty"; just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z_priority 50; shadow_offs (2, 2); shadow_rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); shadow |
| element | Type containerelement; id Dummy_container; parent root_window; pos (894, 160) |
| element | Type TextElement; id cs_text_field_2; parent Dummy_container; font text_a4; scale 0.6; just [center, center]; rgba ( ( g_menu_colors ) . grey45 ); z_priority 50; no_shadow |

#### `store_show_character`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id character_name_text; Text outfit_name (= <uppercasestring>) |
| SetScreenElementProps | id cs_text_field_2; Text character_outfit_name (= <uppercasestring>) |
| SetScreenElementProps | id character_name_text; Text fullname (= <uppercasestring>) |
| SetScreenElementProps | id cs_text_field_2; Text character_outfit_name (= <uppercasestring>) |
| SetScreenElementProps | id character_name_text; font store_menu_font (= fontgrid_title_gh3); Text character_full_name (= <uppercasestring>) |

#### `create_store_guitars_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_cash_text; pos (892, 517) |
| element | Type containerelement; id select_guitar_container; parent root_window; pos (893, -100) |
| element | Type containerelement; id store_guitar_container; parent root_window; pos (893, 200) |
| element | Type windowelement; id store_info_scroll_window; parent root_window; pos (780, 320); dims (50, 50) |
| menu | menu_pos (895, 117); scrollid sg_scroll; vmenuid sg_vmenu |
| element | Type containerelement; id store_guitar_name_container; Text ""; dims (100, 0); text_params (= { parent = sg_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) |
| element | id store_guitar_name; parent store_guitar_name_container; font text_a4; pos (0, 12); just [center, center]; text_params (= { parent = sg_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) |
| element | Type containerelement; id store_guitar_name_brand_container; dims (100, 0); text_params (= { parent = sg_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) |
| element | id store_guitar_name_brand; parent store_guitar_name_brand_container; font text_a4; pos (0, 42); scale 0.6; just [center, center]; rgba ( ( g_menu_colors ) . grey45 ); text_params (= { parent = sg_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }); no_shadow |
| element | Type TextElement; id store_guitar_finish_name; parent store_guitar_container; font text_a4; Text ""; pos (2.5, 20); scale 0.7; just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority ( text_params (= { parent = sg_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) . z_priority ) |

#### `store_show_guitar`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_guitar_name; Text <uppercasestring> |
| SetScreenElementProps | id store_guitar_name_brand; Text <uppercasestring> |

#### `create_store_guitar_finishes_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_cash_text; pos (892, 517) |
| element | Type containerelement; id select_guitar_container; parent root_window; pos (893, -100) |
| element | Type containerelement; id store_guitar_container; parent root_window; pos (893, 200) |
| element | Type windowelement; id store_info_scroll_window; parent root_window; pos <store_window_pos>; dims <store_window_dims> |
| menu | menu_pos (895, 117); scrollid sgf_scroll; vmenuid sgf_vmenu |
| element | Type containerelement; id store_guitar_name_container; Text ""; dims (100, 0); text_params (= { parent = sgf_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) |
| element | id store_guitar_name; parent store_guitar_name_container; font text_a4; pos (0, 12); just [center, center]; text_params (= { parent = sgf_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) |
| element | Type containerelement; id store_guitar_name_brand_container; dims (100, 0); text_params (= { parent = sgf_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) |
| element | id store_guitar_name_brand; parent store_guitar_name_brand_container; font text_a4; pos (0, 42); scale 0.6; just [center, center]; rgba ( ( g_menu_colors ) . grey45 ); text_params (= { parent = sgf_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }); no_shadow |
| element | Type TextElement; id store_guitar_finish_name; parent store_guitar_container; font text_a4; Text ""; pos (2, 20); scale 0.7; just [center, center]; rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); z_priority ( text_params (= { parent = sgf_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 shadow shadow_offs = (2, 2) shadow_rgba = ( ( g_menu_colors ) . lt_violet_grey ) }) . z_priority ) |

#### `store_show_price_tag`

| Call | Values |
| --- | --- |
| element | Type containerelement; id store_price_tag_container; parent <parent>; pos <pos>; z_priority <z>; rot_angle <rot> |
| element | Type TextElement; id store_price_tag_text; parent store_price_tag_container; font text_a5; Text <price_text>; pos (65, 8); rgba [7, 108, 4, 255]; z_priority 1; rot_angle 7 |
| element | Type SpriteElement; id store_price_tag; parent store_price_tag_container; texture tex (= store_tag_sold); dims (384, 192); just [center, center]; rgba [255, 255, 255, 255]; z_priority 0 |

#### `store_show_already_owned`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_price_tag_text; scale 1 |

#### `store_hide_already_owned`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_price_tag_text; scale 1 |

#### `create_store_videos_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_cash_text; pos (892, 517) |
| element | Type containerelement; id select_guitar_container; parent root_window; pos (893, -100) |
| element | Type containerelement; id store_videos_container; parent root_window; pos (900, 225) |
| element | Type windowelement; id store_info_scroll_window; parent root_window; pos (780, 300); dims (300, 210) |
| menu | scrollid sv_scroll; vmenuid sv_vmenu |
| element | id store_videos_menu_holder; Text ""; text_params (= { parent = sv_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 no_shadow }) |
| element | Type TextElement; id store_videos_artist; parent store_videos_container; font store_menu_font (= fontgrid_title_gh3); Text ""; pos (-4, -67); scale 1; just [center, center]; rgba g_menu_colors.black (= [0, 0, 0, 255]); z_priority ( text_params (= { parent = sv_vmenu Type = TextElement font = ( store_menu_font ) rgba = ( ( g_menu_colors ) . black ) z_priority = 50 no_shadow }) . z_priority ); shadow_offs (2, 2); shadow_rgba g_menu_colors.lt_violet_grey (= [230, 220, 240, 255]); shadow |
| element | Type SpriteElement; id store_video_tape; parent store_videos_container; texture store_video_generic; pos (-480, 120); dims (354, 354); just [center, center]; z_priority 1; z3d 1.5 |

#### `set_store_videos_title`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id store_videos_artist; Text Text (= <uppercasestring>) |

#### `rotate_element_360`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> id; rot_angle rot_360 (= ( <rot_angle> + <element_angle> )); time <time>; motion ease_out |

### menu_top_rockers.qb


#### `create_top_rockers_menu`

| Call | Values |
| --- | --- |
| backdrop | texture Venue_BG |
| element | Type containerelement; id tr_container; parent root_window; pos (0, 0) |

#### `menu_top_rockers_create_poster`

| Call | Values |
| --- | --- |
| sprite | parent tr_container; pos (0, 0); dims (1280, 720); z 50; tex Venue_Overlay |
| element | Type SpriteElement; parent tr_container; texture toprockers_poster; pos (740, 30); dims (620, 620); just [right, top]; z_priority 1.2; rot_angle -3 |
| element | Type TextElement; parent tr_container; font fontgrid_title_gh3; Text <Rockers_title>; pos (460, 610); just [center, center]; z_priority 1.3; rot_angle -3 |

#### `menu_top_rockers_create_paper`

| Call | Values |
| --- | --- |
| element | Type containerelement; id tr_paper_container; parent tr_container; pos (630, 90) |
| element | Type TextElement; id tr_song_name; parent tr_container; font fontgrid_title_gh3; Text <song_diff_text>; pos (435, 135); just [center, center]; z_priority 1.3; rot_angle -3.5 |
| sprite | parent tr_container; pos (500, -10); dims (140, 70); z 50; tex Toprockers_Tape_1 |
| sprite | parent tr_container; pos (280, 240); dims (140, 70); z 50; rot_angle 90; tex Toprockers_Tape_2 |
| element | Type SpriteElement; parent tr_paper_container; texture <bar_tex>; pos (-70, 80); dims (800, 45); just [left, bottom]; rgba bar_rgba (= [0, 0, 0, 255]); alpha 0.9 bar_flags (= { flip_v flip_h }); z_priority 1 |
| element | Type TextElement; parent tr_paper_container; font fontgrid_title_gh3; Text <number_text>; pos (30, 97); scale 1; just [left, bottom]; rgba [0, 0, 0, 255]; z_priority 1.3 |
| element | Type SpriteElement; parent tr_paper_container; texture Toprockers_Skull; pos (10, 80); dims (48, 48); just [left, bottom]; rgba [255, 255, 255, 255]; z_priority 1.3 |
| element | Type TextElement; id <song_score_id>; parent tr_paper_container; font fontgrid_title_gh3; Text <song_score_text>; pos (85, 90); scale (0.6, 0.8); just [left, bottom]; rgba text_rgba (= [190, 160, 30, 255]); z_priority 1.3 |
| element | Type TextElement; id <score_name_id>; parent tr_paper_container; font fontgrid_title_gh3; Text <score_name_text>; pos (225, 90); scale (0.8, 0.8); just [left, bottom]; rgba text_rgba (= [190, 160, 30, 255]); z_priority 1.3 |

#### `menu_top_rockers_create_continue_button`

| Call | Values |
| --- | --- |
| element | Type TextElement; id continue_button; parent root_window; font gh3_button_font (= buttonsxenon); pos (690, 590); scale 0.9; just [left, top]; rgba [255, 255, 255, 255]; z_priority 4 |
| element | Type TextElement; id continue_text; parent continue_button; font cash_reward_font (= text_a4); pos (40, 23); scale 0.8; just [left, center]; rgba [0, 0, 0, 255]; z_priority 4; exclusive_device 0 |

#### `menu_top_rockers_init_band_name_creation`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id root_window; replace_handlers |
| SetScreenElementProps | id <score_name_id> |

#### `menu_tr_refresh_band_name`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <score_name_id>; Text ( <band_name_text_string> ) |
| SetScreenElementProps | id <score_name_id>; scale 1 |

#### `menu_tr_band_retreat_pointer`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <score_name_id>; scale (0.6, 0.8) |
| SetScreenElementProps | id <score_name_id>; scale 1 |

### menu_transitions.qb


#### `menu_transition_out_right`

| Call | Values |
| --- | --- |
| element | Type containerelement; id transition_container; parent root_window; pos (0, 0); alpha 0 |
| element | Type SpriteElement; parent transition_container; texture white; pos (0, 0); dims (1280, 720); just [left, top]; rgba [0, 0, 0, 255]; z_priority 5000 |
| RunScriptOnScreenElement | pos (1280, 0); scale (2, 1); alpha 1; time <transition_time> |
| DoMorph | id transition_container; alpha 1; time <transition_time> |

#### `menu_transition_in_right`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | pos (0, 0); alpha 0; time <transition_time> |
| DoMorph | id root_window; scale 1; alpha 1; time <transition_time> |

#### `menu_transition_out_left`

| Call | Values |
| --- | --- |
| element | Type containerelement; id transition_container; parent root_window; pos (0, 0); alpha 0 |
| element | Type SpriteElement; parent transition_container; texture white; pos (0, 0); dims (1280, 720); just [left, top]; rgba [0, 0, 0, 255]; z_priority 5000 |
| RunScriptOnScreenElement | scale (2, 1); alpha 1; time <transition_time> |
| DoMorph | id transition_container; alpha 1; time <transition_time> |

#### `menu_transition_in_left`

| Call | Values |
| --- | --- |
| RunScriptOnScreenElement | pos (0, 0); alpha 0; time <transition_time> |
| DoMorph | id root_window; pos (1280, 0); scale 1; alpha 1; time <transition_time> |

#### `fade_element`

| Call | Values |
| --- | --- |
| DoMorph | id <id>; pos <pos>; scale <scale>; alpha <alpha>; time <time> |

### menu_tutorial_select.qb


#### `create_tutorial_select_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id ts_container; parent root_window; pos (0, 0); exclusive_device 0 |
| menu | font <video_settings_menu_font>; menu_pos (320, 405); focus_color dark_red; unfocus_color blueish_grey; scrollid ts_scroll; vmenuid ts_vmenu; spacing 7; text_left |
| text | parent ts_container; font <video_settings_menu_font> noshadow; Text 'TUTORIALS'; pos (1000, 560); just [right, center]; rgba [180, 180, 180, 255] |
| backdrop | texture Venue_BG |
| sprite | parent ts_container; font <video_settings_menu_font>; pos (640, 365); dims (1024, 512); just [center, center]; z 1; tex options_video_poster |
| sprite | parent ts_container; pos (275, 120); dims (160, 64); just [center, center]; z 7; rot_angle -40; tex Tape_H_02 |
| sprite | parent <id>; pos (5, 5); rgba [0, 0, 0, 128]; z 6; tex Tape_H_02 |
| sprite | parent ts_container; pos (980, 110); dims (160, 64); just [center, center]; z 7; rot_angle 20; tex Tape_H_02 |
| sprite | parent <id>; pos (5, 5); rgba [0, 0, 0, 128]; z 6; tex Tape_H_02 |
| element | Type SpriteElement; id ts_hilite; parent ts_container; texture white; dims (340, 30); just [left, top]; rgba [185, 190, 200, 255]; z_priority 2 |
| element | id ts_basic; Text "BASIC LESSONS"; text_params (= { parent = ts_vmenu Type = TextElement font = video_settings_menu_font rgba = ( menu_unfocus_color ) scale = 0.75 z_priority = 3 }) |
| element | id ts_star; Text "STAR POWER"; text_params (= { parent = ts_vmenu Type = TextElement font = video_settings_menu_font rgba = ( menu_unfocus_color ) scale = 0.75 z_priority = 3 }) |
| element | id ts_battle; Text "GUITAR BATTLE"; text_params (= { parent = ts_vmenu Type = TextElement font = video_settings_menu_font rgba = ( menu_unfocus_color ) scale = 0.75 z_priority = 3 }) |
| element | id ts_advanced; Text "ADVANCED TECHNIQUES"; text_params (= { parent = ts_vmenu Type = TextElement font = video_settings_menu_font rgba = ( menu_unfocus_color ) scale = 0.75 z_priority = 3 }) |

#### `ts_add_skull`

| Call | Values |
| --- | --- |
| sprite | parent ts_container; pos <pos>; dims (24, 24); just [center, center]; rgba <color>; z 7; rot_angle 0; tex Toprockers_Skull |
| sprite | parent ts_container; pos <pos>; dims (26, 26); just [center, center]; rgba [0, 0, 0, 255]; z 6; rot_angle 0; tex Toprockers_Skull |

### menu_unlock.qb


#### `create_unlock_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id unlock_container; parent root_window; pos (0, 0) |
| backdrop | texture Unlock_BG |
| element | Type SpriteElement; id unlock_velvet_backdrop; parent unlock_container; texture Unlock_Velvet; pos (640, 320); dims (865, 420); just [center, center]; rgba [255, 255, 255, 255]; z_priority -0.1 |
| element | Type SpriteElement; id unlock_item; parent unlock_container; texture unlock_item_tex (= <icon_texture>); pos (640, 310); dims (650, 325); scale 1.5; just [center, center]; rgba [255, 255, 255, 255]; rot_angle -10 |
| RunScriptOnScreenElement | id unlock_item unlock_guitar_hover |
| element | Type SpriteElement; id unlock_dialog_backdrop; parent unlock_container; texture Unlock_Dialog_BG; pos (850, 550); just [center, center]; rgba [255, 255, 255, 255] |
| element | Type SpriteElement; id unlock_dialog_padlock; parent unlock_container; texture Unlock_Padlock; pos (850, 430); just [center, center]; rgba [255, 255, 255, 255] |
| element | Type TextElement; id unlock_text_congrats; parent unlock_container; font unlock_font (= text_a4); Text "CONGRATULATIONS!"; scale (1, 1); just [left, top]; rgba [128, 128, 128, 255]; z_priority 3; font_spacing 0 |
| element | Type TextElement; id unlock_text_buyitinthestore; parent unlock_container; font unlock_font (= text_a4); Text "VISIT THE VAULT"; scale (1, 1); just [left, top]; rgba [128, 128, 128, 255]; z_priority 3; font_spacing 0 |
| element | Type TextElement; id unlock_text_name; parent unlock_container; font unlock_font (= text_a4); Text unlock_item_name (= <uppercasestring>); pos (850, 505); scale (1, 1); just [center, top]; rgba [128, 32, 32, 255]; z_priority 3; font_spacing 0 |
| element | Type TextElement; id continue_button; parent unlock_container; font unlock_font (= text_a4); pos (400, 590); scale 0.8; just [left, top]; rgba [223, 223, 223, 255]; z_priority 3 |

#### `wait_and_animate_padlock`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id unlock_dialog_padlock; pos <padlock_pos_end>; time 0.1; motion ease_in |
| element | Type SpriteElement; id unlock_dialog_starburst; parent unlock_container; texture Unlock_Starburst; pos <padlock_pos_end>; scale 0.1; just [center, center]; rgba [255, 255, 255, 255]; alpha 1; z_priority 3.1 |
| DoScreenElementMorph | id unlock_dialog_starburst; pos <padlock_pos_end>; scale 5; alpha 0; rot_angle 180; time 0.7; motion ease_out |
| element | Type SpriteElement; id unlock_twinkle_1; parent unlock_container; texture Unlock_Starburst; pos (350, 350); scale 0.5; just [center, center]; rgba [255, 255, 255, 255]; alpha 0; z_priority 0 |
| RunScriptOnScreenElement | id unlock_twinkle_1 unlock_twinkle_anim |

#### `unlock_guitar_hover`

| Call | Values |
| --- | --- |
| DoMorph | id unlock_item; pos { (0, -10) relative }; rot_angle -12; time 1; motion ease_out |
| DoMorph | id unlock_item; pos { (0, 10) relative }; rot_angle -10; time 1; motion ease_in |
| DoMorph | id unlock_item; pos { (0, -15) relative }; rot_angle -12; time 1; motion ease_out |
| DoMorph | id unlock_item; pos { (0, 15) relative }; rot_angle -8; time 1; motion ease_in |

#### `unlock_twinkle_anim`

| Call | Values |
| --- | --- |
| DoMorph | id unlock_twinkle_1; pos (350, 400); scale 0; alpha 0.5; rot_angle 0 |
| DoMorph | id unlock_twinkle_1; scale 1; alpha 0; rot_angle -180; time 0.3; motion ease_out |
| DoMorph | id unlock_twinkle_1; pos (600, 200); scale 0; alpha 0.5; rot_angle 0 |
| DoMorph | id unlock_twinkle_1; scale 1; alpha 0; rot_angle -180; time 0.3; motion ease_out |
| DoMorph | id unlock_twinkle_1; pos (900, 250); scale 0; alpha 0.5; rot_angle 0 |
| DoMorph | id unlock_twinkle_1; scale 1; alpha 0; rot_angle -180; time 0.3; motion ease_out |

### menu_using_guitar_controller.qb


#### `create_using_guitar_controller_menu`

| Call | Values |
| --- | --- |
| backdrop | texture boot_usingGuitar_BG; z_priority 1000 |
| element | Type containerelement; id ugc_container; parent root_window; pos (0, 0); z_priority 1000 |
| element | Type SpriteElement; id bg_helper; parent ugc_container; texture white; dims (223.25, 40); just [center, top]; rgba [0, 0, 0, 255]; z_priority 1001 |
| element | Type TextElement; id bg_helper_text; parent ugc_container; font text_a4; scale 0.5; just [center, top]; rgba [223, 223, 223, 255]; z_priority 1002; noshadow |
| element | Type SpriteElement; parent ugc_container; texture guitar_tex (= boot_usingGuitar_gtr_LesPaul_PS3); pos (660, 510); just [center, center]; z_priority 1003 |
| element | Type SpriteElement; parent ugc_container; texture boot_usingGuitar_illo; pos (640, 270); just [center, center]; z_priority 1004 |

#### `go_through_using_guitar_text`

| Call | Values |
| --- | --- |
| DoMorph | id bg_helper; alpha 0; time 0.2 |
| SetScreenElementProps | id bg_helper; pos (407, 135) |
| DoMorph | id bg_helper; alpha 1; time 0.2 |
| SetScreenElementProps | id bg_helper_text; Text '1) STRAP'; pos (407, 130) |
| SetScreenElementProps | id bg_helper_text; scale 1 |
| SetScreenElementProps | id bg_helper_text; scale 0.5 |
| DoMorph | id bg_helper; alpha 0; time 0.2 |
| SetScreenElementProps | id bg_helper; pos (640, 135) |
| DoMorph | id bg_helper; alpha 1; time 0.2 |
| SetScreenElementProps | id bg_helper_text; Text '2) LOCK'; pos (640, 130) |
| SetScreenElementProps | id bg_helper_text; scale 1 |
| SetScreenElementProps | id bg_helper_text; scale 0.5 |
| DoMorph | id bg_helper; alpha 0; time 0.2 |
| SetScreenElementProps | id bg_helper; pos (873, 135) |
| DoMorph | id bg_helper; alpha 1; time 0.2 |
| SetScreenElementProps | id bg_helper_text; Text '3) ROCK'; pos (873, 130) |
| SetScreenElementProps | id bg_helper_text; scale 1 |
| SetScreenElementProps | id bg_helper_text; scale 0.5 |

#### `menu_using_guitar_controller_add_text_start`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text1 (= "START"); pos (755, 585); scale (0.7, 0.7); just [right, top]; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id <id>; pos ( <pos> - extra_space (= ( <width> - 80 )) * (0.5, 0) ) |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text2 (= "button"); pos (753, 618); scale 0.6; just [right, top]; rgba [0, 0, 0, 255] |

#### `menu_using_guitar_controller_add_text_back`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text1 (= "CONTINUE"); pos (460, 582); scale (0.7, 0.7); just [left, top]; rgba [0, 0, 0, 255] |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text2 (= "Red Button"); pos (460, 615); scale 0.6; just [left, top]; rgba [165, 70, 70, 255] |

#### `menu_using_guitar_controller_add_text_continue`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text1 (= "BACK"); pos (390, 582); scale (0.7, 0.7); just [right, top]; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id <id>; pos ( <pos> - extra_space (= ( <width> - 125 )) * (0.5, 0) ) |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text2 (= "Green Button"); pos (390, 615); scale 0.6; just [right, top]; rgba [80, 145, 105, 255] |

#### `menu_using_guitar_controller_add_text_up_down`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text1 (= "UP/DOWN"); pos (590, 390); scale (0.7, 0.7); just [center, top]; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id <id>; scale 1 |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text2 (= "Strum Bar"); pos (590, 423); scale 0.6; just [center, top]; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id <id>; scale 1 |

#### `menu_using_guitar_controller_add_text_tilt_starpower`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text1 (= "TILT UP"); pos (300, 390); scale (0.7, 0.7); just [left, top]; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id <id>; scale 1 |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text2 (= "for Star Power"); pos (300, 423); scale 0.6; just [left, top]; rgba [0, 0, 0, 255] |
| SetScreenElementProps | id <id>; scale 1 |
| element | Type SpriteElement; parent ugc_container; texture boot_usingGuitar_arrow; pos (270, 460); just [right, center] |

#### `menu_using_guitar_controller_add_text_header`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text1 (= "ROCK THIS WAY"); pos (660, 55); scale (1.4, 1); just [center, top]; rgba [185, 95, 100, 255] |
| element | Type TextElement; parent ugc_container; font menu_using_guitar_controller_font (= text_a4); Text text2 (= "USING THE GUITAR CONTROLLER"); pos (660, 95); scale (0.8, 0.7); just [center, top]; rgba [0, 0, 0, 255] |

### menu_venue.qb


#### `create_select_venue_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id venue_container; parent root_window; pos (0, 0) |
| element | Type SpriteElement; id Venue_Overlay; parent root_window; texture Venue_Overlay; pos (0, 0); dims (1280, 720); just [left, top]; z_priority 30 |
| element | Type SpriteElement; id shadowhole; parent root_window; texture overlay_spotlight; pos (640, 360); dims (1280, 720); just [center, center]; rgba [255, 153, 204, 255]; alpha 0.5; z_priority 31; blend add |
| RunScriptOnScreenElement | time 3; offs 100; lag 1; clockwise |
| element | Type SpriteElement; id backposter_1; parent venue_container; texture Venue_BackPoster; pos bg_1_pos (= ( (-10, 0) + ( <bg_offset> * (0, -1) ) )); dims (1300, 6480); just [left, top]; z_priority 0 |
| RunScriptOnScreenElement | id <id> circulator |
| element | Type SpriteElement; id backposter_2; parent venue_container; texture Venue_BackPoster; pos bg_2_pos (= ( bg_1_pos (= ( (-10, 0) + ( <bg_offset> * (0, -1) ) )) + (0, 6480) )); dims (1300, 6480); just [left, top]; z_priority 0 |
| RunScriptOnScreenElement | id <id> circulator |
| element | Type TextElement; id <venue_id>; parent venue_container; font text_a1; exclusive_device 0 |
| element | Type SpriteElement; parent venue_container; texture ( LevelZones . my_level (= ( <tier_global> . <tier> . level )) . bg ); pos (640, 360); dims (720, 720); just [center, center]; z_priority 20; rot_angle poster_angle (= random_range (-5, 0)) |
| RunScriptOnScreenElement | id <id> circulator |
| element | Type TextElement; id <venue_id>; parent venue_container; font text_a1; exclusive_device 0 |
| element | Type SpriteElement; parent venue_container; texture ( LevelZones . <level_checksum> . bg ); pos (640, -720); dims (720, 720); just [center, center]; z_priority 20 |
| sprite | parent venue_container; pos (640, -820); scale (90, 15); just [center, center]; z 21; tex white |
| text | parent venue_container; font fontgrid_title_gh3 noshadow; Text <uppercasestring>; just [center, center]; rgba [88, 1, 17, 255]; z 22 |

#### `venue_scroll_down`

| Call | Values |
| --- | --- |
| DoMorph | id venue_container; pos (0, 0); time <time>; motion ease_out |

#### `venue_scroll_up`

| Call | Values |
| --- | --- |
| DoMorph | id venue_container; pos (0, 0); time <time>; motion ease_out |

#### `circulator`

| Call | Values |
| --- | --- |
| DoMorph | pos { offs00 (= ( <offs> * (1, 0) )) relative } |
| DoMorph | pos { offs00 (= ( <offs> * (-1, 0) )) relative } |
| DoMorph | pos { offs01 (= ( <offs> * (1, 1) )) relative } |
| DoMorph | pos { offs02 (= ( <offs> * (1, -1) )) relative } |
| DoMorph | pos { offs03 (= ( <offs> * (-1, -1) )) relative } |
| DoMorph | pos { offs04 (= ( <offs> * (-1, 1) )) relative } |

### menu_video_settings.qb


#### `create_video_settings_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id vom_container; parent root_window; pos (0, 0) |
| menu | font <video_settings_menu_font>; menu_pos (300, 400); focus_color light_grey; unfocus_color pink2; scrollid vs_scroll; vmenuid vs_vmenu; spacing 8; text_left |
| text | parent vom_container; font <video_settings_menu_font> noshadow; Text 'video options'; pos (800, 550); scale 1.5; just [center, center]; rgba [240, 235, 240, 255] |
| backdrop | texture Venue_BG |
| sprite | parent vom_container; font <video_settings_menu_font>; pos (640, 360); dims (1024, 512); just [center, center]; z 1; tex options_video_poster |
| sprite | id vom_hilite; parent vom_container; pos (285, 415); dims (275, 35); rgba [40, 60, 110, 255]; z 2; tex white |
| menu | menu_pos (0, 340); scrollid vs_scroll; vmenuid vs_vmenu; exclusive_device 0 |
| SetScreenElementProps | id vs_vmenu; dims (1280, 720); internal_just [center, top] |
| element | Type TextElement; parent vs_scroll; font video_settings_menu_font (= text_a5); Text "VIDEO SETTINGS"; pos (640, -90); scale 1.4; just [center, top]; rgba menu_unfocus_color (= [135, 100, 60, 255]); z_priority 100 |
| element | Type SpriteElement; parent vom_container; texture menu_pause_frame_banner; pos (640, 540); just [center, center]; z_priority 200 |
| element | Type TextElement; parent <id>; font text_a6; Text "PAUSED"; pos (125, 53); scale 0.8; rgba [170, 90, 30, 255] |
| element | Text "Calibrate Lag"; text_params (= { parent = vs_vmenu Type = TextElement font = ( audio_settings_menu_font ) rgba = ( menu_unfocus_color ) scale = 1 z_priority = z (= 100) }) |

### menus_whammy_star_calibration.qb


#### `create_whammy_bar_calibration_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id wbc_container; parent root_window; pos (0, 0); just [left, top] |
| backdrop | texture Venue_BG |
| element | Type SpriteElement; id wbc_light_overlay; parent wbc_container; texture Venue_Overlay; pos (640, 360); dims (1280, 720); just [center, center]; z_priority 99 |
| sprite | id wbc_poster_1; parent wbc_container; pos (286, 15); dims (896, 896); z 2; rot_angle -2; tex Options_Whammy_Poster_1 |
| sprite | id wbc_poster_2; parent wbc_container; pos (286, 15); dims (896, 896); z 1; rot_angle -2; tex Options_Whammy_Poster_2 |
| sprite | parent wbc_container; pos (1010, 450); dims (192, 92); z 3; rot_angle 90; tex Toprockers_Tape_1; flip_v |
| sprite | parent wbc_container; pos (350, 200); dims (192, 92); z 3; rot_angle 90; tex Toprockers_Tape_2; flip_v flip_h |
| element | Type textblockelement; parent wbc_container; font text_a3; Text text_1 (= "Press the whammy bar completely down, and gently allow it to return to its resting position."); pos (630, 70); dims (910, 200); scale 0.65000004; just [center, top]; internal_just [left, top]; rgba [0, 0, 0, 255]; z_priority 3; rot_angle -2; internal_scale 0.8; line_spacing 0.8 |
| element | Type textblockelement; parent wbc_container; font text_a3; Text <text_2>; pos (650, 140); dims (840, 100); scale 0.65000004; just [center, top]; internal_just [left, top]; rgba [220, 220, 220, 255]; z_priority 3; rot_angle -3; internal_scale 0.8; line_spacing 0.8 |
| element | Type textblockelement; parent wbc_container; font text_a3; Text text_3 (= "Repeat the process until you see the \c1''Resting position calibrated'' \c0message every time you return the whammy bar to its resting position."); pos (750, 195); dims (525, 300); scale 0.65000004; just [center, top]; internal_just [left, top]; rgba [0, 0, 0, 255]; z_priority 3; rot_angle -2; internal_scale 0.8; line_spacing 0.8 |
| element | Type TextElement; parent wbc_container; font text_a5; Text "Calibrate"; pos (760, 315); scale 1.6; just [center, top]; rgba [220, 220, 220, 255]; z_priority 3; rot_angle -4 |
| element | Type TextElement; parent wbc_container; font text_a5; Text "Whammy"; pos (800, 365); scale 1.6; just [center, top]; rgba [220, 220, 220, 255]; z_priority 3; rot_angle -4 |
| element | Type textblockelement; id resting_message; parent wbc_container; font text_a3; Text "RESTING POSITION CALIBRATED"; pos (810, 408); dims (400, 200); scale 0.6; just [center, top]; internal_just [center, center]; rgba [140, 235, 170, 255]; z_priority 4; rot_angle -4; shadow_offs (2, 2); shadow_rgba [0, 0, 0, 255]; font_spacing 50; line_spacing 0.8; space_spacing 20; exclusive_device 0; shadow |

#### `menu_whammy_bar_update_resting_message`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id resting_message Unhide |
| SetScreenElementProps | id wbc_poster_1; alpha 1 |
| SetScreenElementProps | id resting_message hide |

#### `menu_whammy_bar_do_poster_morph`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id wbc_poster_1; alpha ( ( 1 - <rightx> ) * 0.5 ) |
| SetScreenElementProps | id wbc_poster_1; alpha ( ( 0.5 * ( <rightx> * -1 ) ) + 0.5 ) |

#### `create_star_power_trigger_calibration_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id spc_container; parent root_window; pos (0, 0); just [left, top] |
| backdrop | texture Options_Calibrate_Starpower_Posterwall |
| sprite | parent spc_container; pos (0, 0); dims (1280, 720); z 107; tex Options_Calibrate_Starpower_Posterwall |
| sprite | parent spc_container; pos (326, 0); dims (512, 512); z -4; rot_angle -2; tex Options_Calibrate_Starpower_BG |
| sprite | id spc_rotating_bg_lines; parent spc_container; pos (578, 156); dims (640, 640); just [center, center]; z -3; rot_angle 25; tex Options_Calibrate_Starpower_BG2 |
| sprite | id spc_rotating_bg_planes; parent spc_container; pos (568, 114); dims (512, 384); just [center, center]; z -2; rot_angle 20; tex Options_Calibrate_Starpower_BG3 |
| sprite | id spc_pow; parent spc_container; pos (0, 0); scale 1; z -1; tex starpower_pow_tex (= options_calibrate_starpower_pow_fr); relative_scale |
| SetScreenElementProps | id <id> hide |
| element | Type textblockelement; id star_calibration_text; parent spc_container; font text_a6; Text <element_text>; pos (608, 520); dims (940, 300); scale (0.5, 0.65000004); just [center, top]; internal_just [left, top]; rgba [225, 200, 120, 255]; z_priority 2.1; rot_angle -2; line_spacing 0.85 |

#### `menu_star_power_trigger_pow_check`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id spc_rotating_bg_lines; rot_angle line_rot (= ( 25 -30 * spc_v_dist (= 0) )) |
| SetScreenElementProps | id spc_rotating_bg_planes; rot_angle ( line_rot (= ( 25 -30 * spc_v_dist (= 0) )) - 5 ) |
| SetScreenElementProps | id spc_pow Unhide; pos (0, 0); scale spc_pow_rand_scale (= 0) relative_scale; rot_angle 0 |
| SetScreenElementProps | id spc_pow hide |

#### `create_guitar_diagnostic_menu`

| Call | Values |
| --- | --- |
| element | Type containerelement; id gd_container; parent root_window; pos (0, 0); just [left, top] |
| element | Type SpriteElement; parent gd_container; pos (0, 0); dims (1280, 1024); just [left, top]; rgba [80, 80, 80, 255]; z_priority -1 |
| element | id title_text; Text "Guitar info"; pos (540, 100); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |
| element | id leftx; Text "Left X "; pos (580, 200); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |
| element | id rightx; Text "Right X "; pos (580, 240); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |
| element | id lefty; Text "Left Y "; pos (580, 280); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |
| element | id righty; Text "Right Y "; pos (580, 320); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |
| element | id leftlength; Text "Left Length "; pos (580, 360); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |
| element | id rightlength; Text "Right Length "; pos (580, 400); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |
| element | id lefttrigger; Text "Left Trigger "; pos (580, 440); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |
| element | id righttrigger; Text "Right Trigger "; pos (580, 480); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |
| element | id verticaldist; Text "Vertical Dist "; pos (580, 520); text_params (= { Type = TextElement parent = gd_container font = font (= text_a4) just = [left, top] }) |

#### `update_guitar_diagnostic_menu`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id leftx; Text <leftxtext> |
| SetScreenElementProps | id rightx; Text <rightxtext> |
| SetScreenElementProps | id lefty; Text <leftytext> |
| SetScreenElementProps | id righty; Text <rightytext> |
| SetScreenElementProps | id leftlength; Text <leftlengthtext> |
| SetScreenElementProps | id rightlength; Text <rightlengthtext> |
| SetScreenElementProps | id lefttrigger; Text <lefttriggertext> |
| SetScreenElementProps | id righttrigger; Text <righttriggertext> |
| SetScreenElementProps | id verticaldist; Text <verticaldisttext> |

### ui_exploding_text.qb


#### `create_exploding_particles`

| Call | Values |
| --- | --- |
| element | Type containerelement; id exploding_particle_container; parent root_window; pos (0, 0) |
| element | Type physicselement; id <particle_id>; parent exploding_particle_container; pos new_pos (= ( ( <rand_x> * (1, 0) ) + ( <rand_y> * (0, 1) ) )); alpha 0; mass 125; center (2, 2); radius 2.83; elasticity 0.75 |
| element | Type SpriteElement; parent <particle_id>; texture particle_red_32; pos (0, 0); dims (5, 5); just [left, top]; rgba random_color (= random:((1, 1, 1, 1, 1), (16, 39, 62, 85, 108)) [255, 255, 255, 255] jump:103 [200, 100, 100, 255] jump:76 [255, 215, 100, 255] jump:49 [255, 250, 200, 255] jump:22 [255, 165, 75, 255]); z_priority 30; blend add |

#### `do_text_slam`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <cont_id>; pos orig_pos (= <cont_pos>); scale orig_scale (= 2) relative_scale; alpha 0.25 |
| DoMorph | id <arg> cont_id; pos final_pos (= <pos>); scale 0.6; alpha 0.575; time 0.3; motion ease_in |
| DoMorph | id <arg> cont_id; scale 0.9; time 0.2; motion ease_out |
| DoMorph | id <arg> cont_id; scale 0.825; time 0.15; motion ease_in |
| DoMorph | id <arg> cont_id; scale 0.85; time 0.15; motion ease_out |
| DoMorph | id <arg> cont_id; scale 0.825; time 0.1; motion ease_in |
| DoMorph | id <arg> cont_id; scale 1; alpha 1; time 2; motion smooth |
| DoMorph | id <arg> cont_id; scale 1.025; time 0.1 |
| DoMorph | id <arg> cont_id; scale 1; time 0.1 |
| element | Type SpriteElement; parent root_window; texture white; pos (0, 0); dims (1280, 720); just [left, top]; rgba [255, 255, 255, 255]; z_priority 1000 |
| RunScriptOnScreenElement | id <id> |

#### `explode_white_screen`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <id>; alpha 0; time 0.1 |

#### `do_exploding_text_physics`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <physics_container> apply_gravity apply_drag |
| DoScreenElementMorph | id <physics_container>; rot_angle rot (= ( rot (= 720) * random_range (0.5, 2) )); time <rand_time>; motion ease_out |
| RunScriptOnScreenElement | id <physics_container>; top_offset -100; bottom_offset 300 |

#### `do_exploding_text_particle_physics`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <particle_id>; alpha 1; time 0.5 |
| DoScreenElementMorph | id <particle_id>; scale 3; time 1; relative_scale |
| SetScreenElementProps | id <particle_id> apply_gravity |
| RunScriptOnScreenElement | id <particle_id>; top_offset -100; bottom_offset 200 |
| DoScreenElementMorph | id <particle_id>; alpha 0; time <rand_time> |

#### `split_text_into_physics_array_elements`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent root_window; font ( <flags> . font ); Text <Text>; scale ( <flags> . scale ) |
| element | Type containerelement; id <cont_id>; parent root_window; pos cont_pos (= ( ( cont_pos_x (= ( g_ui_exploding_text_top_pos . (1, 0) )) * (1, 0) ) + ( cont_pos_y (= ( ( g_ui_exploding_text_top_pos . (0, 1) ) + ( ( g_ui_exploding_text_top_height + height (= ( <height> * fit_scale (= 0.625) )) ) / 2 ) )) * (0, 1) ) )) |
| element | Type physicselement; id <physics_container>; parent <cont_id>; pos text_pos (= ( text_pos (= ( <text_pos> + ( y_offset (= ( ( <height> - ( <height> * fit_scale (= 0.625) ) ) / 2 )) * (0, 1) ) )) - half_width (= ( ( <array_size> - 1 ) * ( space_between (= ( ( avg_width (= ( avg_width (= ( <width> / <str_len> )) + fudge_factor (= 10) )) * fit_scale (= 0.625) ) * (1, 0) )) . (1, 0) ) * 0.5 )) * (1, 0) )); just <just>; center (640, 290); radius 85.5; elasticity 0.3 |
| element | Type TextElement; parent <physics_container>; Text ( <char_array> [i (= 0)] ) <flags>; pos (0, 0); scale ( <flags> . scale * fit_scale (= 0.625) ); alpha ( <flags> . alpha ) |
| SetScreenElementProps | id <physics_container>; mass 100 |
| element | Type TextElement; parent <physics_container>; Text ( <char_array> [i (= 0)] ) <flags>; pos (0, 0); scale ( <flags> . scale * (1.15, 1.1) * fit_scale (= 0.625) ); just [center, center]; rgba [184, 134, 11, 255]; alpha ( <flags> . alpha ); z_priority ( <flags> . z_priority - 1 ) |
| element | Type TextElement; parent <physics_container>; Text ( <char_array> [i (= 0)] ) <flags>; pos (0, 0); scale ( <flags> . scale * (1.3, 1.2) * fit_scale (= 0.625) ); just [center, center]; rgba [0, 0, 0, 255]; alpha ( <flags> . alpha ); z_priority ( <flags> . z_priority - 2 ) |

### ui_frame.qb


#### `create_UI_frame`

| Call | Values |
| --- | --- |
| element | Type containerelement; id <cont_id>; parent <parent>; pos <center_pos>; just [center, center]; z_priority <z_priority>; child_anchor [center, center] |
| element | Type SpriteElement; id <frame_corner_TL>; parent <cont_id>; texture <ui_frame_corner_TL>; pos (0, 0); just [right, bottom]; rgba <frame_rgba>; z_priority <z_priority> |
| element | Type SpriteElement; id <frame_corner_TL_fill>; parent <cont_id>; texture <ui_frame_corner_TL_fill>; pos (0, 0); just [right, bottom]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ) |
| element | Type SpriteElement; id <frame_corner_TR>; parent <cont_id>; texture <ui_frame_corner_TL>; pos (0, 0); just [left, bottom]; rgba <frame_rgba>; z_priority <z_priority> flip_v |
| element | Type SpriteElement; id <frame_corner_TR_fill>; parent <cont_id>; texture <ui_frame_corner_TL_fill>; pos (0, 0); just [left, bottom]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ); flip_v |
| element | Type SpriteElement; id <frame_corner_BL>; parent <cont_id>; texture <ui_frame_corner_TL>; pos (0, 0); just [right, top]; rgba <frame_rgba>; z_priority <z_priority> flip_h |
| element | Type SpriteElement; id <frame_corner_BL_fill>; parent <cont_id>; texture <ui_frame_corner_TL_fill>; pos (0, 0); just [right, top]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ); flip_h |
| element | Type SpriteElement; id <frame_corner_BR>; parent <cont_id>; texture <ui_frame_corner_TL>; pos (0, 0); just [left, top]; rgba <frame_rgba>; z_priority <z_priority> flip_v flip_h |
| element | Type SpriteElement; id <frame_corner_BR_fill>; parent <cont_id>; texture <ui_frame_corner_TL_fill>; pos (0, 0); just [left, top]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ); flip_v flip_h |
| element | Type SpriteElement; id <frame_fill_center>; parent <cont_id>; texture white; pos (0, 0); just [center, center]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ) |
| DoMorph | id <arg> frame_corner_TL; pos ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (-1, 0) ) |
| DoMorph | id <arg> frame_corner_TR; pos ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) |
| DoMorph | id <arg> frame_corner_BL; pos ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (-1, 0) ) |
| DoMorph | id <arg> frame_corner_BR; pos ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) |
| DoMorph | id <arg> frame_corner_TL_fill; pos ( ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (-1, 0) ) + (0, -0.5) ) |
| DoMorph | id <arg> frame_corner_TR_fill; pos ( ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) + (-0.5, -0.5) ) |
| DoMorph | id <arg> frame_corner_BL_fill; pos ( ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (-1, 0) ) + (0, 0.5) ) |
| DoMorph | id <arg> frame_corner_BR_fill; pos ( ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) + (-0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_TL_fill; pos ( ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (-1, 0) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_TR_fill; pos ( ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_BL_fill; pos ( ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (-1, 0) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_BR_fill; pos ( ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) - (0.5, 0.5) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_T>; pos (0, 0); just [right, bottom]; rgba <frame_rgba>; z_priority <z_priority> |
| DoMorph | id <arg> id; pos ( pos_top (= ( <offset_top> * (0, -1) )) + ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_T_fill>; pos (0, 0); just [right, bottom]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ) |
| DoMorph | id <arg> id; pos ( pos_top (= ( <offset_top> * (0, -1) )) + ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_T>; pos (0, 0); just [left, bottom]; rgba <frame_rgba>; z_priority <z_priority> flip_v |
| DoMorph | id <arg> id; pos ( pos_top (= ( <offset_top> * (0, -1) )) + ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_T_fill>; pos (0, 0); just [left, bottom]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ); flip_v |
| DoMorph | id <arg> id; pos ( pos_top (= ( <offset_top> * (0, -1) )) + ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_T>; pos pos_bottom (= ( <offset_top> * (0, 1) )); just [right, top]; rgba <frame_rgba>; z_priority <z_priority> flip_h |
| DoMorph | id <arg> id; pos ( ( -1 * pos_top (= ( <offset_top> * (0, -1) )) ) + ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_T_fill>; pos pos_bottom (= ( <offset_top> * (0, 1) )); just [right, top]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ); flip_h |
| DoMorph | id <arg> id; pos ( ( -1 * pos_top (= ( <offset_top> * (0, -1) )) ) + ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_T>; pos pos_bottom (= ( <offset_top> * (0, 1) )); just [left, top]; rgba <frame_rgba>; z_priority <z_priority> flip_v flip_h |
| DoMorph | id <arg> id; pos ( ( -1 * pos_top (= ( <offset_top> * (0, -1) )) ) + ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_T_fill>; pos pos_bottom (= ( <offset_top> * (0, 1) )); just [left, top]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ); flip_v flip_h |
| DoMorph | id <arg> id; pos ( ( -1 * pos_top (= ( <offset_top> * (0, -1) )) ) + ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) ) ) |
| DoMorph | id <arg> frame_corner_TL; pos ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) + ( X_TL (= ( <pos> . (1, 0) )) * (1, 0) ) ) |
| DoMorph | id <arg> frame_corner_TR; pos ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) + ( X_TR (= ( <pos> . (1, 0) )) * (1, 0) ) ) |
| DoMorph | id <arg> frame_corner_BL; pos ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) + ( X_BL (= ( <pos> . (1, 0) )) * (1, 0) ) ) |
| DoMorph | id <arg> frame_corner_BR; pos ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) + ( X_BR (= ( <pos> . (1, 0) )) * (1, 0) ) ) |
| DoMorph | id <arg> frame_corner_TL_fill; pos ( ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) + ( X_TL (= ( <pos> . (1, 0) )) * (1, 0) ) ) + (0, -0.5) ) |
| DoMorph | id <arg> frame_corner_TR_fill; pos ( ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) + ( X_TR (= ( <pos> . (1, 0) )) * (1, 0) ) ) + (-0.5, -0.5) ) |
| DoMorph | id <arg> frame_corner_BL_fill; pos ( ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) + ( X_BL (= ( <pos> . (1, 0) )) * (1, 0) ) ) + (0, 0.5) ) |
| DoMorph | id <arg> frame_corner_BR_fill; pos ( ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) + ( X_BR (= ( <pos> . (1, 0) )) * (1, 0) ) ) + (-0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_TL_fill; pos ( ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) + ( X_TL (= ( <pos> . (1, 0) )) * (1, 0) ) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_TR_fill; pos ( ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, -1) + ( X_TR (= ( <pos> . (1, 0) )) * (1, 0) ) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_BL_fill; pos ( ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) + ( X_BL (= ( <pos> . (1, 0) )) * (1, 0) ) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_BR_fill; pos ( ( height_side (= ( ( frame_height (= ( frame_height (= min_height (= ( <height> * 2 ))) + 1 )) / 2 ) - ( min_height (= ( <height> * 2 )) / 2 ) )) * (0, 1) + ( X_BR (= ( <pos> . (1, 0) )) * (1, 0) ) ) - (0.5, 0.5) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_L>; pos pos_left (= ( <offset_side> * (-1, 0) )); just [right, bottom]; rgba <frame_rgba>; z_priority <z_priority> |
| DoMorph | id <arg> id; pos ( pos_left (= ( <offset_side> * (-1, 0) )) - ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_L_fill>; pos pos_left (= ( <offset_side> * (-1, 0) )); just [right, bottom]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ) |
| DoMorph | id <arg> id; pos ( pos_left (= ( <offset_side> * (-1, 0) )) - ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_L>; pos pos_left (= ( <offset_side> * (-1, 0) )); just [left, bottom]; rgba <frame_rgba>; z_priority <z_priority> flip_v |
| DoMorph | id <arg> id; pos ( ( -1 * pos_left (= ( <offset_side> * (-1, 0) )) ) + ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_L_fill>; pos pos_left (= ( <offset_side> * (-1, 0) )); just [left, bottom]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ); flip_v |
| DoMorph | id <arg> id; pos ( ( -1 * pos_left (= ( <offset_side> * (-1, 0) )) ) + ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_L>; pos pos_right (= ( <offset_side> * (1, 0) )); just [right, top]; rgba <frame_rgba>; z_priority <z_priority> flip_h |
| DoMorph | id <arg> id; pos ( pos_left (= ( <offset_side> * (-1, 0) )) + ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (-1, 0) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_L_fill>; pos pos_right (= ( <offset_side> * (1, 0) )); just [right, top]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ); flip_h |
| DoMorph | id <arg> id; pos ( pos_left (= ( <offset_side> * (-1, 0) )) + ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (-1, 0) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_L>; pos pos_right (= ( <offset_side> * (1, 0) )); just [left, top]; rgba <frame_rgba>; z_priority <z_priority> flip_v flip_h |
| DoMorph | id <arg> id; pos ( ( -1 * pos_left (= ( <offset_side> * (-1, 0) )) ) + ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) ) |
| element | Type SpriteElement; parent <cont_id>; texture <ui_frame_side_L_fill>; pos pos_right (= ( <offset_side> * (1, 0) )); just [left, top]; rgba <fill_rgba>; z_priority ( <z_priority> - 1 ); flip_v flip_h |
| DoMorph | id <arg> id; pos ( ( -1 * pos_left (= ( <offset_side> * (-1, 0) )) ) + ( width_tops (= ( ( frame_width (= ( frame_width (= min_width (= ( <width> * 2 ))) + 1 )) / 2 ) - ( min_width (= ( <width> * 2 )) / 2 ) )) * (1, 0) ) ) |
| DoMorph | id <arg> frame_corner_TL_fill; pos ( ( X_TL (= ( <pos> . (1, 1) )) * (1, 0) ) + (0, -0.5) ) |
| DoMorph | id <arg> frame_corner_TR_fill; pos ( ( X_TR (= ( <pos> . (1, 1) )) * (1, 0) ) + (-0.5, -0.5) ) |
| DoMorph | id <arg> frame_corner_BL_fill; pos ( ( X_BL (= ( <pos> . (1, 1) )) * (1, 0) ) + (0, 0.5) ) |
| DoMorph | id <arg> frame_corner_BR_fill; pos ( ( X_BR (= ( <pos> . (1, 1) )) * (1, 0) ) + (-0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_TL_fill; pos ( ( X_TL (= ( <pos> . (1, 1) )) * (1, 0) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_TR_fill; pos ( ( X_TR (= ( <pos> . (1, 1) )) * (1, 0) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_BL_fill; pos ( ( X_BL (= ( <pos> . (1, 1) )) * (1, 0) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> frame_corner_BR_fill; pos ( ( X_BR (= ( <pos> . (1, 1) )) * (1, 0) ) - (0.5, 0.5) ) |
| DoMorph | id <arg> cont_id; rot_angle 90; time 5 |

#### `create_wide_ui_frame`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; id dummy_white; parent root_window; texture white; pos (0, 0); dims (1280, 720); just [left, top]; rgba g_menu_colors.white (= [230, 230, 230, 255]); z_priority 0 |

#### `create_gamertag_frame`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent <parent>; pos ( (0, 0) + <pos> + offset (= ( ( <text_width> * (-0.5, 0) ) + ( <text_height> * (0, 0.5) ) + ( vfudge (= -2) * (0, 1) ) )) ); z_priority <z> |
| element | Type SpriteElement; parent gamerframe_container (= <id>); texture Control_pill_body; pos (0, 0); dims dims (= ( ( <text_width> * (1, 0) ) + ( <text_height> * (0, 1) ) )); just [center, center]; rgba <rgba> |
| element | Type SpriteElement; parent gamerframe_container (= <id>); texture Control_pill_end; pos ( (0, 0) + ( <text_width> * (0.5, 0) ) ); dims ( (16, 0) + ( <text_height> * (0, 1) ) ); just [left, center]; rgba <rgba> |
| element | Type SpriteElement; parent gamerframe_container (= <id>); texture Control_pill_end; pos ( (0, 0) - ( <text_width> * (0.5, 0) ) ); dims ( (16, 0) + ( <text_height> * (0, 1) ) ); just [right, center]; rgba <rgba> flip_v |

### ui_physics.qb


#### `create_ui_physics_test`

| Call | Values |
| --- | --- |
| backdrop | texture white; rgba [50, 50, 50, 255] |
| menu | menu_pos (0, 0); scrollid scrolling_ui_physics_test; vmenuid vmenu_ui_physics_test; use_backdrop 0; exclusive_device <primary_controller> |
| element | Type TextElement; id test_type_text; parent root_window; font text_a1; Text 'GRAVITY & DRAG'; pos (320, 100); scale 0.75; rgba [210, 210, 210, 250]; z_priority 100 |
| element | Type physicselement; id slime_container; parent root_window; pos (450, 50); mass 40; center (63, 63); radius 89.1; elasticity 0.75; check_screen_collision apply_gravity apply_drag |
| element | Type SpriteElement; id slime; parent slime_container; texture slime; pos (0, 0); just [left, top]; z_priority 30 |
| element | Type physicselement; id weight_container; parent root_window; pos (650, 50); mass 100; center (63, 63); radius 89.1; elasticity 0.25; check_screen_collision apply_gravity apply_drag |
| element | Type SpriteElement; id weight; parent weight_container; texture weight; pos (0, 0); just [left, top]; z_priority 30 |
| element | Type TextElement; id test_type_text; parent root_window; font text_a1; Text 'INITIAL FORCE WITH FANS ON CORNERS'; pos (460, 100); scale 0.75; rgba [210, 210, 210, 250]; z_priority 100 |
| element | Type physicselement; id snake_test_container; parent root_window; pos (550, 100); mass 40; center (63, 63); radius 89.1; elasticity 0.75; initial_force (-2000000, -1500000); apply_gravity |
| RunScriptOnScreenElement | id <id> |
| element | Type SpriteElement; id snake_head; parent snake_test_container; texture slime; pos (0, 0); just [left, top]; z_priority 30 |
| RunScriptOnScreenElement | id snake_test_container apply_positional_force; params { id = snake_test_container force_pos = (1160, 640) force = (-150000, 0) dist = 40 horizontal } |
| RunScriptOnScreenElement | id snake_test_container apply_positional_force; params { id = snake_test_container force_pos = (1160, 640) force = (0, -150000) dist = 40 vertical } |
| RunScriptOnScreenElement | id snake_test_container apply_positional_force; params { id = snake_test_container force_pos = (1200, 120) force = (-150000, 0) dist = 40 horizontal } |
| RunScriptOnScreenElement | id snake_test_container apply_positional_force; params { id = snake_test_container force_pos = (1200, 120) force = (0, 150000) dist = 40 vertical } |
| RunScriptOnScreenElement | id snake_test_container apply_positional_force; params { id = snake_test_container force_pos = (80, 80) force = (150000, 0) dist = 40 horizontal } |
| RunScriptOnScreenElement | id snake_test_container apply_positional_force; params { id = snake_test_container force_pos = (80, 80) force = (0, 150000) dist = 40 vertical } |
| RunScriptOnScreenElement | id snake_test_container apply_positional_force; params { id = snake_test_container force_pos = (120, 600) force = (150000, 0) dist = 40 horizontal } |
| RunScriptOnScreenElement | id snake_test_container apply_positional_force; params { id = snake_test_container force_pos = (120, 600) force = (0, -150000) dist = 40 vertical } |
| element | Type TextElement; id test_type_text; parent root_window; font text_a1; Text 'YOU ROCK TEST'; pos (320, 100); scale 0.75; rgba [210, 210, 210, 250]; z_priority 100 |

### improv2_scripts.qb


#### `improv2mode_startup`

| Call | Values |
| --- | --- |
| element | Type TextElement; id solo_text; parent hud_window; font text_a1; Text 'Solo Score: 0'; pos (48, 530); scale 1; just [left, top]; rgba [210, 210, 210, 250]; z_priority 100 |
| SetScreenElementProps | id solo_text; Text <run> |
| SetScreenElementProps | id solo_text; Text <run> |

### screenelemmasks.qb


#### `CreateMaskedScreenElements`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; rgba <mask_rgba>; alpha <mask_alpha>; z_priority 1; blend add; <mask_element>; base_pass |
| element | z_priority 1; <mask_element> |

#### `CreateMaskedScreenElement`

| Call | Values |
| --- | --- |
| element | blend blend (= <multi_blend>) second_pass; <...> no_zwrite |

### gfxutils.qb


#### `HiResScreenshot`

| Call | Values |
| --- | --- |
| DoMorph | id root_window; alpha 1 |

#### `CubeMapScreenshots`

| Call | Values |
| --- | --- |
| DoMorph | id root_window; alpha 0 |
| DoMorph | id root_window; alpha 1 |

### graphic_test.qb


#### `launch_graphic_test`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id player1_panel_container; alpha 0 |
| element | Type containerelement; id graphic_test_anchor; parent root_window; pos (0, 0); scale 1; alpha 1; z_priority 5000 |
| SetScreenElementProps | id graphic_test_anchor; replace_handlers |
| DoScreenElementMorph | id graphic_test_anchor; alpha 1 |
| element | Type SpriteElement; id element (= ( elements (= [test_graphic1, test_graphic2, test_graphic3, test_graphic4]) [i (= 0)] )); parent graphic_test_anchor; texture ( textures (= [graphic_test, graphic_test2, graphic_test3, graphic_test4]) [i (= 0)] ); pos (320, 224) |

#### `test_graphic_move`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id graphic_test_selection (= test_graphic1); pos ( delta (= ( (-1, 0) * graphic_test_speed )) + <pos> ); time 0 |

#### `test_graphic_scale`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id graphic_test_selection (= test_graphic1); scale ( scale (= ( <scale> * (1, 1) )) + delta (= ( (0, 1) * ( graphic_test_speed / ( <height> / scale (= ( <scale> * (1, 1) )) [1] ) ) )) ); time 0 |
| DoScreenElementMorph | id graphic_test_selection (= test_graphic1); scale ( scale (= ( <scale> * (1, 1) )) - delta (= ( (0, 1) * ( graphic_test_speed / ( <height> / scale (= ( <scale> * (1, 1) )) [1] ) ) )) ); time 0 |

#### `test_graphic_z`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id graphic_test_selection (= test_graphic1); z_priority ( <z_priority> + 1 ) |
| SetScreenElementProps | id graphic_test_selection (= test_graphic1); z_priority ( <z_priority> - 1 ) |

#### `destroy_graphic_test`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id player1_panel_container; alpha 1 |
| DoScreenElementMorph | id graphic_test_anchor; alpha 0 |

### softassert.qb


#### `soft_assert_message`

| Call | Values |
| --- | --- |
| element | Type containerelement; id soft_assert_anchor; parent root_window; z_priority 10000 |
| element | Type SpriteElement; parent soft_assert_anchor; pos (0, 0); dims (1280, 720); just [left, top]; rgba [0, 0, 0, 70] |
| element | Type TextElement; parent soft_assert_anchor; font text_a1; Text "\c2ASSERTION:"; pos (640, 40); scale 0.65000004; just [center, top]; rgba [255, 255, 255, 255]; alpha 1; z_priority 10002 |
| element | Type textblockelement; parent soft_assert_anchor; font text_a1; Text <message>; pos (100, 90); dims (880, 0); scale 0.6; just [left, top]; internal_just [left, top]; rgba [255, 255, 255, 255]; alpha 1; allow_expansion |
| element | Type vscrollingmenu; id soft_assert_callstack_v; parent soft_assert_anchor; pos ( (120, 90) + ( <height> * (0, 0.85) ) ); dims (840, 100); just [left, top]; z_priority 10005 |
| element | Type vmenu; id soft_assert_callstack; parent soft_assert_callstack_v; internal_just [left, top]; dont_allow_wrap |
| element | Type textblockelement; parent soft_assert_callstack; font text_a1; Text ( <callstack> [i (= 0)] ); dims (880, 0); scale 0.6; just [left, top]; internal_just [left, top]; rgba [160, 160, 255, 255]; allow_expansion |
| element | Type SpriteElement; parent soft_assert_anchor; pos (640, 40); dims (1100, 720); just [center, top]; rgba [0, 0, 0, 70] |
| RunScriptOnScreenElement | id soft_assert_anchor soft_assert_keep_player_paused |

### igccameradetails.qb


#### `igc_camera_update_frame_count`

| Call | Values |
| --- | --- |
| element | Type containerelement; id igc_camera_frame_info; parent root_window; z_priority 10000 |
| element | Type TextElement; parent igc_camera_frame_info; font text_a1; Text ''; pos (25, 400); scale 0.8; just [left, center]; rgba [60, 60, 100, 100]; local_id counter1 |
| element | Type TextElement; parent igc_camera_frame_info; font text_a1; Text ''; pos (25, 418); scale 0.8; just [left, center]; rgba [60, 60, 100, 100]; local_id counter2 |
| SetScreenElementProps | id { igc_camera_frame_info child = counter1 } |
| SetScreenElementProps | id { igc_camera_frame_info child = counter2 } |

### xboxlivemenu_friends.qb


#### `xboxlive_menu_friends_refresh`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id vmenu_id (= <vmenu_id>) |

#### `xboxlive_menu_friends_arrow_add`

| Call | Values |
| --- | --- |
| element | Type TextElement; parent friends_vmenu; font ( <item_props> . font ); Text Text (= ""); scale 1; just [left, top]; rgba [128, 128, 128, 128]; z_priority 2; local_id id (= padding); tags { tag_grid_x = 1000 } |

#### `xboxlive_menu_friends_separator_add`

| Call | Values |
| --- | --- |
| element | Type containerelement; parent current_menu; dims (640, 23); just [left, top]; alpha 0.6; not_focusable |
| element | Type TextElement; parent parent_id (= <id>); font ( <item_props> . font ); Text <Text>; pos (60, 3); scale ( <item_props> . scale ); just [left, top]; rgba ( <item_props> . unhighlight_rgba ); z_priority 2; local_id Text; not_focusable |

#### `xboxlive_menu_friends_item_add`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id <item_container_id>; tags { tag_grid_x = tag_grid_x (= 0) } |
| element | Type TextElement; parent <item_container_id>; font text_a1; Text "test"; pos (20, 0); scale text_scale (= <scale>); just [left, center]; local_id cash |
| SetScreenElementProps | id { current_menu child = <player_id> } |
| SetScreenElementProps | id { current_menu child = <player_id> } replace_handlers |
| SetScreenElementProps | id { current_menu child = { <player_id> child = Text } }; Text <player_name> |
| SetScreenElementProps | id { current_menu child = { <player_id> child = cash } }; Text <player_cash_string>; z_priority 100 |

#### `xboxlive_menu_friends_item_add_sprite`

| Call | Values |
| --- | --- |
| element | Type SpriteElement; parent { current_menu child = <player_id> }; texture texture (= ( <options> [i (= 0)] . texture )); pos <pos>; scale <scale>; just [left, center]; rgba <rgba>; local_id <local_id> |

#### `xboxlive_menu_friends_item_focus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { <ObjID> child = cash }; rgba ( goal_ui_scheme . main ) |

#### `xboxlive_menu_friends_item_unfocus`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id { <ObjID> child = cash }; rgba [128, 128, 128, 240] |

#### `xboxlive_menu_friends_blink_arrow`

| Call | Values |
| --- | --- |
| DoScreenElementMorph | id <resolved_id>; alpha 0 |
| DoScreenElementMorph | id <resolved_id>; alpha 1; time 0.3 |

### utils.qb


#### `DisplayAnimCacheState`

| Call | Values |
| --- | --- |
| element | Type containerelement; id AnimCacheAnchor; parent root_window; pos root_pos (= ( <display_offset> + (25, 40) )); just [center, center]; internal_just [left, center] |
| element | Type TextElement; id PriCachedText; parent AnimCacheAnchor; font dialog; Text 'Animation Cache Priority Distribution:'; pos (0, -30); just [left, top]; rgba [120, 120, 120, 255] |
| element | Type TextElement; id PriCachedLine; parent AnimCacheAnchor; font dialog; Text '-----------------------------------------'; pos (0, -21); just [left, top]; rgba [120, 120, 120, 255] |
| element | Type SpriteElement; id bar_id (= ( ( priority_ranges (= [) [i (= 0)] ) . bar )); parent AnimCacheAnchor; texture white; font dialog; pos (0, 0); scale (50, 5); just [left, top]; rgba bar_rgba (= [255, 0, 0, 50]) |
| element | Type TextElement; id NumCachedText; parent AnimCacheAnchor; font dialog; Text "-- Total Cached Anims:"; pos (0, 30); just [left, top]; rgba [120, 0, 120, 255] |
| element | Type TextElement; id HitsCachedText; parent AnimCacheAnchor; font dialog; Text "-- Cache Hits:"; pos (0, 60); just [left, top]; rgba [20, 255, 20, 255] |
| element | Type TextElement; id MissesCachedText; parent AnimCacheAnchor; font dialog; Text "-- Cache Misses:"; pos (0, 90); just [left, top]; rgba [255, 20, 20, 255] |

#### `UpdateAnimCacheState`

| Call | Values |
| --- | --- |
| DoMorph | id <arg> bar_id; scale new_scale (= ( (1, 5) + ( <priority_count> * (10, 0) ) )); time 0.2 |
| SetScreenElementProps | id NumCachedText; Text <num_cached_text> |
| SetScreenElementProps | id HitsCachedText; Text <hits_cached_text> |
| SetScreenElementProps | id MissesCachedText; Text <misses_cached_text> |

#### `DisplayFeelerStats`

| Call | Values |
| --- | --- |
| element | Type containerelement; id FeelerStatsAnchor; parent root_window; pos root_pos (= ( <display_offset> + (25, 40) )); just [center, center]; internal_just [left, center] |
| element | Type TextElement; id PriCachedText; parent FeelerStatsAnchor; font dialog; Text 'Feeler Stats:'; pos (0, -30); just [left, top]; rgba [120, 120, 120, 255] |
| element | Type TextElement; id PriCachedLine; parent FeelerStatsAnchor; font dialog; Text '-----------------------------------------'; pos (0, -21); just [left, top]; rgba [120, 120, 120, 255] |
| element | Type TextElement; id NumFeelersText; parent FeelerStatsAnchor; font dialog; Text "-- Total Feelers Cast:"; pos (0, 30); just [left, top]; rgba [120, 0, 120, 255] |
| element | Type TextElement; id NumFeelersTimeText; parent FeelerStatsAnchor; font dialog; Text "---- Time:"; pos (0, 60); just [left, top]; rgba [120, 0, 120, 255] |
| element | Type TextElement; id HitsCachedText; parent FeelerStatsAnchor; font dialog; Text "-- Cached Feelers:"; pos (0, 90); just [left, top]; rgba [20, 255, 20, 255] |
| element | Type TextElement; id HitsCachedTimeText; parent FeelerStatsAnchor; font dialog; Text "---- Time:"; pos (0, 120); just [left, top]; rgba [20, 255, 20, 255] |
| element | Type TextElement; id UnCachedText; parent FeelerStatsAnchor; font dialog; Text "-- Uncached Feelers:"; pos (0, 150); just [left, top]; rgba [255, 20, 20, 255] |
| element | Type TextElement; id UnCachedTimeText; parent FeelerStatsAnchor; font dialog; Text "---- Time:"; pos (0, 180); just [left, top]; rgba [255, 20, 20, 255] |

#### `UpdateFeelerStats`

| Call | Values |
| --- | --- |
| SetScreenElementProps | id NumFeelersText; Text <num_cached_text> |
| SetScreenElementProps | id HitsCachedText; Text <hits_cached_text> |
| SetScreenElementProps | id UnCachedText; Text <misses_cached_text> |
| SetScreenElementProps | id NumFeelersTimeText; Text <num_cached_time_text> |
| SetScreenElementProps | id HitsCachedTimeText; Text <hits_cached_time_text> |
| SetScreenElementProps | id UnCachedTimeText; Text <misses_cached_time_text> |
