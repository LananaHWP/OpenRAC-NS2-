/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Ratchet & Clank's hook points (docs/port/MODS.md, section 4): for each, its name, its signature
 * as openrac_api.hook takes it, and the type of a replacement. Each disc's table of them is the
 * `hook` rows of port/game/rac1-<version>/libraries.tsv; every hook point here is on both discs
 * (PAL and NTSC-U) unless it says otherwise. The comments say what the game's function does; the
 * addresses are the PAL disc's (games/rac1's names).
 *
 * Parameters are as the port translates the game: u32 is a game address or an unsigned word, i32 an
 * int, f32 a float.
 *
 * Each hook point has three names here: OPENRAC_RAC1_HOOK_<name>, the string openrac_api.hook takes;
 * OPENRAC_RAC1_SIG_<name>, its signature string; and openrac_rac1_<name>, the type of a function
 * that can replace it. OPENRAC_RAC1_HOOK takes them together. The points are in the order they
 * were added. The first six came with interface 1.0; the rest were added to the 1.x line without a
 * minor of their own, because the table does not change: on a port that lacks one, openrac_api.hook
 * returns OPENRAC_HOOK_UNKNOWN, and the mod decides whether to go on without it.
 */
#ifndef OPENRAC_GAMES_RAC1_H
#define OPENRAC_GAMES_RAC1_H

#include "openrac/openrac_mod.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------------------------ *
 * The first hook points (interface 1.0)
 * ------------------------------------------------------------------------------------------ */

/* Pad_ProcessReport (func_002181F0): one pad report into the pad's state (PadState, at pad), each
 * poll, before the tick reads it. */
#define OPENRAC_RAC1_HOOK_Pad_ProcessReport "Pad_ProcessReport"
#define OPENRAC_RAC1_SIG_Pad_ProcessReport "void(u32,u32,i32)"
typedef void (*openrac_rac1_Pad_ProcessReport)(
    openrac_gaddr pad, openrac_gaddr report, int32_t size
);

/* Hero_UpdateMotionInput (func_L00_00211D28): the stick read into the hero, early in his update
 * each tick. */
#define OPENRAC_RAC1_HOOK_Hero_UpdateMotionInput "Hero_UpdateMotionInput"
#define OPENRAC_RAC1_SIG_Hero_UpdateMotionInput "void()"
typedef void (*openrac_rac1_Hero_UpdateMotionInput)(void);

/* Hero_TurnToHeading (func_L00_002124E8): eases the hero's facing (+0x98) toward his move yaw
 * (+0x180). */
#define OPENRAC_RAC1_HOOK_Hero_TurnToHeading "Hero_TurnToHeading"
#define OPENRAC_RAC1_SIG_Hero_TurnToHeading "void(i32,f32,f32,f32)"
typedef void (*openrac_rac1_Hero_TurnToHeading)(
    int32_t mode, float accel, float damping, float limit
);

/* Hero_SetPlanarVelocity (func_L00_00212790): the hero's velocity at his ground speed along an
 * angle; an angle above pi means his facing. */
#define OPENRAC_RAC1_HOOK_Hero_SetPlanarVelocity "Hero_SetPlanarVelocity"
#define OPENRAC_RAC1_SIG_Hero_SetPlanarVelocity "void(f32)"
typedef void (*openrac_rac1_Hero_SetPlanarVelocity)(float angle);

/* FollowCamera_ApplyOverrides (func_L00_002E74B0): the follow camera's per-tick requests from the
 * hero's state; the camera moby's update calls it before it places the eye. */
#define OPENRAC_RAC1_HOOK_FollowCamera_ApplyOverrides "FollowCamera_ApplyOverrides"
#define OPENRAC_RAC1_SIG_FollowCamera_ApplyOverrides "void(u32)"
typedef void (*openrac_rac1_FollowCamera_ApplyOverrides)(openrac_gaddr camera);

/* Hero_AdvanceAnimation (func_L00_00232EF0): Ratchet's animation moved on by his animation speed,
 * once a tick after his state's update. */
#define OPENRAC_RAC1_HOOK_Hero_AdvanceAnimation "Hero_AdvanceAnimation"
#define OPENRAC_RAC1_SIG_Hero_AdvanceAnimation "void()"
typedef void (*openrac_rac1_Hero_AdvanceAnimation)(void);

/* ------------------------------------------------------------------------------------------ *
 * Hook points added to the 1.x line (the table is unchanged: check openrac_api.hook's result)
 * ------------------------------------------------------------------------------------------ */

/* Item_Give (func_L00_002618D8, rac1.item.give): gives the player item id (GiveItem): its owned
 * and obtained bytes, its banner, its starting ammo, its vendor stock mark and the quick select;
 * equip non-zero also puts it in hand. Every item the game gives goes through it but the
 * Persuader's. */
#define OPENRAC_RAC1_HOOK_Item_Give "Item_Give"
#define OPENRAC_RAC1_SIG_Item_Give "void(i32,i32)"
typedef void (*openrac_rac1_Item_Give)(int32_t id, int32_t equip);

/* Planet_Unlock (func_L00_00261848, rac1.planet.unlock): unlocks a planet's coordinates
 * (UnlockPlanet): its flag, the galaxy list, and its banner unless it is the planet the player
 * is on. */
#define OPENRAC_RAC1_HOOK_Planet_Unlock "Planet_Unlock"
#define OPENRAC_RAC1_SIG_Planet_Unlock "void(i32)"
typedef void (*openrac_rac1_Planet_Unlock)(int32_t planet);

/* Vendor_InitLevelStock (func_L00_0023DB30, rac1.vendor.init_level_stock): the vendor's stock at
 * each level start (VendorStockLevelInit): the Bomb Glove while the player has none, the level's
 * new weapon. */
#define OPENRAC_RAC1_HOOK_Vendor_InitLevelStock "Vendor_InitLevelStock"
#define OPENRAC_RAC1_SIG_Vendor_InitLevelStock "void()"
typedef void (*openrac_rac1_Vendor_InitLevelStock)(void);

/* Vendor_BuildItemList (func_L00_0029B770, rac1.vendor.build_item_list): the vendor menu's list
 * from the stock and the items owned (VendorBuildItemList), each time it opens and after each
 * purchase; skip_unflagged leaves out what is for sale. */
#define OPENRAC_RAC1_HOOK_Vendor_BuildItemList "Vendor_BuildItemList"
#define OPENRAC_RAC1_SIG_Vendor_BuildItemList "void(i32)"
typedef void (*openrac_rac1_Vendor_BuildItemList)(int32_t skip_unflagged);

/* GoldBolts_CountCollected (func_002160E0, rac1.gold_bolt.count_collected): the gold bolts
 * collected, at most 40 (count_nonzero_entries_up_to_40): the pause screen's count; the unspent
 * ones are this less 4 per gold weapon. */
#define OPENRAC_RAC1_HOOK_GoldBolts_CountCollected "GoldBolts_CountCollected"
#define OPENRAC_RAC1_SIG_GoldBolts_CountCollected "i32()"
typedef int32_t (*openrac_rac1_GoldBolts_CountCollected)(void);

/* GoldBolts_CountUnspent (rac1.gold_bolt.count_unspent): gold bolts available to spend. */
#define OPENRAC_RAC1_HOOK_GoldBolts_CountUnspent "GoldBolts_CountUnspent"
#define OPENRAC_RAC1_SIG_GoldBolts_CountUnspent "i32()"
typedef int32_t (*openrac_rac1_GoldBolts_CountUnspent)(void);

/* Hero_TakeDamage (func_L00_002056D8, rac1.player.take_damage): takes hit points off the hero's
 * health, at most one a call (none for 0), then the HUD's health bank. Every hit but the instant
 * kills. */
#define OPENRAC_RAC1_HOOK_Hero_TakeDamage "Hero_TakeDamage"
#define OPENRAC_RAC1_SIG_Hero_TakeDamage "void(i32)"
typedef void (*openrac_rac1_Hero_TakeDamage)(int32_t amount);

/* Moby_GetHitMessage (func_L00_0025B478, rac1.combat.get_hit): the hit pending on a moby
 * (MobyGetHitMessage): the record of the last hit posted to it (+0x20 the attacker, +0x24 the
 * flags, +0x2C the damage, an f32) when its flags match mask, else 0; the hit is dropped unless
 * keep. Read each tick, so a hit may be read more than once. */
#define OPENRAC_RAC1_HOOK_Moby_GetHitMessage "Moby_GetHitMessage"
#define OPENRAC_RAC1_SIG_Moby_GetHitMessage "u32(u32,i32,i32)"
typedef openrac_gaddr (*openrac_rac1_Moby_GetHitMessage)(
    openrac_gaddr moby, int32_t mask, int32_t keep
);

/* Weapon_TakeAmmo (func_L00_00234638, rac1.weapon.take_ammo): takes ammo from an item for a shot
 * (TakeAmmo; -1 the item in hand): 1 when taken, 0 when there is too little. */
#define OPENRAC_RAC1_HOOK_Weapon_TakeAmmo "Weapon_TakeAmmo"
#define OPENRAC_RAC1_SIG_Weapon_TakeAmmo "i32(i32,i32)"
typedef int32_t (*openrac_rac1_Weapon_TakeAmmo)(int32_t item, int32_t amount);

