/*
 * File:   app/src/ui/interaction_settings.inc
 * Author: Vinc1047
 * Added:  2026-12-01
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - The Interaction rows of the settings page. R4 (2026-12-07): Configure sits in General -> Interface below the
 *    Game Layout Editor; the Hotkeys tab keeps only the key and its method. The popup is in interaction_config.inc.
 */

static void interaction_hotkey_row(user_settings* usrs) {
  setting_row();
  setting_label("TEXT_INTERACTION");
  setting_control();
  igPushID_Str("interaction_binding");
  hotkey_keyboard(usrs, "##interaction_hotkey", &usrs->interaction_hotkey, LocalizeText("TEXT_INTERACTION"), 2);
  igPopID();
}

static void interaction_configure_row(user_settings* usrs) {
  setting_row();
  setting_label_keyed(!setting_seen("INTERACTION_STICKERS") ? "INTERACTION_STICKERS" : "TEXT_INTERACTION_CONFIGURE", LocalizeText("TEXT_INTERACTION"));
  setting_control();
  bool open = igButton(LocalizeLabel("TEXT_INTERACTION_CONFIGURE"), (ImVec2){-1, 0});
  ui_social_interaction_config(usrs, open);
}
