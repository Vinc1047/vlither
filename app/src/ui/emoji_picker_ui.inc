static char emoji_query[64];
static int emoji_jump=-1,emoji_section_on;
static const char* const emoji_section_keys[]={"TEXT_EMOJI_CAT_SMILEYS","TEXT_EMOJI_CAT_PEOPLE","TEXT_EMOJI_CAT_ANIMALS","TEXT_EMOJI_CAT_FOOD","TEXT_EMOJI_CAT_ACTIVITIES","TEXT_EMOJI_CAT_TRAVEL","TEXT_EMOJI_CAT_OBJECTS","TEXT_EMOJI_CAT_SYMBOLS","TEXT_EMOJI_CAT_FLAGS"};
// The emoji each category's tab shows (one of its own when the sheet has it, else its first).
static uint32_t emoji_section_icon(size_t section,const uint32_t* codes,size_t count){
  static const uint32_t wanted[]={0x1F600,0x1F44B,0x1F43B,0x1F354,0x26BD,0x1F697,0x1F4A1,0x1F523,0x1F3C1};
  if(section<sizeof(wanted)/sizeof(wanted[0]))for(size_t i=0;i<count;i++)if(codes[i]==wanted[section])return wanted[section];
  return count?codes[0]:0x1F600;}
// One grid of emojis, rows out of sight laid out as blank space only. True with the one clicked in *picked.
static bool emoji_rows(const uint32_t* codes,size_t count,int columns,float cell,uint32_t* picked){
  bool chosen=false;float gap=2,width=columns*(cell+gap)-gap;char label[24];
  for(size_t row=0;row*columns<count;row++){
    ImVec2 at;igGetCursorScreenPos(&at);
    if(!igIsRectVisible_Vec2(at,(ImVec2){at.x+width,at.y+cell})){igDummy((ImVec2){width,cell});continue;}
    for(size_t i=row*columns;i<count&&i<(row+1)*columns;i++){
      int bytes=emoji_utf8(codes[i],label);snprintf(label+bytes,sizeof(label)-(size_t)bytes,"##e%X",(unsigned)codes[i]);
      if(i>row*columns)igSameLine(0,gap);
      if(igButton(label,(ImVec2){cell,cell})){*picked=codes[i];chosen=true;}
    }
  }
  return chosen;}
// The Emoji tab (and the reactions' More): tabs, search and the list, width x height. True with the one picked in
// *picked (it also goes first in Recent).
static bool emoji_panel(uint32_t* picked,float width,float height,const char* search_key){
  bool chosen=false;float cell=igGetFontSize()+10,gap=2;ImGuiStyle* style=igGetStyle();
  size_t sections=emoji_category_count();size_t recent_count;const uint32_t* recent=emoji_recent(&recent_count);
  // Category tabs: Recent (the stopwatch, the game's own "time" glyph) and one per category, sharing the width.
  int tabs=(int)sections+1;float tab_w=floorf(width/(float)tabs),tab_h=cell+6;ImDrawList* draw=igGetWindowDrawList();
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){0,0});
  for(int t=0;t<tabs;t++){
    if(t)igSameLine(0,0);ImVec2 at;igGetCursorScreenPos(&at);igPushID_Int(t);
    bool click=igInvisibleButton("##emoji_section",(ImVec2){tab_w,tab_h},0),hot=igIsItemHovered(0);igPopID();
    bool on=!emoji_query[0]&&emoji_section_on==t;
    if(hot){ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+tab_w,at.y+tab_h},0x14ffffff,4,0);igSetMouseCursor(ImGuiMouseCursor_Hand);
      igSetTooltip("%s",LocalizeText(t==0?"TEXT_EMOJI_CAT_RECENT":(size_t)(t-1)<sizeof(emoji_section_keys)/sizeof(emoji_section_keys[0])?emoji_section_keys[t-1]:"TEXT_EMOJI"));}
    char text[8];
    if(t==0){text[0]=(char)0xee;text[1]=(char)(0x80|((0xe952>>6)&63));text[2]=(char)(0x80|(0xe952&63));text[3]=0;}
    else{size_t n;const uint32_t* codes=emoji_category((size_t)t-1,&n);emoji_utf8(emoji_section_icon((size_t)t-1,codes,n),text);}
    ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);
    ImDrawList_AddText_Vec2(draw,(ImVec2){roundf(at.x+(tab_w-size.x)*.5f),roundf(at.y+(tab_h-size.y)*.5f-1)},on||hot?0xffffffff:0xa0ffffff,text,NULL);
    if(on)ImDrawList_AddRectFilled(draw,(ImVec2){at.x+tab_w*.2f,at.y+tab_h-3},(ImVec2){at.x+tab_w*.8f,at.y+tab_h},0xff7ac25e,2,0);
    if(click){emoji_query[0]=0;emoji_jump=t;emoji_section_on=t;}
  }
  igPopStyleVar(1);
  // The search box, the whole width, with its New bubble until it is used.
  igSpacing();
  bool search_new=search_key&&!ui_settings_seen(search_key);float bubble=search_new?ui_settings_new_bubble_width()+6:0;
  igSetNextItemWidth(width-bubble);
  bool changed=igInputTextWithHint("##emoji_query",LocalizeText("TEXT_EMOJI_SEARCH_HINT"),emoji_query,sizeof(emoji_query),0,NULL,NULL);
  if(search_new&&(igIsItemActivated()||(changed&&emoji_query[0])))ui_settings_mark_seen(search_key);
  if(search_new){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,search_key);}
  // The list.
  float list_h=fmaxf(cell*2,height-tab_h-igGetFrameHeightWithSpacing()-style->ItemSpacing.y*2);
  int columns=(int)fmaxf(6,floorf((width-style->ScrollbarSize-2*ui_social_window_padding(style->WindowPadding).x+gap)/(cell+gap)));
  ui_social_begin_child("##emoji_list",(ImVec2){width,list_h},0,0);
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){0,0});igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){2,2});
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){0,0,0,0});
  if(emoji_query[0]){
    static uint32_t found[2048];size_t n=emoji_search(emoji_query,found,sizeof(found)/sizeof(found[0]));
    if(n)chosen=emoji_rows(found,n,columns,cell,picked);
    else igTextDisabled("%s",LocalizeText("TEXT_EMOJI_SEARCH_NONE"));
  }else{
    float top=igGetScrollY();int lit=0;
    for(int t=0;t<tabs;t++){
      const uint32_t* codes;size_t n;
      if(t==0){codes=recent;n=recent_count;}else codes=emoji_category((size_t)t-1,&n);
      if(t==0&&!n)continue;
      float y=igGetCursorPosY();if(emoji_jump==t){igSetScrollY_Float(y);emoji_jump=-1;}
      if(y<=top+cell*.5f)lit=t;
      igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){2,6});
      igTextDisabled("%s",LocalizeText(t==0?"TEXT_EMOJI_CAT_RECENT":(size_t)(t-1)<sizeof(emoji_section_keys)/sizeof(emoji_section_keys[0])?emoji_section_keys[t-1]:"TEXT_EMOJI"));
      igPopStyleVar(1);
      // Recent and a category can show the same emoji in this child window.
      igPushID_Int(t);
      if(emoji_rows(codes,n,columns,cell,picked))chosen=true;
      igPopID();
      igDummy((ImVec2){1,4});
    }
    // The tab of the heading at the top (Recent when it is empty and the list starts with the first category).
    if(emoji_jump<0)emoji_section_on=lit==0&&!recent_count?1:lit;
    // A tab clicked whose heading is not drawn yet this frame: scrolled to on the next one.
    if(emoji_jump==0&&!recent_count)emoji_jump=-1;
  }
  igPopStyleColor(1);igPopStyleVar(2);
  igEndChild();
  if(chosen)emoji_recent_add(*picked);
  return chosen;}