/* Weapon_Blaster_PickTarget (func_L00_002B5998, rac1.weapon.blaster.pick_target): The Blaster's auto-aim target (select_blaster_auto_aim_target: the nearest creature within 20 units and about 9 degrees of the heading, in sight; writes the yaw and pitch toward it). */
#define OPENRAC_RAC1_HOOK_Weapon_Blaster_PickTarget "Weapon_Blaster_PickTarget"
#define OPENRAC_RAC1_SIG_Weapon_Blaster_PickTarget "u32(i32,u32,u32,u32)"
typedef openrac_gaddr (*openrac_rac1_Weapon_Blaster_PickTarget)(int32_t ignore, openrac_gaddr from, openrac_gaddr yaw, openrac_gaddr pitch);

/* Weapon_Ryno_PickTarget (func_L00_002CD7B0, rac1.weapon.ryno.pick_target): A R.Y.N.O. missile's target (select_ryno_target: within the range and angles its caller gives, in sight, not one of the salvo's seven). */
#define OPENRAC_RAC1_HOOK_Weapon_Ryno_PickTarget "Weapon_Ryno_PickTarget"
#define OPENRAC_RAC1_SIG_Weapon_Ryno_PickTarget "u32(u32,u32,u32,f32,f32,f32)"
typedef openrac_gaddr (*openrac_rac1_Weapon_Ryno_PickTarget)(openrac_gaddr pos, openrac_gaddr aim, openrac_gaddr skip, float max_yaw, float max_pitch, float max_distance);

/* Weapon_GoldDevastator_PickTarget (func_L00_002B1290, rac1.weapon.gold_devastator.pick_target): The gold Devastator missile's target (select_gold_devastator_missile_target: within 40 units, in a cone that widens with the weapon's level, in sight; written into its data). */
#define OPENRAC_RAC1_HOOK_Weapon_GoldDevastator_PickTarget "Weapon_GoldDevastator_PickTarget"
#define OPENRAC_RAC1_SIG_Weapon_GoldDevastator_PickTarget "void(u32,u32,u32)"
typedef void (*openrac_rac1_Weapon_GoldDevastator_PickTarget)(openrac_gaddr missile, openrac_gaddr data, openrac_gaddr skip);

/* Weapon_Drone_PickTarget (func_L00_002CF3D8, rac1.weapon.drone.pick_target): A drone's target (select_nearest_drone_target: the nearest enemy within 4 to 6 units, not one of the nine others' targets). */
#define OPENRAC_RAC1_HOOK_Weapon_Drone_PickTarget "Weapon_Drone_PickTarget"
#define OPENRAC_RAC1_SIG_Weapon_Drone_PickTarget "u32(u32,u32)"
typedef openrac_gaddr (*openrac_rac1_Weapon_Drone_PickTarget)(openrac_gaddr from, openrac_gaddr skip);

/* Moby_RecordDeath (func_L00_002584A8, rac1.moby.record_death): records a placed moby's death
 * or a crate's break (SetDeathBits: its killed bits, none for a save id below 0) and drops its
 * bolts, about the s16 at +0xB4, which it then clears. */
#define OPENRAC_RAC1_HOOK_Moby_RecordDeath "Moby_RecordDeath"
#define OPENRAC_RAC1_SIG_Moby_RecordDeath "void(u32,i32,i32)"
typedef void (*openrac_rac1_Moby_RecordDeath)(openrac_gaddr moby, int32_t flags, int32_t index);

/* Level_LoadGameplay (func_L00_002422D8, rac1.level.load_gameplay): loads a level's gameplay
 * file (LoadLevelGameplay), once per level start: after it every placed moby exists and none has
 * run. Returns the heap cursor. */
#define OPENRAC_RAC1_HOOK_Level_LoadGameplay "Level_LoadGameplay"
#define OPENRAC_RAC1_SIG_Level_LoadGameplay "u32(i32)"
typedef openrac_gaddr (*openrac_rac1_Level_LoadGameplay)(int32_t full);

/* Hero_ApproachSpeed (func_L00_00212740, rac1.player.approach_speed): eases the hero's ground
 * speed (+0x194) toward his target speed (+0x190) by up below it and down above it, each tick he
 * moves on foot. */
#define OPENRAC_RAC1_HOOK_Hero_ApproachSpeed "Hero_ApproachSpeed"
#define OPENRAC_RAC1_SIG_Hero_ApproachSpeed "void(f32,f32)"
typedef void (*openrac_rac1_Hero_ApproachSpeed)(float up, float down);

/* Ship_TravelTo (func_L00_00290030, rac1.ship.travel_to): the ship's travel from the planet
 * select (ShipTravelTo), once its menu closes: to the planet it is on, the landing again (as
 * backing out of the select does); to another, the save to the card and the ship's flight out of
 * the level, which then ends and flies to dest. */
#define OPENRAC_RAC1_HOOK_Ship_TravelTo "Ship_TravelTo"
#define OPENRAC_RAC1_SIG_Ship_TravelTo "void(i32)"
typedef void (*openrac_rac1_Ship_TravelTo)(int32_t dest);

/* Moby_CollectBolt (func_L00_002A7E10, rac1.moby.collect_bolt): collects a bolt (collect_bolt),
 * from the bolt update once the bolt reaches the hero: its value (1, or 5 / 20 / 50 for classes
 * 14 / 15 / 16) added to the bolt count and the level's totals, the bolt counter shown, two
 * sparkles. The bolt update deletes the bolt after it, whether or not this ran. */
#define OPENRAC_RAC1_HOOK_Moby_CollectBolt "Moby_CollectBolt"
#define OPENRAC_RAC1_SIG_Moby_CollectBolt "void(u32)"
typedef void (*openrac_rac1_Moby_CollectBolt)(openrac_gaddr bolt);

/* ------------------------------------------------------------------------------------------ *
 * Taking a hook point
 * ------------------------------------------------------------------------------------------ */

/* Takes a hook point by its short name: OPENRAC_RAC1_HOOK(api, mod, Hero_TurnToHeading, my_turn,
 * &s_turn_original). `api` and `mod` are what openrac_mod_load received, `replacement` a function of
 * the hook point's type (openrac_rac1_<point>), and `original` the address of a variable of that
 * type, which receives what the replacement goes on to. Evaluates to openrac_api.hook's result
 * (OPENRAC_HOOK_OK, or the reason). Only during openrac_mod_load. Since 1.0. */
#define OPENRAC_RAC1_HOOK(api, mod, point, replacement, original)                                  \
    (api)->hook(                                                                                   \
        (mod),                                                                                     \
        OPENRAC_RAC1_HOOK_##point,                                                                 \
        OPENRAC_RAC1_SIG_##point,                                                                  \
        (void*)(replacement),                                                                      \
        (void**)(original)                                                                         \
    )

/* ---- generated by sdk/tools/gen_binding.py from sdk/bindings/rac1.json: do not edit ---- */
/* Hook points added since this header was last written by hand, from the binding table.
 * As the others: on a port that lacks one, openrac_api.hook returns OPENRAC_HOOK_UNKNOWN. */

/* Hero_Update: The hero's whole update, once a tick from the level loop
 * (coordinate_hero_frame_update, and its copies update_hero_frame and HeroL03_FrameUpdate in
 * the other families of levels: one hook point): his animation's advance, the stick, his state
 * machine and movement (Hero_UpdateMotionInput), ledges and rails, his state's transitions, his
 * body's easing, his moby and matrices, what he holds and his drawing; it fades out when he
 * leaves the world's bounds. A replacement that does not call the original moves him by itself
 * and shows him with openrac_api.hero_set_pose. */
#define OPENRAC_RAC1_HOOK_Hero_Update "Hero_Update"
#define OPENRAC_RAC1_SIG_Hero_Update "void()"
typedef void (*openrac_rac1_Hero_Update)(void);

/* Help_Request: Queues help message message in the help window's slot (Help_Request): 1 when
 * queued, 0 when it cannot be. Every tutorial and hint of the levels comes through it. A mod
 * may replace the message: call the original with the new id and the same slot, and return its
 * result. The id must be in the level's table; one that is not shows nothing, though the result
 * is still 1. */
#define OPENRAC_RAC1_HOOK_Help_Request "Help_Request"
#define OPENRAC_RAC1_SIG_Help_Request "i32(i32,i32)"
typedef int32_t (*openrac_rac1_Help_Request)(int32_t message, int32_t slot);

/* Ship_InitTransition: Puts the hero in the ship for a landing or take-off
 * (initialize_level_transition_with_audio): the ship's records, the sound, and the chunks to
 * load. On Orxon its choice of chunks goes by whether the O2 Mask is owned. */
#define OPENRAC_RAC1_HOOK_Ship_InitTransition "Ship_InitTransition"
#define OPENRAC_RAC1_SIG_Ship_InitTransition "void(i32)"
typedef void (*openrac_rac1_Ship_InitTransition)(int32_t mode);

