// The chat picker (user, 2026-11-21): the smiley beside a chat's input opens one window laid out like WhatsApp's.
// Emoji: a row of category tabs (Recent first), a search box (names and keywords of every client language, emoji.c
// emoji_search) and one scrolling list with a heading per category; a tab scrolls to its heading and the heading at the
// top lights its tab. GIF and Stickers are tabs along its bottom (they left the + menu), each showing the picker it had.
// New bubbles: CHAT_EMOJI_PICKER on the smiley (opening it shows the window, so opening acknowledges it) while it or
// one of the additions inside is new; CHAT_EMOJI_SEARCH on the search box until it is used; CHAT_PICKER_TABS on the
// bottom tabs until GIF or Stickers is opened. The sticker keys keep their own bubbles inside the Stickers tab.
#define CHAT_PICKER_EMOJI 0
#define CHAT_PICKER_GIF 1
#define CHAT_PICKER_STICKERS 2
#define CHAT_PICKED_GIF 1
#define CHAT_PICKED_STICKER 2
static int chat_picker_tab;
#include "emoji_picker_ui.inc"
// The smiley beside a chat's (or a comment's) input and its window. Emojis go into input at the caret the input last
// reported (the window stays open across picks). With media (where GIFs and stickers can be sent), the GIF and
// Stickers tabs too: CHAT_PICKED_GIF when a GIF was picked (gif holds its address), CHAT_PICKED_STICKER when a sticker
// was sent (or, with sticker_picked, chosen: its id there). sticker_key: the New bubble key of the stickers there.
static int chat_picker(const social_snapshot* d,char* input,mention_picker_state* state,bool media,social_channel channel,social_id target,social_id reply,bool blocked,social_id* sticker_picked,const char* sticker_key,char* gif,size_t gif_size,float button_side){
  float side=igGetFrameHeight();int result=0;const char* stickers_key=sticker_key?sticker_key:"CHAT_STICKERS";
  bool stickers_new=media&&stickers_key[0]&&(!ui_settings_seen(stickers_key)||!sticker_key&&(!ui_settings_seen(STICKER_FAVORITES_KEY)||!ui_settings_seen(STICKER_EXPLORE_KEY)));
  bool tabs_new=media&&!ui_settings_seen("CHAT_PICKER_TABS");
  bool fresh=!ui_settings_seen("CHAT_EMOJI_PICKER")||!ui_settings_seen("CHAT_EMOJI_SEARCH")||tabs_new||stickers_new;
  if(icon_button("##emoji",0xe9e1,button_side)){open_picker_popup("##chat_picker");ui_settings_mark_seen("CHAT_EMOJI_PICKER");if(!media)chat_picker_tab=CHAT_PICKER_EMOJI;sticker_manage=false;sticker_explore_asked=false;}
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(media?"TEXT_CHAT_PICKER_TIP":"TEXT_EMOJI"));
  ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);
  if(fresh)ui_settings_new_bubble_for(max.x-ui_settings_new_bubble_width()*.5f,min.y-6,12,"CHAT_EMOJI_PICKER");
  ImVec2 page;
  if(!begin_picker_popup("##chat_picker",min,max,media,&page))return 0;
  if(!media)chat_picker_tab=CHAT_PICKER_EMOJI;
  if(chat_picker_tab==CHAT_PICKER_EMOJI){uint32_t code;if(emoji_panel(&code,page.x,page.y,"CHAT_EMOJI_SEARCH"))emoji_insert(input,state,code);}
  else if(chat_picker_tab==CHAT_PICKER_GIF){char chosen[SOCIAL_TEXT];if(gif_picker_body(chosen,sizeof(chosen),page.y)&&!blocked){snprintf(gif,gif_size,"%s",chosen);result=CHAT_PICKED_GIF;igCloseCurrentPopup();}}
  else if(d){if(sticker_picker_body(d,channel,target,reply,blocked,sticker_picked))result=CHAT_PICKED_STICKER;}
  igEndChild();
  // The bottom tabs: Emoji, GIF, Stickers, one segmented row in the middle.
  if(media){
    float tab_w=fmaxf(side*1.8f,GIF_PICKER_WIDTH),row=3*tab_w+2;ImVec2 room;igGetContentRegionAvail(&room);
    igSetCursorPosY(igGetCursorPosY()+4);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-row)*.5f));
    ImDrawList* draw=igGetWindowDrawList();ImVec2 start;igGetCursorScreenPos(&start);
    ImDrawList_AddRect(draw,(ImVec2){start.x-1,start.y-1},(ImVec2){start.x+row+1,start.y+side+1},0x30ffffff,side*.5f,0,1);
    for(int t=0;t<3;t++){
      if(t)igSameLine(0,1);ImVec2 at;igGetCursorScreenPos(&at);igPushID_Int(t);
      bool click=igInvisibleButton("##picker_tab",(ImVec2){tab_w,side},0),hot=igIsItemHovered(0);igPopID();
      bool on=chat_picker_tab==t;ImDrawFlags corners=t==0?ImDrawFlags_RoundCornersLeft:t==2?ImDrawFlags_RoundCornersRight:ImDrawFlags_RoundCornersNone;
      if(on||hot)ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+tab_w,at.y+side},on?0x30ffffff:0x14ffffff,side*.5f,corners);
      if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText(t==0?"TEXT_EMOJI":t==1?"TEXT_CHAT_PLUS_GIF":"TEXT_CHAT_PLUS_STICKERS"));}
      ImU32 ink=on?0xffffffff:0xb0ffffff;
      if(t==1){const char* label=LocalizeText("TEXT_GIF");ImVec2 size;igCalcTextSize(&size,label,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){roundf(at.x+(tab_w-size.x)*.5f),roundf(at.y+(side-size.y)*.5f)},ink,label,NULL);}
      else{unsigned icon=t==0?0xe9e1:0xe90d;char text[4]={(char)(0xe0|(icon>>12)),(char)(0x80|((icon>>6)&63)),(char)(0x80|(icon&63)),0};ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){roundf(at.x+(tab_w-size.x)*.5f),roundf(at.y+(side-size.y)*.5f)},ink,text,NULL);}
      if(t==1&&tabs_new)ui_settings_new_bubble_for(at.x+tab_w-ui_settings_new_bubble_width()*.5f,at.y-6,12,"CHAT_PICKER_TABS");
      if(t==2&&!tabs_new&&stickers_new){const char* key=!ui_settings_seen(stickers_key)?stickers_key:!ui_settings_seen(STICKER_FAVORITES_KEY)?STICKER_FAVORITES_KEY:STICKER_EXPLORE_KEY;ui_settings_new_bubble_for(at.x+tab_w-ui_settings_new_bubble_width()*.5f,at.y-6,12,key);}
      if(click&&!on){chat_picker_tab=t;if(t){ui_settings_mark_seen("CHAT_PICKER_TABS");}if(t==2){if(stickers_key[0])ui_settings_mark_seen(stickers_key);sticker_manage=false;sticker_explore_asked=false;}}
    }
  }
  end_picker_popup();
  return result;}