// Every emoji, for the reactions' More: the same panel.
static bool emoji_grid(uint32_t* picked){
  float cell=igGetFontSize()+10;
  return emoji_panel(picked,11*(cell+2)+igGetStyle()->ScrollbarSize+2*ui_social_window_padding(igGetStyle()->WindowPadding).x,cell*9,"CHAT_EMOJI_SEARCH");}

static void open_picker_popup(const char* id){
  emoji_query[0]=0;
  emoji_jump=-1;
  igOpenPopup_Str(id,0);
}

// Begin the popup and its page. The caller ends the page before adding any media tabs.
static bool begin_picker_popup(const char* id,ImVec2 min,ImVec2 max,bool media,ImVec2* page){
  float cell=igGetFontSize()+10,scrollbar=igGetStyle()->ScrollbarSize;
  ImVec2 pad=ui_social_window_padding((ImVec2){10,10});
  *page=(ImVec2){fmaxf(3*(124+6)+scrollbar,4*84+3*6+scrollbar+4)+8,fmaxf(cell*12,400)};
  igSetNextWindowPos((ImVec2){max.x,min.y-4},ImGuiCond_Appearing,(ImVec2){1,1});
  igSetNextWindowSize((ImVec2){page->x+2*pad.x,page->y+(media?igGetFrameHeightWithSpacing()+10:0)+2*pad.y},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,pad);
  bool open=igBeginPopup(id,ImGuiWindowFlags_NoScrollbar);
  igPopStyleVar(1);
  if(!open)return false;

  keep_popup_on_screen();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){0,0});
  igBeginChild_Str("##picker_page",*page,0,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
  igPopStyleVar(1);
  return true;
}

static void end_picker_popup(void){
  if(igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  igEndPopup();
}

// Icon selection closes the popup after one pick. The marker dialog still owns its draft and Save action.
static bool emoji_icon_picker(const char* button_id,const char* popup_id,const char* discovery_key,uint32_t* picked){
  if(icon_button(button_id,0xe9e1,igGetFrameHeight()))open_picker_popup(popup_id);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_EMOJI"));
  ImVec2 min,max,page;igGetItemRectMin(&min);igGetItemRectMax(&max);
  if(discovery_key&&!ui_settings_seen(discovery_key))ui_settings_new_bubble_for(max.x+6,min.y,max.y-min.y,discovery_key);
  if(!begin_picker_popup(popup_id,min,max,false,&page))return false;

  if(discovery_key)ui_settings_mark_seen(discovery_key);
  bool chosen=emoji_panel(picked,page.x,page.y,NULL);
  igEndChild();
  if(chosen)igCloseCurrentPopup();
  end_picker_popup();
  return chosen;
}