/* Level_UpdatePlay: The level's tick in play (handle_pause_input, game mode 0): the pause,
 * freeze and help triggers, then the mobys, the hero, the particles, the camera, the sound, the
 * HUD's elements and the frame counters. A replacement that returns without calling the
 * original holds the world for that tick, as the game's own change of mode does (a mod's menu
 * over a frozen world: the freeze mode, rac1.freeze.update). */
#define OPENRAC_RAC1_HOOK_Level_UpdatePlay "Level_UpdatePlay"
#define OPENRAC_RAC1_SIG_Level_UpdatePlay "void()"
typedef void (*openrac_rac1_Level_UpdatePlay)(void);

/* Freeze_Update: The freeze mode's tick (update_mode_freeze, game mode 4, entered by
 * mode_freeze_init(kind, ...)): the help, prompt and dialog screens over a frozen world, by
 * mode_freeze_info's kind (0 to 8 are the game's). It runs the sound and, once the mode has
 * been left, puts the sounds and the music back on. A mod's own kind runs here, before or after
 * the original. */
#define OPENRAC_RAC1_HOOK_Freeze_Update "Freeze_Update"
#define OPENRAC_RAC1_SIG_Freeze_Update "void()"
typedef void (*openrac_rac1_Freeze_Update)(void);

/* Freeze_Draw: The freeze mode's picture (draw_dialog_background_and_text): the frozen world
 * drawn again with the HUD (the draw mask 0x100FF), then the freeze dialog's dim and box
 * (draw_freeze_message_box). A mod's own freeze kind draws its own here. */
#define OPENRAC_RAC1_HOOK_Freeze_Draw "Freeze_Draw"
#define OPENRAC_RAC1_SIG_Freeze_Draw "void()"
typedef void (*openrac_rac1_Freeze_Draw)(void);

/* Menu_ItemGrid_Update: Moves the pause menu item grid's focus and takes its selection
 * (update_menu_grid_selection), each tick the grid is open. Returns the menu's action. */
#define OPENRAC_RAC1_HOOK_Menu_ItemGrid_Update "Menu_ItemGrid_Update"
#define OPENRAC_RAC1_SIG_Menu_ItemGrid_Update "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_ItemGrid_Update)(uint32_t grid);

/* Menu_ItemGrid_Draw: Draws the pause menu item grid (draw_menu_item_grid). Returns the render-
 * pass flags the menu passes on. */
#define OPENRAC_RAC1_HOOK_Menu_ItemGrid_Draw "Menu_ItemGrid_Draw"
#define OPENRAC_RAC1_SIG_Menu_ItemGrid_Draw "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_ItemGrid_Draw)(uint32_t grid);

/* Menu_ItemSlots_Update: Puts the highlighted item in one of the quick select's eight slots
 * (update_menu_item_slots), in the pause menu's quick select editor. */
#define OPENRAC_RAC1_HOOK_Menu_ItemSlots_Update "Menu_ItemSlots_Update"
#define OPENRAC_RAC1_SIG_Menu_ItemSlots_Update "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_ItemSlots_Update)(uint32_t list);

/* Menu_QuickSelect_Draw: Draws the pause menu's quick select ring (draw_pause_ring). Returns
 * the render-pass flags. */
#define OPENRAC_RAC1_HOOK_Menu_QuickSelect_Draw "Menu_QuickSelect_Draw"
#define OPENRAC_RAC1_SIG_Menu_QuickSelect_Draw "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_QuickSelect_Draw)(uint32_t screen);

/* Menu_QuickSelect_Load: Copies the eight saved quick select items into the pause menu's editor
 * (load_selection_list). */
#define OPENRAC_RAC1_HOOK_Menu_QuickSelect_Load "Menu_QuickSelect_Load"
#define OPENRAC_RAC1_SIG_Menu_QuickSelect_Load "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_QuickSelect_Load)(uint32_t list);

/* Menu_QuickSelect_Store: Copies the editor's eight quick select items (+0x30 of screen) back
 * to the saved quick select (pause_stage_sprite_lists). */
#define OPENRAC_RAC1_HOOK_Menu_QuickSelect_Store "Menu_QuickSelect_Store"
#define OPENRAC_RAC1_SIG_Menu_QuickSelect_Store "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_QuickSelect_Store)(uint32_t screen);

/* Menu_ItemText_Draw: Draws a menu text label from its configuration
 * (render_configured_text_label): the selected item's name and description among others. */
#define OPENRAC_RAC1_HOOK_Menu_ItemText_Draw "Menu_ItemText_Draw"
#define OPENRAC_RAC1_SIG_Menu_ItemText_Draw "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_ItemText_Draw)(uint32_t label);

/* Menu_ItemAmmo_Draw: Draws the selected item's ammo panel in the pause menu
 * (draw_selected_item_ammo). */
#define OPENRAC_RAC1_HOOK_Menu_ItemAmmo_Draw "Menu_ItemAmmo_Draw"
#define OPENRAC_RAC1_SIG_Menu_ItemAmmo_Draw "i32(i32)"
typedef int32_t (*openrac_rac1_Menu_ItemAmmo_Draw)(int32_t screen);

/* Menu_Preview_Bind: Binds the selected item, and what it carries, to the pause menu's preview
 * (update_item_preview_binding). */
#define OPENRAC_RAC1_HOOK_Menu_Preview_Bind "Menu_Preview_Bind"
#define OPENRAC_RAC1_SIG_Menu_Preview_Bind "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_Preview_Bind)(uint32_t preview);

/* Menu_Preview_Update: Makes or replaces the moby of the pause menu's item preview
 * (update_item_preview_moby). */
#define OPENRAC_RAC1_HOOK_Menu_Preview_Update "Menu_Preview_Update"
#define OPENRAC_RAC1_SIG_Menu_Preview_Update "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_Preview_Update)(uint32_t screen);

/* Menu_Preview_DrawAvailable: Draws the preview mobys of the owned, selected item
 * (draw_available_item_preview_mobys). Returns the render-pass flags. */
#define OPENRAC_RAC1_HOOK_Menu_Preview_DrawAvailable "Menu_Preview_DrawAvailable"
#define OPENRAC_RAC1_SIG_Menu_Preview_DrawAvailable "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_Preview_DrawAvailable)(uint32_t screen);

/* Menu_Preview_DrawSelected: Draws the selected item's preview, or the message for an item not
 * owned (draw_item_preview_screen). */
#define OPENRAC_RAC1_HOOK_Menu_Preview_DrawSelected "Menu_Preview_DrawSelected"
#define OPENRAC_RAC1_SIG_Menu_Preview_DrawSelected "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_Preview_DrawSelected)(uint32_t screen);

/* Menu_EquippedPreview_Update: Loads the preview of the gadget or weapon in hand
 * (LoadHandGadget). */
#define OPENRAC_RAC1_HOOK_Menu_EquippedPreview_Update "Menu_EquippedPreview_Update"
#define OPENRAC_RAC1_SIG_Menu_EquippedPreview_Update "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_EquippedPreview_Update)(uint32_t hand);

/* Menu_EquippedPreview_Draw: Draws the pause menu's preview of the hero and what he holds
 * (draw_menu_preview_objects). */
#define OPENRAC_RAC1_HOOK_Menu_EquippedPreview_Draw "Menu_EquippedPreview_Draw"
#define OPENRAC_RAC1_SIG_Menu_EquippedPreview_Draw "i32(u32)"
typedef int32_t (*openrac_rac1_Menu_EquippedPreview_Draw)(uint32_t screen);

/* Hud_QuickSelect_Init: Sets up the quick select's eight-slot selector in play
 * (initialize_eight_slot_hud_selector). */
#define OPENRAC_RAC1_HOOK_Hud_QuickSelect_Init "Hud_QuickSelect_Init"
#define OPENRAC_RAC1_SIG_Hud_QuickSelect_Init "void(u32)"
typedef void (*openrac_rac1_Hud_QuickSelect_Init)(uint32_t selector);

/* Hud_QuickSelect_Update: The quick select in play, each tick
 * (update_hud_item_selector_selection_and_visibility): its focus, whether it shows, and the
 * item chosen. */
#define OPENRAC_RAC1_HOOK_Hud_QuickSelect_Update "Hud_QuickSelect_Update"
#define OPENRAC_RAC1_SIG_Hud_QuickSelect_Update "void(u32)"
typedef void (*openrac_rac1_Hud_QuickSelect_Update)(uint32_t selector);

/* Hud_QuickSelect_Draw: Draws the quick select's item icons in play
 * (draw_hud_item_selector_panel). */
#define OPENRAC_RAC1_HOOK_Hud_QuickSelect_Draw "Hud_QuickSelect_Draw"
#define OPENRAC_RAC1_SIG_Hud_QuickSelect_Draw "i32(u32)"
typedef int32_t (*openrac_rac1_Hud_QuickSelect_Draw)(uint32_t panel);

/* Vendor_MenuUpdate: The vendor's purchase menu, each tick it is open (update_vendor_purchase):
 * buying items and ammo. */
#define OPENRAC_RAC1_HOOK_Vendor_MenuUpdate "Vendor_MenuUpdate"
#define OPENRAC_RAC1_SIG_Vendor_MenuUpdate "void()"
typedef void (*openrac_rac1_Vendor_MenuUpdate)(void);

