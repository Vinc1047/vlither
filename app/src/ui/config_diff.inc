// What a Game Config Repository config changes (config_repo_ui.inc's full-screen view of a config, 2026-11-24): the
// settings a player would see in Settings, each with the config's value and the player's own, so they can tell
// what loading it would change. Personal settings (nickname, skin, backgrounds, social choices, resolution...) never
// travel in a shared config (settings_preset_shareable), and hotkeys are left out, so neither is listed.
// Every row names the label the Settings window shows for it; per-mode settings get a row for Normal and one for
// Assist. Included by social_ui.c before config_repo_ui.inc.
enum { CD_BOOL, CD_NOT_BOOL, CD_INT, CD_FLOAT, CD_PERCENT, CD_COLOR3, CD_COLOR4, CD_ENUM, CD_FONT };
typedef struct config_diff_row { const char* key; size_t offset; unsigned char kind; signed char mode; const char* const* options; unsigned char option_count; const char* unit; } config_diff_row;
static const char* const cd_font_names[]={"TEXT_SMALL_5263293F","TEXT_REGULAR_B455784A","TEXT_LARGE_AB80540D","TEXT_VERY_SMALL","TEXT_VERY_LARGE","TEXT_MICROSCOPIC","TEXT_NANOSCOPIC","TEXT_IM_BLIND"};
static const char* const cd_layouts[]={"TEXT_LAYOUT_SOCIAL","TEXT_LAYOUT_CLASSIC","TEXT_LAYOUT_NTL"};
static const char* const cd_render_modes[]={"TEXT_TEXTURE_E28411A3","TEXT_SOLID_B8B311B0","TEXT_FLAT_9285CEDC"};
static const char* const cd_spine_targets[]={"TEXT_ONLY_ME_0FAC2AF2","TEXT_ONLY_OTHERS_02B82030","TEXT_EVERYONE_DA2E5DC5"};
static const char* const cd_transparency_modes[]={"TEXT_ONLY_OTHERS_02B82030","TEXT_ONLY_ME_0FAC2AF2","TEXT_EVERYONE_DA2E5DC5"};
static const char* const cd_boost_types[]={"TEXT_NORMAL_A7248EEB","TEXT_SIMPLE_3FEE95DA","TEXT_BOOST_NEON","TEXT_BOOST_NEON_FULL"};
static const char* const cd_food_types[]={"TEXT_SOLID_B8B311B0","TEXT_RINGS_BAB4C75D","TEXT_SQUARE_C11092BC","TEXT_TRIANGLE_A0252691","TEXT_HOLLOW_SQUARE","TEXT_CUSTOM_494CA78F","TEXT_FOOD_SCARED_FACE"};
static const char* const cd_hide_food[]={"TEXT_HIDE_FOOD_OFF","TEXT_HIDE_FOOD_TINY","TEXT_HIDE_FOOD_SMALL","TEXT_HIDE_FOOD_ALL"};
static const char* const cd_mouths[]={"TEXT_SNAKE_MOUTH_SMILE","TEXT_SNAKE_MOUTH_GAP","TEXT_SNAKE_MOUTH_RAZOR","TEXT_SNAKE_MOUTH_FANGS"};
static const char* const cd_limbs[]={"TEXT_LIMBS_FEET","TEXT_LIMBS_LEGS","TEXT_LIMBS_ANT","TEXT_LIMBS_WHEELS","TEXT_LIMBS_CRAB"};
#define CD_N(a) (unsigned char)(sizeof(a)/sizeof(a[0]))
#define CD(key,field,kind,unit) {key,offsetof(user_settings,field),kind,-1,NULL,0,unit}
#define CD_E(key,field,list) {key,offsetof(user_settings,field),CD_ENUM,-1,list,CD_N(list),NULL}
// Per gameplay mode: an array of two, a field of modes[2], or a normal_/assist_ pair.
#define CD_M(key,field,kind,unit) {key,offsetof(user_settings,field[0]),kind,0,NULL,0,unit},{key,offsetof(user_settings,field[1]),kind,1,NULL,0,unit}
#define CD_ME(key,field,list) {key,offsetof(user_settings,field[0]),CD_ENUM,0,list,CD_N(list),NULL},{key,offsetof(user_settings,field[1]),CD_ENUM,1,list,CD_N(list),NULL}
#define CD_G(key,field,kind,unit) {key,offsetof(user_settings,modes[0].field),kind,0,NULL,0,unit},{key,offsetof(user_settings,modes[1].field),kind,1,NULL,0,unit}
#define CD_GE(key,field,list) {key,offsetof(user_settings,modes[0].field),CD_ENUM,0,list,CD_N(list),NULL},{key,offsetof(user_settings,modes[1].field),CD_ENUM,1,list,CD_N(list),NULL}
#define CD_P(key,field,kind,unit) {key,offsetof(user_settings,normal_##field),kind,0,NULL,0,unit},{key,offsetof(user_settings,assist_##field),kind,1,NULL,0,unit}
#define CD_PE(key,field,list) {key,offsetof(user_settings,normal_##field),CD_ENUM,0,list,CD_N(list),NULL},{key,offsetof(user_settings,assist_##field),CD_ENUM,1,list,CD_N(list),NULL}
static const config_diff_row config_diff_rows[]={
  // General: interface, display, controls, advanced.
  CD_E("TEXT_LAYOUT_TITLE",layout_style,cd_layouts),
  CD("TEXT_CURSOR_SIZE_4F44D7A3",cursor_size,CD_INT," px"),
  CD("TEXT_UI_FONT_SIZE_178AEA9C",ui_font_size,CD_FONT,NULL),
  CD("TEXT_STATS_FONT_SIZE_D3F8BC0C",stats_font_size,CD_FONT,NULL),
  CD("TEXT_LEADERBOARD_FONT_SIZE_CA193125",lb_font_size,CD_FONT,NULL),
  CD("TEXT_NAMES_FONT_SIZE_60B6D42A",snake_names_font_size,CD_FONT,NULL),
  CD("TEXT_SHOW_SNAKE_SCORES_E3000612",snake_scores,CD_BOOL,NULL),
  CD("TEXT_UNIFORM_NICK_COLOR_2F58D823",uniform_nick_color,CD_BOOL,NULL),
  CD("TEXT_UNIFORM_NICK_COLOR_2F58D823",uniform_nick_color_value,CD_COLOR3,NULL),
  CD("TEXT_MINIMAP_SIZE_4EF6DC8F",minimap_size,CD_INT," px"),
  CD("TEXT_CLASSIC_MINIMAP",classic_minimap,CD_BOOL,NULL),
  CD("TEXT_ALWAYS_SHOW_HOTKEYS",always_show_hotkeys,CD_BOOL,NULL),
  CD("TEXT_UI_UPDATE_RATE_9F3DCFEC",ui_update_rate_ms,CD_INT," ms"),
  CD("TEXT_PERF_GRAPH",hide_perf_graph,CD_NOT_BOOL,NULL),
  CD("TEXT_VSYNC_052810DA",vsync,CD_BOOL,NULL),
  CD("TEXT_SMOOTH_ZOOM_F6E641CA",smooth_zoom,CD_BOOL,NULL),
  CD("TEXT_ZOOM_STEP_99C6C921",zoom_step,CD_FLOAT,NULL),
  CD("TEXT_DISABLE_ZOOM",disable_zoom,CD_BOOL,NULL),
  CD("TEXT_BORDER_COLOR_A55532CE",bd_color,CD_COLOR3,NULL),
  CD("TEXT_MAP_CENTER_CIRCLE",map_center_enabled,CD_BOOL,NULL),
  CD("TEXT_MAP_CENTER_COLOR",map_center_color,CD_COLOR4,NULL),
  CD("TEXT_MAP_CENTER_RADIUS",map_center_radius,CD_FLOAT,NULL),
  CD("TEXT_INSTANT_RESTART_A083EDB4",instant_restart,CD_BOOL,NULL),
  CD("TEXT_RESTART_WITH_RIGHT_CLICK_7D1B957B",restart_rc,CD_BOOL,NULL),
  CD("TEXT_QUIT_WITH_MIDDLE_CLICK_B861D3A5",quit_mc,CD_BOOL,NULL),
  CD("TEXT_KILLCAM_TITLE",kill_cam,CD_BOOL,NULL),
  CD("TEXT_LASER_COLOR_5DDB3F6E",laser_color,CD_COLOR4,NULL),
  CD("TEXT_LASER_THICKNESS_8D3BC7D1",laser_thickness,CD_INT,NULL),
  CD("TEXT_BOT_CIRCLE_AFTER_SCORE_9B42E750",bot_follow_circle_score,CD_INT,NULL),
  CD("TEXT_BOT_RADIUS_MULTIPLIER_B754441A",bot_radius_mult,CD_INT,NULL),
  CD("TEXT_ENTER_BOT_IN_CHAT_2BBB5B31",enter_bot_in_chat,CD_BOOL,NULL),
  CD("TEXT_REVERSE_STEERING",reverse_enabled,CD_BOOL,NULL),
  // The gameplay modes, in the Settings window's order.
  CD_G("TEXT_SHOW_CROSSHAIR_8298D97C",show_crosshair,CD_BOOL,NULL),
  CD_G("TEXT_SHOW_BACKGROUND_44EE257A",show_background,CD_BOOL,NULL),
  CD_G("TEXT_BACKGROUND_SCALE_7487B99A",bg_scale,CD_FLOAT,"x"),
  CD_G("TEXT_SHOW_ACCESSORIES_F2A3EA68",show_accessories,CD_BOOL,NULL),
  CD_M("TEXT_SHOW_SNAKE_TAGS",show_snake_tags,CD_BOOL,NULL),
  CD_G("TEXT_SHOW_SHADOWS_22B3B1BB",show_shadows,CD_BOOL,NULL),
  CD_G("TEXT_DEATH_EFFECT_B6E19D4C",death_effect,CD_BOOL,NULL),
  CD_G("TEXT_OUTLINE_PLAYER_NAMES_0AF22944",player_names_outline,CD_BOOL,NULL),
  CD_GE("TEXT_RENDER_MODE_9E79ABE7",render_mode,cd_render_modes),
  CD_M("TEXT_CLASSIC_LOOK",classic_look,CD_BOOL,NULL),
  CD_M("TEXT_SMOOTH_SKIN",smooth_skin,CD_BOOL,NULL),
  CD_M("TEXT_HIGH_VISIBILITY",high_visibility,CD_BOOL,NULL),
  CD_G("TEXT_SEGMENT_SEPARATION_091C2CC4",qsm,CD_FLOAT,NULL),
  CD_P("TEXT_SEGMENT_COLOR",segment_color,CD_COLOR3,NULL),
  CD_P("TEXT_SHOW_SNAKE_SPINE",snake_spine,CD_BOOL,NULL),
  CD_PE("TEXT_SHOW_SNAKE_SPINE",spine_targets,cd_spine_targets),
  CD_P("TEXT_SPINE_COLOR",spine_color,CD_COLOR3,NULL),
  CD_P("TEXT_SKIN_TRANSPARENCY_387BABB1",skin_transparency,CD_PERCENT,NULL),
  CD_PE("TEXT_TRANSPARENCY_MODE_A34072F6",transparency_mode,cd_transparency_modes),
  CD_G("TEXT_BOOST_EFFECT_F543873A",show_boost,CD_BOOL,NULL),
  CD_GE("TEXT_BOOST_EFFECT_F543873A",boost_type,cd_boost_types),
  CD_G("TEXT_BOOST_EFFECT_STRENGTH_50BF079D",boost_strength,CD_FLOAT,"x"),
  CD_M("TEXT_BOOST_PULSE_INTERVAL",boost_pulse_interval,CD_FLOAT," s"),
  CD_M("TEXT_BOOST_SEGMENT_COLORS",boost_segment_colors,CD_BOOL,NULL),
  CD_GE("TEXT_FOOD_SHADER_487392FD",food_type,cd_food_types),
  CD_ME("TEXT_HIDE_FOOD",hide_food,cd_hide_food),
  CD_M("TEXT_FOOD_SHADER_ROTATION",food_rotation,CD_BOOL,NULL),
  CD_G("TEXT_FOOD_SCALE_3C049F54",food_scale,CD_FLOAT,"x"),
  CD_M("TEXT_FOOD_OPACITY",food_opacity,CD_PERCENT,NULL),
  CD_M("TEXT_FOOD_BRIGHTNESS",food_brightness,CD_FLOAT,NULL),
  CD_G("TEXT_FOOD_FLOAT_C2A7E95D",food_float,CD_BOOL,NULL),
  CD_G("TEXT_FOOD_FLICKER_7E21FFF8",food_flicker,CD_BOOL,NULL),
  CD_M("TEXT_FOOD_FLICKER_INTERVAL",food_flicker_interval,CD_FLOAT," s"),
  CD_P("TEXT_FOOD_NEON",food_neon,CD_BOOL,NULL),
  CD_G("TEXT_CONSTANT_FOOD_SCALE_06FC2A40",const_food_scale,CD_BOOL,NULL),
  CD_G("TEXT_UNIFORM_FOOD_COLOR_06A311C3",uniform_food_color,CD_BOOL,NULL),
  CD_G("TEXT_UNIFORM_FOOD_COLOR_06A311C3",food_color,CD_COLOR3,NULL),
  {"TEXT_FOOD_COLOR_RANGE",offsetof(user_settings,food_colors[0].enabled),CD_BOOL,0,NULL,0,NULL},{"TEXT_FOOD_COLOR_RANGE",offsetof(user_settings,food_colors[1].enabled),CD_BOOL,1,NULL,0,NULL},
  CD_M("TEXT_SNAKE_MOUTH",mouth,CD_BOOL,NULL),
  CD_ME("TEXT_SNAKE_MOUTH_SHAPE",mouth_shape,cd_mouths),
  CD_M("TEXT_SNAKE_MOUTH_SCALE",mouth_scale,CD_FLOAT,"x"),
  CD_M("TEXT_SNAKE_EMOTIONS",emotions,CD_BOOL,NULL),
  CD_M("TEXT_SNAKE_LIMBS",limbs,CD_BOOL,NULL),
  CD_ME("TEXT_SNAKE_LIMBS_STYLE",limb_style,cd_limbs),
  CD_M("TEXT_SNAKE_LIMBS_PAIRS",limb_pairs,CD_INT,NULL),
  CD_M("TEXT_SNAKE_LIMBS_SIZE",limb_size,CD_FLOAT,"x"),
  CD_M("TEXT_GORE",gore,CD_BOOL,NULL),
  CD_M("TEXT_GORE_SPLATTER",gore_splatter,CD_BOOL,NULL),
  CD_M("TEXT_GORE_DECALS",gore_decals,CD_BOOL,NULL),
  CD_M("TEXT_GORE_SKELETONS",gore_skeletons,CD_BOOL,NULL),
  CD_M("TEXT_GORE_FADE",gore_fade,CD_FLOAT," s"),
  CD_M("TEXT_FOOD_VILLAGE",village,CD_BOOL,NULL),
};
#define CONFIG_DIFF_ROWS (int)(sizeof(config_diff_rows)/sizeof(config_diff_rows[0]))
static int config_diff_components(const config_diff_row* r){return r->kind==CD_COLOR3?3:r->kind==CD_COLOR4?4:1;}
static bool config_diff_same(const config_diff_row* r,const user_settings* a,const user_settings* b){
  const char* x=(const char*)a+r->offset;const char* y=(const char*)b+r->offset;
  switch(r->kind){
    case CD_BOOL:case CD_NOT_BOOL:return (*(const bool*)x!=0)==(*(const bool*)y!=0);
    case CD_INT:case CD_ENUM:case CD_FONT:return *(const int*)x==*(const int*)y;
    default:{int n=r->kind==CD_FLOAT||r->kind==CD_PERCENT?1:config_diff_components(r);for(int i=0;i<n;i++)if(fabsf(((const float*)x)[i]-((const float*)y)[i])>(n>1?1/512.f:1e-4f))return false;return true;}
  }
}
// The value as the Settings window would show it; colours as #RRGGBB (their swatch is drawn beside).
static void config_diff_value(const config_diff_row* r,const user_settings* s,char* out,size_t size){
  const char* p=(const char*)s+r->offset;const char* unit=r->unit?r->unit:"";
  switch(r->kind){
    case CD_BOOL:snprintf(out,size,"%s",LocalizeText(*(const bool*)p?"TEXT_CONFIG_DIFF_ON":"TEXT_CONFIG_DIFF_OFF"));break;
    case CD_NOT_BOOL:snprintf(out,size,"%s",LocalizeText(*(const bool*)p?"TEXT_CONFIG_DIFF_OFF":"TEXT_CONFIG_DIFF_ON"));break;
    case CD_INT:snprintf(out,size,"%d%s",*(const int*)p,unit);break;
    case CD_FLOAT:snprintf(out,size,"%.2f%s",*(const float*)p,unit);break;
    case CD_PERCENT:snprintf(out,size,"%.0f%%",*(const float*)p*100);break;
    case CD_ENUM:{int v=*(const int*)p;snprintf(out,size,"%s",v>=0&&v<r->option_count?LocalizeText(r->options[v]):"?");break;}
    case CD_FONT:{int v=*(const int*)p;snprintf(out,size,"%s",v>=0&&v<(int)(sizeof(cd_font_names)/sizeof(cd_font_names[0]))?LocalizeText(cd_font_names[v]):"?");break;}
    default:{const float* c=(const float*)p;int k[3];for(int i=0;i<3;i++){float v=c[i]<0?0:c[i]>1?1:c[i];k[i]=(int)(v*255+.5f);}
      if(r->kind==CD_COLOR4)snprintf(out,size,"#%02X%02X%02X  %.0f%%",k[0],k[1],k[2],c[3]*100);else snprintf(out,size,"#%02X%02X%02X",k[0],k[1],k[2]);}
  }
}
// One value's cell: a colour's swatch, then the text (coloured when it is what differs).
static void config_diff_cell(const config_diff_row* r,const user_settings* s,ImVec4 color){
  char text[96];config_diff_value(r,s,text,sizeof(text));
  if(r->kind==CD_COLOR3||r->kind==CD_COLOR4){const float* c=(const float*)((const char*)s+r->offset);float h=igGetTextLineHeight();ImVec2 at;igGetCursorScreenPos(&at);
    ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+h*1.6f,at.y+h},igGetColorU32_Vec4((ImVec4){c[0],c[1],c[2],1}),3,0);
    ImDrawList_AddRect(igGetWindowDrawList(),at,(ImVec2){at.x+h*1.6f,at.y+h},0x60ffffff,3,0,1);igDummy((ImVec2){h*1.6f,h});igSameLine(0,6);}
  igTextColored(color,"%s",text);
}
// The table: every setting this config sets otherwise than the defaults or than the player has it. different_only:
// just those that would change for the player. Answers how many differ from the player's own.
static int config_diff_table(const user_settings* config,const user_settings* mine,bool different_only){
  user_settings* defaults=calloc(1,sizeof(user_settings));if(!defaults)return 0;user_settings_default(defaults);int differ=0,shown=0;
  if(igBeginTable("##config_diff",3,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)){
    igTableSetupColumn(LocalizeText("TEXT_CONFIG_DIFF_SETTING"),ImGuiTableColumnFlags_WidthStretch,1.3f,0);
    igTableSetupColumn(LocalizeText("TEXT_CONFIG_DIFF_THIS"),ImGuiTableColumnFlags_WidthStretch,1,0);
    igTableSetupColumn(LocalizeText("TEXT_CONFIG_DIFF_YOURS"),ImGuiTableColumnFlags_WidthStretch,1,0);
    igTableHeadersRow();
    for(int i=0;i<CONFIG_DIFF_ROWS;i++){const config_diff_row* r=&config_diff_rows[i];
      bool from_mine=!config_diff_same(r,config,mine),from_default=!config_diff_same(r,config,defaults);
      if(from_mine)differ++;
      if(!from_mine&&(different_only||!from_default))continue;
      shown++;igTableNextRow(0,0);igTableSetColumnIndex(0);
      if(r->mode>=0)igText("%s (%s)",LocalizeText(r->key),LocalizeText(r->mode?"TEXT_SETTINGS_MODE_ASSIST":"TEXT_SETTINGS_MODE_NORMAL"));else igText("%s",LocalizeText(r->key));
      igTableSetColumnIndex(1);config_diff_cell(r,config,from_mine?(ImVec4){.45f,.95f,.6f,1}:(ImVec4){.8f,.82f,.85f,1});
      igTableSetColumnIndex(2);config_diff_cell(r,mine,from_mine?(ImVec4){1,.75f,.35f,1}:(ImVec4){.55f,.58f,.62f,1});
    }
    igEndTable();
  }
  if(!shown)igTextDisabled("%s",LocalizeText(different_only?"TEXT_CONFIG_DIFF_NONE_MINE":"TEXT_CONFIG_DIFF_NONE"));
  free(defaults);return differ;
}
