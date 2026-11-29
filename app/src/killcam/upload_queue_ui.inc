// The upload queue: a pill on the title screen while clips are pending, and a Social-themed window of cards, one per
// upload (status icon, title, status line, slim progress bar, cancel / open action).
static bool upload_queue_active(int stage){return stage==CLIP_UPLOAD_QUEUED||stage==CLIP_UPLOAD_ENCODING||stage==CLIP_UPLOAD_SENDING;}
static ImVec4 upload_queue_color(int stage){
  return stage==CLIP_UPLOAD_FAILED?(ImVec4){1,.42f,.42f,1}:stage==CLIP_UPLOAD_DONE?(ImVec4){.4f,.85f,.55f,1}:stage==CLIP_UPLOAD_QUEUED?(ImVec4){1,.75f,.35f,1}:(ImVec4){.4f,.75f,1,1};
}
// A glyph centred on c by its visible bounds (icon glyphs carry a baseline offset).
static void upload_queue_glyph(ImDrawList* draw,ImVec2 c,unsigned code,ImU32 color){
  char text[4]={0};if(code<0x80)text[0]=(char)code;else if(code<0x800){text[0]=(char)(0xc0|(code>>6));text[1]=(char)(0x80|(code&63));}else{text[0]=(char)(0xe0|(code>>12));text[1]=(char)(0x80|((code>>6)&63));text[2]=(char)(0x80|(code&63));}
  const ImFontGlyph* g=ImFontBaked_FindGlyph(igGetFontBaked(),code);if(!g)return;
  ImDrawList_AddText_Vec2(draw,(ImVec2){(float)(int)(c.x-(g->X0+g->X1)*.5f),(float)(int)(c.y-(g->Y0+g->Y1)*.5f)},color,text,NULL);
}
// The round status badge: a tinted disc with the stage's mark (a spinning arc around it while it works).
static void upload_queue_badge(ImDrawList* draw,ImVec2 c,float r,int stage,ImVec4 tint){
  ImU32 ink=igColorConvertFloat4ToU32(tint),fill=igColorConvertFloat4ToU32((ImVec4){tint.x,tint.y,tint.z,.16f});
  ImDrawList_AddCircleFilled(draw,c,r,fill,32);
  if(stage==CLIP_UPLOAD_DONE){
    ImDrawList_AddLine(draw,(ImVec2){c.x-r*.42f,c.y+r*.02f},(ImVec2){c.x-r*.1f,c.y+r*.34f},ink,2.2f);
    ImDrawList_AddLine(draw,(ImVec2){c.x-r*.1f,c.y+r*.34f},(ImVec2){c.x+r*.44f,c.y-r*.3f},ink,2.2f);
  }else if(stage==CLIP_UPLOAD_FAILED)upload_queue_glyph(draw,c,'!',ink);
  else{
    upload_queue_glyph(draw,c,stage==CLIP_UPLOAD_QUEUED?0xe952:stage==CLIP_UPLOAD_ENCODING?0xe913:0xe9c3,ink);
    float spin=(float)igGetTime()*(stage==CLIP_UPLOAD_QUEUED?1.6f:4.f);
    ImDrawList_PathArcTo(draw,c,r-1,spin,spin+2.2f,24);ImDrawList_PathStroke(draw,ink,0,2);
  }
}
// A slim rounded bar; progress < 0 is indeterminate (a segment sweeping across).
static void upload_queue_bar(ImDrawList* draw,ImVec2 a,ImVec2 b,float progress,ImVec4 tint){
  float h=b.y-a.y;ImDrawList_AddRectFilled(draw,a,b,igGetColorU32_Col(ImGuiCol_FrameBg,1),h*.5f,0);
  ImU32 ink=igColorConvertFloat4ToU32(tint);
  if(progress>=0){float w=(b.x-a.x)*fminf(1,progress);if(w>=h)ImDrawList_AddRectFilled(draw,a,(ImVec2){a.x+w,b.y},ink,h*.5f,0);else if(w>0)ImDrawList_AddCircleFilled(draw,(ImVec2){a.x+h*.5f,a.y+h*.5f},h*.5f,ink,12);}
  else{
    float span=b.x-a.x,seg=span*.28f,t=fmodf((float)igGetTime()*.6f,1.f),x0=a.x-seg+(span+seg)*t;
    ImDrawList_PushClipRect(draw,a,b,true);ImDrawList_AddRectFilled(draw,(ImVec2){x0,a.y},(ImVec2){x0+seg,b.y},igColorConvertFloat4ToU32((ImVec4){tint.x,tint.y,tint.z,.75f}),h*.5f,0);ImDrawList_PopClipRect(draw);
  }
}
// The line under a card's title, in the stage's colour.
static void upload_queue_status_text(const clip_upload_status* item,char* out,size_t size){
  if(item->stage==CLIP_UPLOAD_QUEUED){
    char line[128];if(item->position>0)snprintf(line,sizeof(line),LocalizeText("TEXT_UPLOAD_QUEUE_POSITION"),item->position);else snprintf(line,sizeof(line),"%s",LocalizeText("TEXT_UPLOAD_QUEUE_WAITING"));
    if(item->wait_seconds>0){char wait[96];snprintf(wait,sizeof(wait),LocalizeText("TEXT_UPLOAD_QUEUE_RATE_WAIT"),item->wait_seconds);snprintf(out,size,"%s  ·  %s",line,wait);}
    else snprintf(out,size,"%s",line);
  }else if(item->stage==CLIP_UPLOAD_FAILED)snprintf(out,size,"%s",item->error);
  else snprintf(out,size,"%s",LocalizeText(item->stage==CLIP_UPLOAD_ENCODING?"TEXT_UPLOAD_QUEUE_ENCODING":item->stage==CLIP_UPLOAD_SENDING?"TEXT_UPLOAD_QUEUE_SENDING":"TEXT_CLIP_UPLOAD_DONE"));
}
static void upload_queue_card(const clip_upload_status* item,float width){
  ImDrawList* draw=igGetWindowDrawList();ImGuiStyle* s=igGetStyle();
  float line=igGetTextLineHeight(),pad=12,badge=line*1.25f,button=igGetFrameHeight();
  bool working=item->stage==CLIP_UPLOAD_ENCODING||item->stage==CLIP_UPLOAD_SENDING,bar=working||item->stage==CLIP_UPLOAD_QUEUED;
  float height=pad*2+line*2+4+(bar?12:0);
  ImVec2 at;igGetCursorScreenPos(&at);ImVec2 end={at.x+width,at.y+height};
  bool hovered=igIsMouseHoveringRect(at,end,true)&&igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
  ImVec4 tint=upload_queue_color(item->stage),bg=s->Colors[ImGuiCol_FrameBg];
  ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32((ImVec4){bg.x,bg.y,bg.z,fminf(1,bg.w+(hovered?.25f:.12f))}),9,0);
  ImDrawList_AddRect(draw,at,end,hovered?igColorConvertFloat4ToU32((ImVec4){tint.x,tint.y,tint.z,.55f}):igGetColorU32_Col(ImGuiCol_Border,1),9,0,1);
  // The stage's colour as an accent along the left edge.
  ImDrawList_AddRectFilled(draw,(ImVec2){at.x+1,at.y+8},(ImVec2){at.x+4,end.y-8},igColorConvertFloat4ToU32(tint),2,0);
  upload_queue_badge(draw,(ImVec2){at.x+pad+6+badge,at.y+height*.5f},badge,item->stage,tint);
  float text_x=at.x+pad+6+badge*2+12,right=end.x-pad-button-10;
  ImVec2 text={text_x,at.y+pad};ImDrawList_PushClipRect(draw,text,(ImVec2){right,end.y},true);
  ImDrawList_AddText_Vec2(draw,text,igGetColorU32_Col(ImGuiCol_Text,1),item->title[0]?item->title:"-",NULL);
  char status[320];upload_queue_status_text(item,status,sizeof(status));
  ImDrawList_AddText_Vec2(draw,(ImVec2){text.x,text.y+line+4},igColorConvertFloat4ToU32(tint),status,NULL);
  ImDrawList_PopClipRect(draw);
  if(bar){
    float bar_y=text.y+line*2+12,percent_w=0;char percent[16]="";
    if(working){snprintf(percent,sizeof(percent),"%d%%",(int)(item->progress*100+.5f));ImVec2 ps;igCalcTextSize(&ps,percent,NULL,false,-1);percent_w=ps.x+8;
      ImDrawList_AddText_Vec2(draw,(ImVec2){right-ps.x,bar_y+1-ps.y*.5f},igGetColorU32_Col(ImGuiCol_TextDisabled,1),percent,NULL);}
    upload_queue_bar(draw,(ImVec2){text_x,bar_y},(ImVec2){right-percent_w,bar_y+6},working?item->progress:-1,tint);
  }
  // The whole title and status when the card cuts them short.
  ImVec2 title_size,status_size;igCalcTextSize(&title_size,item->title,NULL,false,-1);igCalcTextSize(&status_size,status,NULL,false,-1);
  bool over_text=igIsMouseHoveringRect((ImVec2){text_x,at.y},(ImVec2){right,end.y},true);
  if(hovered&&over_text&&(text_x+fmaxf(title_size.x,status_size.x)>right)){igBeginTooltip();igPushTextWrapPos(igGetFontSize()*30);igTextUnformatted(item->title,NULL);igTextColored(tint,"%s",status);igPopTextWrapPos();igEndTooltip();}
  igSetCursorScreenPos((ImVec2){end.x-pad-button,at.y+(height-button)*.5f});
  if(upload_queue_active(item->stage)){
    igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,button*.5f);
    if(ui_social_icon_button("##cancel_upload",0xea0f,(ImVec2){button,button}))clip_upload_cancel_for(item->clip);
    igPopStyleVar(1);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CANCEL_19766ED6"));
  }else if(item->stage==CLIP_UPLOAD_DONE){
    igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,button*.5f);
    if(ui_social_icon_button("##open_clip",0xea1c,(ImVec2){button,button}))ui_clip_open(item->key);
    igPopStyleVar(1);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLIP_UPLOAD_OPEN"));
  }
  igSetCursorScreenPos(at);igDummy((ImVec2){width,height});
}
// A small rounded count chip: a coloured dot and text.
static void upload_queue_chip(ImDrawList* draw,ImVec2 at,const char* text,ImVec4 tint,float* width){
  ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);float h=size.y+8,w=size.x+h+10;
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+w,at.y+h},igColorConvertFloat4ToU32((ImVec4){tint.x,tint.y,tint.z,.14f}),h*.5f,0);
  ImDrawList_AddCircleFilled(draw,(ImVec2){at.x+h*.5f+2,at.y+h*.5f},3.5f,igColorConvertFloat4ToU32(tint),12);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+h,at.y+4},igColorConvertFloat4ToU32(tint),text,NULL);*width=w;
}
static void draw_upload_queue(tenv* env) {
  if(env->usr->gdata.curr_screen==PLAYING&&env->usr->gdata.conn==CONNECTED)return;
  static bool open;
  clip_upload_status items[26];int count=clip_upload_snapshot(items,26),pending=0,done=0,failed=0;float working=-1;
  for(int i=0;i<count;i++){if(upload_queue_active(items[i].stage))pending++;if(items[i].stage==CLIP_UPLOAD_DONE)done++;if(items[i].stage==CLIP_UPLOAD_FAILED)failed++;
    if((items[i].stage==CLIP_UPLOAD_ENCODING||items[i].stage==CLIP_UPLOAD_SENDING)&&working<0)working=items[i].progress;}
  if(pending&&env->usr->gdata.curr_screen==TITLE_SCREEN){
    // A pill at the top centre: the upload icon, the pending count, and a thin bar of the running upload under it.
    ImGuiViewport* vp=igGetMainViewport();
    igSetNextWindowPos((ImVec2){vp->Pos.x+vp->Size.x*.5f,vp->Pos.y+20},ImGuiCond_Always,(ImVec2){.5f,0});
    ImGuiStyle saved=ui_social_theme_begin();
    if(igBegin("##pending_upload_icon",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoFocusOnAppearing)){
      char label[64];snprintf(label,sizeof(label),ICON_UPLOAD "  %d###open_upload_queue",pending);
      float h=igGetFrameHeight();igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,h*.5f);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){h*.5f+6,igGetStyle()->FramePadding.y});
      ImVec4 blue={.4f,.75f,1,1};igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){blue.x,blue.y,blue.z,.35f+.3f*(.5f+.5f*sinf((float)igGetTime()*4))});igPushStyleVar_Float(ImGuiStyleVar_FrameBorderSize,1.5f);
      if(igButton(label,(ImVec2){0,0}))open=true;
      igPopStyleVar(3);igPopStyleColor(1);
      ImVec2 a,b;igGetItemRectMin(&a);igGetItemRectMax(&b);
      if(working>=0)upload_queue_bar(igGetWindowDrawList(),(ImVec2){a.x+h*.5f,b.y-4},(ImVec2){b.x-h*.5f,b.y-2},working,blue);
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_UPLOAD_QUEUE"));
    }igEnd();ui_social_theme_end(saved);
  }
  if(!open)return;
  ImGuiStyle theme=ui_social_theme_begin();
  ImGuiViewport* vp=igGetMainViewport();
  igSetNextWindowPos((ImVec2){vp->WorkPos.x+vp->WorkSize.x*.5f,vp->WorkPos.y+vp->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){640,480},ImGuiCond_Appearing);
  igSetNextWindowSizeConstraints((ImVec2){420,260},(ImVec2){FLT_MAX,FLT_MAX},NULL,NULL);
  if(igBegin(LocalizeLabel("TEXT_UPLOAD_QUEUE"),&open,ImGuiWindowFlags_NoCollapse)){
    ui_social_theme_background();
    ImDrawList* draw=igGetWindowDrawList();
    // Header: summary chips (pending, then the finished and failed counts), the hint behind an info mark on the right.
    ImVec2 at;igGetCursorScreenPos(&at);float x=at.x,w=0,info=igGetFrameHeight(),h=igGetTextLineHeight()+8,chip_y=at.y+(info-h)*.5f;char text[64];
    snprintf(text,sizeof(text),LocalizeText("TEXT_UPLOAD_QUEUE_PENDING"),pending);upload_queue_chip(draw,(ImVec2){x,chip_y},text,pending?upload_queue_color(CLIP_UPLOAD_SENDING):(ImVec4){.62f,.67f,.72f,1},&w);x+=w+8;
    if(done){snprintf(text,sizeof(text),"%d",done);upload_queue_chip(draw,(ImVec2){x,chip_y},text,upload_queue_color(CLIP_UPLOAD_DONE),&w);ImVec2 lo={x,chip_y},hi={x+w,chip_y+h};if(igIsMouseHoveringRect(lo,hi,true))igSetTooltip("%s",LocalizeText("TEXT_CLIP_UPLOAD_DONE"));x+=w+8;}
    if(failed){snprintf(text,sizeof(text),"! %d",failed);upload_queue_chip(draw,(ImVec2){x,chip_y},text,upload_queue_color(CLIP_UPLOAD_FAILED),&w);}
    igSetCursorPosX(igGetWindowWidth()-igGetStyle()->WindowPadding.x-info);
    igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,info*.5f);ui_social_icon_button("##upload_queue_hint",0xea0c,(ImVec2){info,info});igPopStyleVar(1);
    if(igIsItemHovered(0)){igBeginTooltip();igPushTextWrapPos(igGetFontSize()*24);igTextUnformatted(LocalizeText("TEXT_UPLOAD_QUEUE_HINT"),NULL);igPopTextWrapPos();igEndTooltip();}
    igSpacing();
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){0,0});
    if(ui_social_begin_child("##upload_queue_items",(ImVec2){0,0},0,0)){
      ImVec2 room;igGetContentRegionAvail(&room);
      if(!count){
        // Empty: the cloud and "0 pending", centred.
        float line=igGetTextLineHeight();snprintf(text,sizeof(text),LocalizeText("TEXT_UPLOAD_QUEUE_PENDING"),0);ImVec2 ts;igCalcTextSize(&ts,text,NULL,false,-1);
        ImVec2 c;igGetCursorScreenPos(&c);c.x+=room.x*.5f;c.y+=fmaxf(line*2,room.y*.38f);
        ImDrawList* d=igGetWindowDrawList();ImDrawList_AddCircleFilled(d,c,line*1.6f,igGetColorU32_Col(ImGuiCol_FrameBg,1),32);upload_queue_glyph(d,c,0xe9c1,igGetColorU32_Col(ImGuiCol_TextDisabled,1));
        ImDrawList_AddText_Vec2(d,(ImVec2){c.x-ts.x*.5f,c.y+line*2.3f},igGetColorU32_Col(ImGuiCol_TextDisabled,1),text,NULL);
      }else for(int i=0;i<count;i++){igPushID_Int(i);upload_queue_card(&items[i],room.x);igPopID();}
    }igEndChild();igPopStyleVar(1);igPopStyleColor(1);
  }igEnd();
  ui_social_theme_end(theme);
}