/* Vendor_InitializeSelected: Sets up the mobys and text of the vendor's selected row
 * (initialize_vendor_selected_item_mobys). */
#define OPENRAC_RAC1_HOOK_Vendor_InitializeSelected "Vendor_InitializeSelected"
#define OPENRAC_RAC1_SIG_Vendor_InitializeSelected "void()"
typedef void (*openrac_rac1_Vendor_InitializeSelected)(void);

/* Ammo_ChooseDrop: Chooses the ammo a dying moby or a broken crate drops (ChooseDropItem):
 * writes the item to out_item and returns how many pickups. */
#define OPENRAC_RAC1_HOOK_Ammo_ChooseDrop "Ammo_ChooseDrop"
#define OPENRAC_RAC1_SIG_Ammo_ChooseDrop "i32(u32,u32)"
typedef int32_t (*openrac_rac1_Ammo_ChooseDrop)(uint32_t moby, uint32_t out_item);

/* Ammo_SpawnDrop: Makes an ammo pickup moby of item at pos (spawn_on_path); amount -1 takes the
 * item's own. Returns the moby, or 0. */
#define OPENRAC_RAC1_HOOK_Ammo_SpawnDrop "Ammo_SpawnDrop"
#define OPENRAC_RAC1_SIG_Ammo_SpawnDrop "u32(u32,i32,i32,i32)"
typedef uint32_t (*openrac_rac1_Ammo_SpawnDrop)(uint32_t pos, int32_t item, int32_t amount, int32_t flags);

/* Save_Prepare: Writes the game's state into a save and starts a full memory card write
 * (prepare_save_game). */
#define OPENRAC_RAC1_HOOK_Save_Prepare "Save_Prepare"
#define OPENRAC_RAC1_SIG_Save_Prepare "void(i32,i32)"
typedef void (*openrac_rac1_Save_Prepare)(int32_t buffer, int32_t slot);

/* Save_RequestAutosave: Writes the save's packets and asks for their memory card update
 * (memcard_Save), as an autosave does. */
#define OPENRAC_RAC1_HOOK_Save_RequestAutosave "Save_RequestAutosave"
#define OPENRAC_RAC1_SIG_Save_RequestAutosave "i32(i32,i32)"
typedef int32_t (*openrac_rac1_Save_RequestAutosave)(int32_t slot, int32_t flags);

/* Save_Restore: Restores a whole save from memory (memcard_RestoreGame); a new game's default
 * state goes through it too. The port keeps the player's options around it
 * (rac1/host/options.c). */
#define OPENRAC_RAC1_HOOK_Save_Restore "Save_Restore"
#define OPENRAC_RAC1_SIG_Save_Restore "void(u32)"
typedef void (*openrac_rac1_Save_Restore)(uint32_t save);

/* Save_RestoreData: Restores one checked save packet (memcard_RestoreData); loading a file
 * calls it directly. Returns non-zero when it took the packet. */
#define OPENRAC_RAC1_HOOK_Save_RestoreData "Save_RestoreData"
#define OPENRAC_RAC1_SIG_Save_RestoreData "i32(u32,i32,u32)"
typedef int32_t (*openrac_rac1_Save_RestoreData)(uint32_t src, int32_t slot, uint32_t table);

/* Save_NewGame: A new game (NewGameInit): the disc's default state, and level 0. The port's
 * --level N runs around it (rac1/host/boot.c). */
#define OPENRAC_RAC1_HOOK_Save_NewGame "Save_NewGame"
#define OPENRAC_RAC1_SIG_Save_NewGame "void()"
typedef void (*openrac_rac1_Save_NewGame)(void);

/* Save_NewGamePlus: Challenge mode's start (load_level_zero_preserving_progress): the game
 * reset to level 0 with the progress it carries kept. */
#define OPENRAC_RAC1_HOOK_Save_NewGamePlus "Save_NewGamePlus"
#define OPENRAC_RAC1_SIG_Save_NewGamePlus "void(i32)"
typedef void (*openrac_rac1_Save_NewGamePlus)(int32_t slot);

/* Save_Serialize: Writes the whole save into out (memcard_MakeWholeSave), with no memory card
 * access. */
#define OPENRAC_RAC1_HOOK_Save_Serialize "Save_Serialize"
#define OPENRAC_RAC1_SIG_Save_Serialize "void(u32)"
typedef void (*openrac_rac1_Save_Serialize)(uint32_t out);

/* Save_UpdateState: The memory card's state machine, each tick (memcard_update_state): saves
 * and loads go through it. */
#define OPENRAC_RAC1_HOOK_Save_UpdateState "Save_UpdateState"
#define OPENRAC_RAC1_SIG_Save_UpdateState "void()"
typedef void (*openrac_rac1_Save_UpdateState)(void);

/* msg_string: Resolves a game message id to its text. A mod may substitute the randomized
 * reward name while the game's reward banner is drawn. */
#define OPENRAC_RAC1_HOOK_msg_string "msg_string"
#define OPENRAC_RAC1_SIG_msg_string "i32(i32)"
typedef int32_t (*openrac_rac1_msg_string)(int32_t id);

/* Vendor_OpenMenu: Opens the vendor purchase menu, including the Gadgetron PDA remote vendor
 * when moby is zero. */
#define OPENRAC_RAC1_HOOK_Vendor_OpenMenu "Vendor_OpenMenu"
#define OPENRAC_RAC1_SIG_Vendor_OpenMenu "void(u32)"
typedef void (*openrac_rac1_Vendor_OpenMenu)(uint32_t moby);

/* Vendor_DrawIconStrip: Draws the Gadgetron vendor's strip of item and ammunition icons,
 * including the selection highlight. The original also advances carousel scrolling. */
#define OPENRAC_RAC1_HOOK_Vendor_DrawIconStrip "Vendor_DrawIconStrip"
#define OPENRAC_RAC1_SIG_Vendor_DrawIconStrip "void()"
typedef void (*openrac_rac1_Vendor_DrawIconStrip)(void);

/* Vendor_DrawDetails: Draws the vendor selected-item name and price panel. */
#define OPENRAC_RAC1_HOOK_Vendor_DrawDetails "Vendor_DrawDetails"
#define OPENRAC_RAC1_SIG_Vendor_DrawDetails "void()"
typedef void (*openrac_rac1_Vendor_DrawDetails)(void);

/* UI_IconFrame: Resolves an icon and animation frame to its HUD sprite frame. */
#define OPENRAC_RAC1_HOOK_UI_IconFrame "UI_IconFrame"
#define OPENRAC_RAC1_SIG_UI_IconFrame "i32(i32,i32)"
typedef int32_t (*openrac_rac1_UI_IconFrame)(int32_t icon, int32_t frame);

/* NPC_TryDialog: Tests an NPC interaction request; identifies the owner of a purchase dialogue. */
#define OPENRAC_RAC1_HOOK_NPC_TryDialog "NPC_TryDialog"
#define OPENRAC_RAC1_SIG_NPC_TryDialog "i32(u32,u32)"
typedef int32_t (*openrac_rac1_NPC_TryDialog)(uint32_t moby, uint32_t request);

/* UI_DrawSprite: Draws a HUD sprite as one packed GIF packet. */
#define OPENRAC_RAC1_HOOK_UI_DrawSprite "UI_DrawSprite"
#define OPENRAC_RAC1_SIG_UI_DrawSprite "void(i32,i32,i32,i32,i32,i32)"
typedef void (*openrac_rac1_UI_DrawSprite)(int32_t frame, int32_t x, int32_t y, int32_t width, int32_t height, int32_t alpha);

/* Pickup_StartScene: Reward acquisition presentation. */
#define OPENRAC_RAC1_HOOK_Pickup_StartScene "Pickup_StartScene"
#define OPENRAC_RAC1_SIG_Pickup_StartScene "void(i32)"
typedef void (*openrac_rac1_Pickup_StartScene)(int32_t scene);

/* GoldCase_StartDemo: Reward acquisition presentation. */
#define OPENRAC_RAC1_HOOK_GoldCase_StartDemo "GoldCase_StartDemo"
#define OPENRAC_RAC1_SIG_GoldCase_StartDemo "void(u32,i32)"
typedef void (*openrac_rac1_GoldCase_StartDemo)(uint32_t moby, int32_t item);

/* Hero_EnterMoveState: Puts the hero into a move state (+0x2084): HeroEnterMoveState in levels
 * 0, 4, 7, 9, 10 and 13, and each other level's own copy of it (hero_set_state), one hook
 * point. It keeps the states before it, clears the item locks (+0x20AC, and +0x20A7 when he is
 * not in a vehicle), sets up the new state's control mode and motion, and starts its animation
 * when force is non-zero. It refuses the change and returns 0 while the hero is dying or in a
 * cutscene, unless force is 2, and for most states while he falls or is hurt with no health
 * left; else it returns 1, or 0 where it passes him on to another state. Every change of his
 * state goes through it: his update, his items, and the mobys and triggers that move him. A
 * replacement can send him to another state by calling the original with that state (0x3F is
 * the slow magnet walk on magnetic ground). Under a multiplayer stand-in the port's guard
 * (hero_grab.c) takes the call first, and a mod does not see it. */
#define OPENRAC_RAC1_HOOK_Hero_EnterMoveState "Hero_EnterMoveState"
#define OPENRAC_RAC1_SIG_Hero_EnterMoveState "i32(i32,i32)"
typedef int32_t (*openrac_rac1_Hero_EnterMoveState)(int32_t state, int32_t force);

/* Hero_ResolveGravityMode: The hero's gravity mode for the tick, which Hero_UpdateMotionInput
 * stores at +0x20B3 as it starts: 0 pulls him along the world's down, 1 along the ground's
 * normal (magnetic ground), 2 along the vector at +0x290. It returns +0x308, which the ground's
 * update sets to 1 on magnetic ground with the Magneboots, but 1 in states 0x3F (the magnet
 * walk), 0x70 and 0x71, and in state 0 on magnetic ground with the Magneboots while he has been
 * in the air for under 4 ticks. Once a tick, in every level. */
#define OPENRAC_RAC1_HOOK_Hero_ResolveGravityMode "Hero_ResolveGravityMode"
#define OPENRAC_RAC1_SIG_Hero_ResolveGravityMode "i32()"
typedef int32_t (*openrac_rac1_Hero_ResolveGravityMode)(void);

/* Hero_UpdateEquippedItems: What the hero holds, once a tick from Hero_Update in every level:
 * it locks item selection and use (+0x20A7, +0x20AC) while he is on magnetic ground with the
 * Magneboots (+0x308 is 1), in control modes 0x15 and 0x16, or in water or dying, then spawns,
 * updates, animates and lights the item mobys and runs the items (hero_update_items).
 * Hero_EnterMoveState clears both locks on a change of state. */
#define OPENRAC_RAC1_HOOK_Hero_UpdateEquippedItems "Hero_UpdateEquippedItems"
#define OPENRAC_RAC1_SIG_Hero_UpdateEquippedItems "void()"
typedef void (*openrac_rac1_Hero_UpdateEquippedItems)(void);

/* Hero_SteerPlanarVelocity: Steers the hero's planar velocity (+0xE0) toward his target speed
 * (+0x190) along his move yaw (+0x180), by at most step a tick, up to three times that as it
 * turns him (1.7 times in state 0x81); in gravity modes 1 and 2 it eases the velocity's length
 * along the ground toward his target speed by step instead. steer_hero_planar_velocity in
 * levels 0, 4, 7, 9, 10, 12, 13, 14 and 17, and its copy air_accel in the others, one hook
 * point. The move states call it after setting the target speed and the step, the Thruster-
 * Pack's hover (state 0x81) among them, so a replacement can steer the hero at a speed and
 * acceleration of its own. */
#define OPENRAC_RAC1_HOOK_Hero_SteerPlanarVelocity "Hero_SteerPlanarVelocity"
#define OPENRAC_RAC1_SIG_Hero_SteerPlanarVelocity "void(f32)"
typedef void (*openrac_rac1_Hero_SteerPlanarVelocity)(float step);

/* Hero_UpdateMovement: The hero's movement for the state he is in (+0x2084), once a tick from
 * Hero_UpdateMotionInput after it reads the stick: a case per state that sets his target speed
 * and turn, steers or sets his velocity (+0xE0) and applies gravity, the Thruster-Pack's hover
 * (state 0x81) among them. hero_update_movement in levels 0, 4, 7, 9, 10 and 13, and each other
 * level's own build of it, one hook point. A replacement can move the hero itself in the states
 * it wants and call the original for the others; his state's transitions come after it, later
 * in Hero_Update. */
#define OPENRAC_RAC1_HOOK_Hero_UpdateMovement "Hero_UpdateMovement"
#define OPENRAC_RAC1_SIG_Hero_UpdateMovement "void()"
typedef void (*openrac_rac1_Hero_UpdateMovement)(void);

/* FX_DrawWorldQuad: Queues one effect quad for the effect renderer (draw_world_quad): the
 * 0x90-byte record at quad holds four corners (+0x00, x y z w each), four RGBA words (+0x40,
 * alpha 0x80 opaque), four ST pairs (+0x50), then the GS words CLAMP, TEX0 (the texture), TEX1
 * and ALPHA (+0x70, +0x78, +0x80, +0x88); the corners go through the matrix at matrix when it
 * is not 0. Most effects' draw callbacks call it, many times a frame: glows, flames, beams,
 * shots. A replacement can rewrite the record (its colours, say) before it calls the original;
 * the record is the caller's, which may draw it again. The port's own C, not the game's: the
 * executable's quad routine, which a few draws call directly, is not this hook point. */
#define OPENRAC_RAC1_HOOK_FX_DrawWorldQuad "FX_DrawWorldQuad"
#define OPENRAC_RAC1_SIG_FX_DrawWorldQuad "void(u32,u32,i32)"
typedef void (*openrac_rac1_FX_DrawWorldQuad)(uint32_t quad, uint32_t matrix, int32_t mode);

/* FX_ThrusterFlame_Draw: Draws one of the Thruster-Pack's two flames (flame, a class 0xA7 moby;
 * draw_joint_aligned_beam_effect), the draw callback its update queues each frame it burns: two
 * quads of effect texture 0xC in the colour 0x80808080 and a glow of texture 0xB in 0x7F2020FF,
 * through rac1.fx.world_quad.draw, then a ribbon of 196 points coloured from the table
 * joint_beam_ribbon_colors. A replacement that sets a flag around the original can tell the
 * flame's quads from the others in rac1.fx.world_quad.draw. The flame's sparks come from its
 * update (rac1.moby.moby167.update) through rac1.fx.burst.spawn. */
#define OPENRAC_RAC1_HOOK_FX_ThrusterFlame_Draw "FX_ThrusterFlame_Draw"
#define OPENRAC_RAC1_SIG_FX_ThrusterFlame_Draw "void(u32)"
typedef void (*openrac_rac1_FX_ThrusterFlame_Draw)(uint32_t flame);

/* FX_SpawnBurst: Spawns a spark (a type 0x15 particle; spawn_burst) at the vector at pos,
 * moving by the vector at dir, for ticks ticks (none when 0): its RGBA colour fades from colour
 * to fade as it shrinks from size, and while children is non-zero it throws off a spark of its
 * current colour every other frame. Returns the particle, or 0. The sparks of many effects,
 * explosions and debris among them; the Thruster-Pack's flames spawn theirs in 0x4F007FFF
 * fading to 0x1FFFFFFF from their update (rac1.moby.moby167.update), so a replacement can
 * recolour only those by swapping colour and fade while that update runs. */
#define OPENRAC_RAC1_HOOK_FX_SpawnBurst "FX_SpawnBurst"
#define OPENRAC_RAC1_SIG_FX_SpawnBurst "u32(u32,u32,i32,i32,i32,i32,f32)"
typedef uint32_t (*openrac_rac1_FX_SpawnBurst)(uint32_t pos, uint32_t dir, int32_t colour, int32_t fade, int32_t ticks, int32_t children, float size);

/* Moby_GoldWeaponCase_Update: Per-tick update of a Gold Weapon Case (moby class 304) and of its
 * display moby (classes 1456..1465), the retail seller of gold weapons (Novalis and Gerhardt's
 * gold weapons): it tests the bolts, the item and the player's pad and sells. The omni
 * extension's rac1.omni.goldcase.update. Levels of the Oozla family only. */
#define OPENRAC_RAC1_HOOK_Moby_GoldWeaponCase_Update "Moby_GoldWeaponCase_Update"
#define OPENRAC_RAC1_SIG_Moby_GoldWeaponCase_Update "void(u32)"
typedef void (*openrac_rac1_Moby_GoldWeaponCase_Update)(uint32_t moby);

/* Weapon_Ryno_Fire: Creates an R.Y.N.O. rocket (class 457): height = a height offset added to
 * the target aim point, yaw and pitch of the rocket, owner = the moby that fires, pos = its
 * start, target = the aimed target. Returns the rocket moby. Every level. (The script is given
 * the floats first, as the omni extension lists them.) */
#define OPENRAC_RAC1_HOOK_Weapon_Ryno_Fire "Weapon_Ryno_Fire"
#define OPENRAC_RAC1_SIG_Weapon_Ryno_Fire "u32(u32,u32,u32,f32,f32,f32)"
typedef uint32_t (*openrac_rac1_Weapon_Ryno_Fire)(uint32_t owner, uint32_t pos, uint32_t target, float height, float yaw, float pitch);

/* moby_delete: The game's moby deletion (DeleteMoby, in the executable: every level's copy of
 * the address runs it): removes a moby (a projectile's death, a killed enemy). The only code
 * that writes the deleted state. Every level. */
#define OPENRAC_RAC1_HOOK_moby_delete "moby_delete"
#define OPENRAC_RAC1_SIG_moby_delete "void(u32)"
typedef void (*openrac_rac1_moby_delete)(uint32_t moby);

/* Damage_BuildHit: hit_desc_build: fills a hit descriptor (0x24+ bytes) for a hit on an enemy:
 * the 16-byte direction vector at +0, attacker moby +0x10, mask +0x14, damage f32 +0x1c, +0x20
 * = 1. Every attack that hurts an enemy builds one (the wrench on the stack right before its
 * swing sweep), so a hook that calls the original with another damage changes what is dealt.
 * Checked against the wrench update's call (a0 = descriptor on the stack, a1 = attacker moby,
 * a2 = mask, a3 = vec4 direction, f12 = damage). Every level. */
#define OPENRAC_RAC1_HOOK_Damage_BuildHit "Damage_BuildHit"
#define OPENRAC_RAC1_SIG_Damage_BuildHit "void(u32,u32,u32,f32,u32)"
typedef void (*openrac_rac1_Damage_BuildHit)(uint32_t desc, uint32_t attacker, uint32_t mask, float damage, uint32_t dir);

/* Damage_HitVictim: hit_ring_write: posts a hit descriptor on the victim moby into the 64-entry
 * hit queue at 0x178100 (stride 0x40) unless the victim already holds a stronger hit this tick
 * (victim byte +0xa4 = queue slot); the victim reads it in MobyGetHitMessage
 * (rac1.combat.get_hit). To hurt an enemy from a mod: build a descriptor with omni.with_stack
 * and the build_hit function, then call this. a0 = victim, a1 = descriptor (asm of the
 * prologue). Every level. */
#define OPENRAC_RAC1_HOOK_Damage_HitVictim "Damage_HitVictim"
#define OPENRAC_RAC1_SIG_Damage_HitVictim "void(u32,u32)"
typedef void (*openrac_rac1_Damage_HitVictim)(uint32_t victim, uint32_t desc);

/* Wrench_SwingSweep: The wrench swing sweep: five segment casts between the previous and the
 * current wrench joint poses (four vec4 pointers into the hero struct +0x9f0, +0xa00, +0xa10,
 * +0xa20), owner = the word at hero +0x2080, attack = the hit descriptor built just before
 * (damage at +0x1c), steps = 5. Returns 1 when something was hit. Only caller: the class 71
 * update. Argument registers a0..a3, t0, t1, t2 checked in the caller's asm. Every level. */
#define OPENRAC_RAC1_HOOK_Wrench_SwingSweep "Wrench_SwingSweep"
#define OPENRAC_RAC1_SIG_Wrench_SwingSweep "u32(u32,u32,u32,u32,u32,u32,i32)"
typedef uint32_t (*openrac_rac1_Wrench_SwingSweep)(uint32_t prev_a, uint32_t prev_b, uint32_t cur_a, uint32_t cur_b, uint32_t owner, uint32_t attack, int32_t steps);

/* Wrench_ThrowRelease: Comet-Strike release: aims and launches the thrown wrench (sets the
 * wrench byte +0x20 = 10 and the byte at 0x1403fa). No arguments (the callers set none for it).
 * Callers: the try-fire dispatcher and 0x217550 (Veldin). Every level. */
#define OPENRAC_RAC1_HOOK_Wrench_ThrowRelease "Wrench_ThrowRelease"
#define OPENRAC_RAC1_SIG_Wrench_ThrowRelease "void()"
typedef void (*openrac_rac1_Wrench_ThrowRelease)(void);

/* Moby_Wrench_Update: Per-tick update of the held Omniwrench (moby class 71): combo state,
 * swing damage literals, calls the swing sweep and the hit descriptor builder. Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Wrench_Update "Moby_Wrench_Update"
#define OPENRAC_RAC1_SIG_Moby_Wrench_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Wrench_Update)(uint32_t moby);

/* Moby_Suckcannon_Update: Per-tick update of the held Suck Cannon (moby class 849, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Suckcannon_Update "Moby_Suckcannon_Update"
#define OPENRAC_RAC1_SIG_Moby_Suckcannon_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Suckcannon_Update)(uint32_t moby);

/* Moby_BombGlove_Update: Per-tick update of the held Bomb Glove (moby class 192, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_BombGlove_Update "Moby_BombGlove_Update"
#define OPENRAC_RAC1_SIG_Moby_BombGlove_Update "void(u32)"
typedef void (*openrac_rac1_Moby_BombGlove_Update)(uint32_t moby);

/* Weapon_Devastator_Update: Per-tick update of the held Devastator (moby class 157, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Weapon_Devastator_Update "Weapon_Devastator_Update"
#define OPENRAC_RAC1_SIG_Weapon_Devastator_Update "void(u32)"
typedef void (*openrac_rac1_Weapon_Devastator_Update)(uint32_t moby);

/* Moby_Visibomb_Update: Per-tick update of the held Visibomb Gun (moby class 163, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Visibomb_Update "Moby_Visibomb_Update"
#define OPENRAC_RAC1_SIG_Moby_Visibomb_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Visibomb_Update)(uint32_t moby);

/* Moby_Taunter_Update: Per-tick update of the held Taunter (moby class 175, the class table's
 * update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Taunter_Update "Moby_Taunter_Update"
#define OPENRAC_RAC1_SIG_Moby_Taunter_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Taunter_Update)(uint32_t moby);

/* Weapon_Blaster_Update: Per-tick update of the held Blaster (moby class 168, the class table's
 * update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Weapon_Blaster_Update "Weapon_Blaster_Update"
#define OPENRAC_RAC1_SIG_Weapon_Blaster_Update "void(u32)"
typedef void (*openrac_rac1_Weapon_Blaster_Update)(uint32_t moby);

/* Moby_Pyrocitor_Update: Per-tick update of the held Pyrocitor (moby class 176, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Pyrocitor_Update "Moby_Pyrocitor_Update"
#define OPENRAC_RAC1_SIG_Moby_Pyrocitor_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Pyrocitor_Update)(uint32_t moby);

/* Moby_MineGlove_Update: Per-tick update of the held Mine Glove (moby class 190, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_MineGlove_Update "Moby_MineGlove_Update"
#define OPENRAC_RAC1_SIG_Moby_MineGlove_Update "void(u32)"
typedef void (*openrac_rac1_Moby_MineGlove_Update)(uint32_t moby);

/* Moby_Walloper_Update: Per-tick update of the held Walloper (moby class 180, the class table's
 * update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Walloper_Update "Moby_Walloper_Update"
#define OPENRAC_RAC1_SIG_Moby_Walloper_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Walloper_Update)(uint32_t moby);

/* Weapon_TeslaClaw_Update: Per-tick update of the held Tesla Claw (moby class 177, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Weapon_TeslaClaw_Update "Weapon_TeslaClaw_Update"
#define OPENRAC_RAC1_SIG_Weapon_TeslaClaw_Update "void(u32)"
typedef void (*openrac_rac1_Weapon_TeslaClaw_Update)(uint32_t moby);

/* Moby_GloveOfDoom_Update: Per-tick update of the held Glove of Doom (moby class 229, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_GloveOfDoom_Update "Moby_GloveOfDoom_Update"
#define OPENRAC_RAC1_SIG_Moby_GloveOfDoom_Update "void(u32)"
typedef void (*openrac_rac1_Moby_GloveOfDoom_Update)(uint32_t moby);

/* Moby_Morphoray_Update: Per-tick update of the held Morph-o-Ray (moby class 185, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Morphoray_Update "Moby_Morphoray_Update"
#define OPENRAC_RAC1_SIG_Moby_Morphoray_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Morphoray_Update)(uint32_t moby);

/* Moby_Ryno_Update: Per-tick update of the held R.Y.N.O. (moby class 454, the class table's
 * update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Ryno_Update "Moby_Ryno_Update"
#define OPENRAC_RAC1_SIG_Moby_Ryno_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Ryno_Update)(uint32_t moby);

/* Moby_DecoyGlove_Update: Per-tick update of the held Decoy Glove (moby class 562, the class
 * table's update function; a mod reads omni.weapon.* fields and the hero state). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_DecoyGlove_Update "Moby_DecoyGlove_Update"
#define OPENRAC_RAC1_SIG_Moby_DecoyGlove_Update "void(u32)"
typedef void (*openrac_rac1_Moby_DecoyGlove_Update)(uint32_t moby);

/* Moby_DevestatorAmmo_Update: Per-tick update of an ammo pickup moby (Veldin 0x2c4d68, names
 * row func_L00_002C6720; classes 204 213 214 222 223 225 226 1006 1438 1447 1449, the broken
 * crates' ammo): physics in states 1/3/4, and in the waiting state a jump-table case INLINES
 * the pickup (distance to the hero, AddAmmo, banner, state 2). Every ammo the hero collects by
 * walking into a pickup is given inside this call, so a mod that wraps `original` sees AddAmmo
 * (rac1.omni.ammo.add) run inside it and can tell a pickup from a vendor purchase. The moby's
 * pvar (moby+0x78) holds pvar[0] = amount, pvar[2] = item id, readable before `original`. Stage
 * AP1: this id used to be the collect helper 0x2c5590, which this path never calls (see
 * rac1.omni.ammo.collect). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_DevestatorAmmo_Update "Moby_DevestatorAmmo_Update"
#define OPENRAC_RAC1_SIG_Moby_DevestatorAmmo_Update "void(u32)"
typedef void (*openrac_rac1_Moby_DevestatorAmmo_Update)(uint32_t moby);

/* Ammo_Add: AddAmmo: adds amount to the ammo int of item (0x13d428 + item * 4) and caps it at
 * the max ammo of the price row; returns the overflow. Shared by pickups, the vendor and
 * UnlockGadget. Every level. */
#define OPENRAC_RAC1_HOOK_Ammo_Add "Ammo_Add"
#define OPENRAC_RAC1_SIG_Ammo_Add "i32(i32,i32)"
typedef int32_t (*openrac_rac1_Ammo_Add)(int32_t item, int32_t amount);

/* Hero_ItemRequestApply: Applies the requested item (0x141408 and the kind words) for hero item
 * slot `slot`; the equip path of Square (wrench), Circle (last weapon) and the quick-select
 * commit. Decomp name hero_item_request_apply, names tsv label UpdateWrenchSelected; 2216
 * bytes, callers 0x210290 and 0x229750 (Veldin). Not in the code of Rilgar (5) and Kalebo III
 * (16): no hook there. Argument a0 = slot checked in the caller's asm and the Ghidra C. */
#define OPENRAC_RAC1_HOOK_Hero_ItemRequestApply "Hero_ItemRequestApply"
#define OPENRAC_RAC1_SIG_Hero_ItemRequestApply "void(u32)"
typedef void (*openrac_rac1_Hero_ItemRequestApply)(uint32_t slot);

/* Damage_Resolve: The shared hit resolver (Veldin FUN_0025a088, names row hit_knockback): every
 * enemy class calls it once per tick from its prestep with the hit entry that
 * rac1.combat.get_hit returned. a0 = the victim moby, a1 = the hit queue entry (0 = none; +0x20
 * attacker moby, +0x2c strength), a2 = the victim's component block (pvar +0x20: the health
 * float, +8 the component byte), a3 = 0 in every caller read, t0 = u32 out (status: 0, or 1 =
 * no usable hit), t1 = f32 out (the STRENGTH the class subtracts from its health; may be 0 = no
 * pointer), t2 = u32 out (-1 or untouched, may be 0), t3 = mode (4 = take it from the component
 * byte). The return value is the reaction class (0 nothing, 0xb, 0xd, jump-table cases), NOT
 * the strength: the strength is written to *t1 (= entry +0x2c, which the resolver sets from the
 * attacker table for Blaster classes 0x131 and 0xa8). A mod scales damage dealt to enemies by
 * calling original and then multiplying the f32 at strength_out (when it is not 0) and entry
 * +0x2c; it reads the victim's health first through the pvars/structs (enemy.health). Signature
 * checked in the asm prologue (a0..a3, t0..t3 stored/used) and the Ghidra C (8 parameters) and
 * a caller (toad prestep FUN_002d4b08: a0 victim, a1 entry, a2 pvar+0x20, a3 0, t0 &status, t1
 * &strength, t2 0, t3 4). Every level. */
#define OPENRAC_RAC1_HOOK_Damage_Resolve "Damage_Resolve"
#define OPENRAC_RAC1_SIG_Damage_Resolve "u32(u32,u32,u32,u32,u32,u32,u32,u32)"
typedef uint32_t (*openrac_rac1_Damage_Resolve)(uint32_t victim, uint32_t entry, uint32_t component, uint32_t arg3, uint32_t status_out, uint32_t strength_out, uint32_t extra_out, uint32_t mode);

/* Pyrocitor_FlameCreate: The Pyrocitor flame effect creator (names tsv PartType12Spawn; shared
 * with the flame effect of other callers): f12 = the flame reach / life float, a0 = position
 * vec4 address, a1 = velocity vec4 address, a2 = flags byte (bit 2 always set, bit 0 = lead
 * flame vs trailing). The held update calls it 2 leading and 2 trailing times per tick. A mod
 * calls original again with its own vel vector (omni.with_stack) for extra flames. Argument
 * registers checked by argscan and the caller at 0x2b7880 (Ghidra C: FUN_0026abc0(float, vec*,
 * vec*, byte)). Every level. */
#define OPENRAC_RAC1_HOOK_Pyrocitor_FlameCreate "Pyrocitor_FlameCreate"
#define OPENRAC_RAC1_SIG_Pyrocitor_FlameCreate "u32(u32,u32,u8,f32)"
typedef uint32_t (*openrac_rac1_Pyrocitor_FlameCreate)(uint32_t pos, uint32_t vel, uint8_t flags, float range);

/* Weapon_BombGlove_Fire: Launches the held bomb (FUN_002ac980, state 3 of the held update
 * 0x2c2070 once per throw, then the held bomb pointer is cleared): a0 = a stack vec (aim), a1 =
 * the bomb moby (spawned by FUN_002ac818), a2 = its pvar (moby +0x78). Every level. */
#define OPENRAC_RAC1_HOOK_Weapon_BombGlove_Fire "Weapon_BombGlove_Fire"
#define OPENRAC_RAC1_SIG_Weapon_BombGlove_Fire "void(u32,u32,u32)"
typedef void (*openrac_rac1_Weapon_BombGlove_Fire)(uint32_t pos_ptr, uint32_t bomb, uint32_t pvar);

/* Weapon_MineGlove_Fire: Launches the held mine (FUN_002a99b0, state 3 of the held update
 * 0x2c1478 once per throw): a0 = a stack vec (aim), a1 = the mine moby (class 74, created by
 * FUN_002a9878), a2 = its pvar (moby +0x78). Every level. */
#define OPENRAC_RAC1_HOOK_Weapon_MineGlove_Fire "Weapon_MineGlove_Fire"
#define OPENRAC_RAC1_SIG_Weapon_MineGlove_Fire "void(u32,u32,u32)"
typedef void (*openrac_rac1_Weapon_MineGlove_Fire)(uint32_t pos_ptr, uint32_t mine, uint32_t pvar);

/* Weapon_GloveOfDoom_Fire: Launches the held Glove of Doom capsule (FUN_002c7c98, once per
 * shot; the caller then clears the held pointer): a0 = hero + 0x40 vec, a1 = the capsule moby
 * (class 230, created by FUN_002c7bc0), a2 = its pvar (moby +0x78). Every level. */
#define OPENRAC_RAC1_HOOK_Weapon_GloveOfDoom_Fire "Weapon_GloveOfDoom_Fire"
#define OPENRAC_RAC1_SIG_Weapon_GloveOfDoom_Fire "void(u32,u32,u32)"
typedef void (*openrac_rac1_Weapon_GloveOfDoom_Fire)(uint32_t pos_ptr, uint32_t capsule, uint32_t pvar);

/* Weapon_Devastator_Fire: Creates a Devastator rocket (FUN_002af618, class 153; once per
 * rocket, two call sites in the held update 0x2b1aa8): a0 = word stored in the rocket pvar
 * +0x10, a1 = spawn position vec4 address, a2 = the owner moby (its component is read), f12 =
 * float stored at the rocket pvar +0x2c, f13 and f14 = floats kept in the creator, f15 = stored
 * at moby +0x48, f16 = stored at moby +0x44 (meaning of the floats [?]); returns the rocket
 * moby. Register reads checked by argscan and the prologue asm (a0, a1, a2, f12..f16; Ghidra's
 * 8 parameters are an artefact). Every level. */
#define OPENRAC_RAC1_HOOK_Weapon_Devastator_Fire "Weapon_Devastator_Fire"
#define OPENRAC_RAC1_SIG_Weapon_Devastator_Fire "u32(u32,u32,u32,f32,f32,f32,f32,f32)"
typedef uint32_t (*openrac_rac1_Weapon_Devastator_Fire)(uint32_t pvar_arg, uint32_t pos, uint32_t owner, float f0, float f1, float f2, float f3, float f4);

/* Weapon_Visibomb_Fire: Creates the Visibomb missile (FUN_002b5280, class 172; once per shot
 * from the held update 0x2b2a00): f12, f13 = floats (speed / aim [?]), a0 = the owner moby, a1
 * = a vec4 address (launch direction); returns the missile moby (stored in the held pvar word
 * 1). Registers by argscan. Every level. */
#define OPENRAC_RAC1_HOOK_Weapon_Visibomb_Fire "Weapon_Visibomb_Fire"
#define OPENRAC_RAC1_SIG_Weapon_Visibomb_Fire "u32(u32,u32,f32,f32)"
typedef uint32_t (*openrac_rac1_Weapon_Visibomb_Fire)(uint32_t owner, uint32_t dir, float f0, float f1);

/* Weapon_Blaster_Fire: Creates a Blaster shot (FUN_002ca918, class 305 = 0x131, the attacker
 * class whose strength comes from the table at gp -0x6bc0; once per shot from the held update
 * 0x2b4350): f12..f15 = four floats (shot speed / direction components [?]), a0 = the word at
 * 0x1413d0, a1 = a vec address, a2 = a moby pointer; returns the shot moby. Registers by
 * argscan and the caller (7 parameters in the Ghidra C). Every level. */
#define OPENRAC_RAC1_HOOK_Weapon_Blaster_Fire "Weapon_Blaster_Fire"
#define OPENRAC_RAC1_SIG_Weapon_Blaster_Fire "u32(u32,u32,u32,f32,f32,f32,f32)"
typedef uint32_t (*openrac_rac1_Weapon_Blaster_Fire)(uint32_t iarg, uint32_t vec, uint32_t target, float f0, float f1, float f2, float f3);

/* moby_create: Retail CreateMoby (Veldin 0x24e448): allocates a moby of a class with its pvar
 * block, returns the moby (0 when full). The class init then runs on its first update. Every
 * level. Every dynamic spawn of the game (projectiles, sparks, glow spheres, debris) goes
 * through it; placed mobies of a level do not (use level_loaded + mobys). Hot: hundreds of
 * calls per second in a fight, so a mod filters by class first and returns. A hook must not
 * spawn the same class from inside it. */
#define OPENRAC_RAC1_HOOK_moby_create "moby_create"
#define OPENRAC_RAC1_SIG_moby_create "u32(u32)"
typedef uint32_t (*openrac_rac1_moby_create)(uint32_t class);

/* Moby_Class121_Update: Bomb Glove bomb (class 121) per-tick update (Veldin 0x2ad4d8, 6.3 KB).
 * Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Class121_Update "Moby_Class121_Update"
#define OPENRAC_RAC1_SIG_Moby_Class121_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Class121_Update)(uint32_t moby);

/* Moby_Mine_Update: Mine Glove mine (class 74) per-tick update (Veldin 0x2aa018). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Mine_Update "Moby_Mine_Update"
#define OPENRAC_RAC1_SIG_Moby_Mine_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Mine_Update)(uint32_t moby);

/* Moby_Class305_Update: Blaster shot (class 305) per-tick update (Veldin 0x2cadc0): steers to
 * the point in pvar+0, moves 0.8 u/tick along yaw/pitch, ray test, gold bounce. Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Class305_Update "Moby_Class305_Update"
#define OPENRAC_RAC1_SIG_Moby_Class305_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Class305_Update)(uint32_t moby);

/* Moby_Rocket_Update: R.Y.N.O. rocket (class 457) per-tick update (Veldin 0x2ccb98): homes on
 * the moby in pvar+0x28. Every level. */
#define OPENRAC_RAC1_HOOK_Moby_Rocket_Update "Moby_Rocket_Update"
#define OPENRAC_RAC1_SIG_Moby_Rocket_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Rocket_Update)(uint32_t moby);

/* Moby_DoomBot_Update: Glove of Doom agent (class 186) per-tick update (Veldin 0x2bf950): state
 * machine, state 0xb = explode. Every level. */
#define OPENRAC_RAC1_HOOK_Moby_DoomBot_Update "Moby_DoomBot_Update"
#define OPENRAC_RAC1_SIG_Moby_DoomBot_Update "void(u32)"
typedef void (*openrac_rac1_Moby_DoomBot_Update)(uint32_t moby);

/* Moby_Bomb_Update: Glove of Doom capsule (class 230) per-tick update (Veldin 0x2c8390). Every
 * level. */
#define OPENRAC_RAC1_HOOK_Moby_Bomb_Update "Moby_Bomb_Update"
#define OPENRAC_RAC1_SIG_Moby_Bomb_Update "void(u32)"
typedef void (*openrac_rac1_Moby_Bomb_Update)(uint32_t moby);

/* Moby_VisibombMissile_Update: Visibomb missile (class 172) per-tick update (Veldin 0x2b5ae8;
 * player-steered missile). Every level. */
#define OPENRAC_RAC1_HOOK_Moby_VisibombMissile_Update "Moby_VisibombMissile_Update"
#define OPENRAC_RAC1_SIG_Moby_VisibombMissile_Update "void(u32)"
typedef void (*openrac_rac1_Moby_VisibombMissile_Update)(uint32_t moby);

/* Moby_GoldDevastatorMissile_Update: Devastator rocket (class 153) per-tick update (Veldin
 * 0x2afd48): steers to its target, gold bounces 3 times. Every level. */
#define OPENRAC_RAC1_HOOK_Moby_GoldDevastatorMissile_Update "Moby_GoldDevastatorMissile_Update"
#define OPENRAC_RAC1_SIG_Moby_GoldDevastatorMissile_Update "void(u32)"
typedef void (*openrac_rac1_Moby_GoldDevastatorMissile_Update)(uint32_t moby);

/* collide_segment: Retail seg_collide (Veldin 0x1efbf0): segment start..end vs mobys and
 * terrain; a3 = moby to ignore, t0 = hit descriptor (0 = none; when set and the hit moby takes
 * hits the hit is posted into the hit ring). Returns 1 on a hit; result block at the level
 * block RES (Veldin 0x173e40): +0x18 hit moby (0 = terrain), +0x1c record word, +0x20 contact
 * point vec4, +0x40 surface normal vec4. Hot function (every projectile, the camera, the hero).
 * Every level. */
#define OPENRAC_RAC1_HOOK_collide_segment "collide_segment"
#define OPENRAC_RAC1_SIG_collide_segment "u32(u32,u32,u32,u32,u32)"
typedef uint32_t (*openrac_rac1_collide_segment)(uint32_t start, uint32_t end, uint32_t mask, uint32_t self, uint32_t attack);

/* collide_sphere_mobys: Retail sphere_list_mobys (Veldin 0x1f27e8): list the mobys within
 * radius of pos (mask 0x10 = hittable); the list lands at 0x177f00 (Veldin), returns the count.
 * Blasts call it right before blast.apply. Every level. */
#define OPENRAC_RAC1_HOOK_collide_sphere_mobys "collide_sphere_mobys"
#define OPENRAC_RAC1_SIG_collide_sphere_mobys "u32(f32,u32,u32,u32,u32)"
typedef uint32_t (*openrac_rac1_collide_sphere_mobys)(float radius, uint32_t pos, uint32_t mask, uint32_t self, uint32_t filter);

/* blast_apply: Retail apply_blast_damage (Veldin 0x25a608): posts one hit (hit_desc_build +
 * hit_ring_write) per listed moby; attacker = the projectile (its class is the weapon). Every
 * level. */
#define OPENRAC_RAC1_HOOK_blast_apply "blast_apply"
#define OPENRAC_RAC1_SIG_blast_apply "void(u32,u32,u32,u32,u32,u32,u32,u32,f32,f32,f32)"
typedef void (*openrac_rac1_blast_apply)(uint32_t attacker, uint32_t pos, uint32_t list, uint32_t count, uint32_t exclude, uint32_t mask, uint32_t cat, uint32_t sub, float strength, float hscale, float vimpulse);

/* HeroItems_Attach: Retail HeroItemsAttach (Veldin 0x20f0c8, names row HeroItemsAttach, shared
 * code, once per tick, no arguments): glues every item the hero holds to the hero. For each
 * hero item slot (table 0x1403e0, stride 0x50) it copies the attach matrix of the item's attach
 * point (the Blaster and other weapons: the right hand) into the held moby: position +0x10,
 * basis rows +0xc0/0xd0/0xe0, pitch/yaw, sets moby flags |= 6 (not scheduled, no transform) and
 * copies the light words from the hero. Hook it after `original` to place or update extra
 * mobies that follow the hero (read omni.hero.held_moby; the held weapon is already in its
 * final place for this tick). */
#define OPENRAC_RAC1_HOOK_HeroItems_Attach "HeroItems_Attach"
#define OPENRAC_RAC1_SIG_HeroItems_Attach "void()"
typedef void (*openrac_rac1_HeroItems_Attach)(void);

/* Ammo_Collect: The ammo pickup collect helper (Veldin 0x2c5590, names row func_L00_002C6F48,
 * 480 bytes), the second way an ammo pickup is collected: called by the code that scans the
 * mobys near the hero or a blast (Veldin callers 0x2a7c68 and 0x2deb88), NOT by the pickup
 * moby's own update (rac1.omni.ammo.pickup inlines the same job). pvar[0] = amount, pvar[2] =
 * item id; adds it with AddAmmo, shows the banner, returns 1 when collected. A mod that changes
 * pickup ammo wraps both ids the same way. Stage AP1: this was rac1.omni.ammo.pickup before.
 * Every level. */
#define OPENRAC_RAC1_HOOK_Ammo_Collect "Ammo_Collect"
#define OPENRAC_RAC1_SIG_Ammo_Collect "u32(u32)"
typedef uint32_t (*openrac_rac1_Ammo_Collect)(uint32_t moby);

/* Hud_HealthDraw: Draws the HUD's nanotech meter (the health orbs and their bar) for its HUD
 * element and returns the word at element +0x58. The meter fades in and out in steps 0..8
 * (struct hud_health: fade_bar at +0x70, fade_orbs at +0x71); it shows 100 ticks after the
 * health changes (180 at a level start) and stays up at 1 orb. A mod that draws its own health
 * replaces it: skip the original and return the word at +0x58 (hud_health.result). Every level. */
#define OPENRAC_RAC1_HOOK_Hud_HealthDraw "Hud_HealthDraw"
#define OPENRAC_RAC1_SIG_Hud_HealthDraw "u32(u32)"
typedef uint32_t (*openrac_rac1_Hud_HealthDraw)(uint32_t element);

/* ---- end of the generated hook points ---- */

#ifdef __cplusplus
}
#endif

#endif /* OPENRAC_GAMES_RAC1_H */
