// Single decorations are 10000-19999 (built-in, illustrated, extra sets); packs start at 20000 (backend decorationPackFirstID).
static bool decoration_item(int kind){return kind>=10000&&kind<20000;}

static void decoration_sample(ImDrawList* draw,ImVec2 at,ImVec2 end,int id,int category,int variant,const int* palette);
static const social_decoration* decoration_find(const social_snapshot* d,int id){
  for(size_t i=0;i<d->decoration_count;i++)if(d->decorations[i].id==id)return &d->decorations[i];
  return NULL;
}

static ImVec4 decoration_color(int variant,const int* palette,bool secondary,float alpha){
  static const unsigned colors[10][2]={
    {0xffcb73,0xed7154},{0xb4f1ff,0x5688e6},{0xb6f083,0x278f70},{0xffbce0,0xcf537e},{0xeafa63,0x64aaec},
    {0xeddefb,0x8274ba},{0xff9158,0xdf5247},{0x79f9d7,0x3384bd},{0xefabfb,0x776ce4},{0xfbd89c,0x8795ff}};
  unsigned rgb=colors[variant>=1&&variant<=10?variant-1:0][secondary];
  if(palette&&palette[secondary]>0&&palette[secondary]<=0x1000000)rgb=(unsigned)palette[secondary]-1;
  return (ImVec4){(rgb>>16)/255.0f,(rgb>>8&255)/255.0f,(rgb&255)/255.0f,alpha};
}

static void decoration_avatar(ImDrawList* draw,ImVec2 center,float radius,int variant,const int* palette){
  if(variant<1||variant>10)return;
  const float turn=6.2831853f,rotation=(float)igGetTime()*(.28f+variant*.046f);
  int segments=2+variant%5;
  for(int i=0;i<segments;i++){
    float angle=rotation+turn*i/segments;
    ImU32 ink=igColorConvertFloat4ToU32(decoration_color(variant,palette,i%2,.95f));
    ImDrawList_PathArcTo(draw,center,radius+1,angle,angle+turn/segments*.76f,16);
    ImDrawList_PathStroke(draw,ink,0,variant==7?3:2);
    if(variant%2)ImDrawList_AddCircleFilled(draw,(ImVec2){center.x+cosf(angle)*(radius+2),center.y+sinf(angle)*(radius+2)},2,ink,8);
  }
}

static void decoration_panel(ImDrawList* draw,ImVec2 lo,ImVec2 hi,int variant,const int* palette,bool profile){
  if(variant<1||variant>10||hi.x<=lo.x||hi.y<=lo.y)return;
  ImVec4 a=decoration_color(variant,palette,false,profile?.18f:.27f),b=decoration_color(variant,palette,true,profile?.28f:.33f);
  ImU32 first=igColorConvertFloat4ToU32(a),last=igColorConvertFloat4ToU32(b);
  ImDrawList_AddRectFilledMultiColor(draw,lo,hi,first,profile?last:0,last,0);
  if(!profile)ImDrawList_AddRectFilled(draw,lo,(ImVec2){lo.x+3,hi.y},first|0xff000000,3,ImDrawFlags_RoundCornersLeft);
  ImDrawList_PushClipRect(draw,lo,hi,true);
  float t=(float)igGetTime();
  for(int i=0;i<(profile?14:5);i++){
    float x=lo.x+(hi.x-lo.x)*fmodf(.31f+i*.38197f,1);
    float y=lo.y+(hi.y-lo.y)*(.12f+.73f*fmodf(i*.277f+t*(.07f+variant*.004f),1));
    float r=1.5f+(i%4)*.65f;
    ImU32 ink=igColorConvertFloat4ToU32(decoration_color(variant,palette,i%2,profile?.47f:.26f));
    if(variant%3==0){
      ImDrawList_AddLine(draw,(ImVec2){x-r,y},(ImVec2){x+r,y},ink,1.5f);
      ImDrawList_AddLine(draw,(ImVec2){x,y-r},(ImVec2){x,y+r},ink,1.5f);
    }else if(variant%3==1)ImDrawList_AddCircleFilled(draw,(ImVec2){x,y},r,ink,10);
    else ImDrawList_AddCircle(draw,(ImVec2){x,y},r,ink,12,1);
  }
  ImDrawList_PopClipRect(draw);
}

static void decoration_profile_frame(int variant,const int* palette){
  if(variant<1||variant>10)return;
  ImVec2 window,size,lo;
  igGetWindowPos(&window);igGetWindowSize(&size);igGetCursorScreenPos(&lo);
  const ImVec2 hi={window.x+size.x-8,window.y+size.y-8};
  if(hi.x<=lo.x||hi.y<=lo.y)return;
  ImDrawList* draw=igGetWindowDrawList();
  const float pulse=.43f+.17f*sinf((float)igGetTime()*.8f);
  const ImU32 ink=igColorConvertFloat4ToU32(decoration_color(variant,palette,false,pulse));
  ImDrawList_AddRect(draw,(ImVec2){lo.x-3,lo.y-3},hi,ink,7,0,1.5f);
}

static ImFont* decoration_name_font(int variant){
  static const char* const names[]={"Georgia","Courier New","Trebuchet MS","Segoe Script","Consolas","Palatino Linotype Italic","Verdana","Impact","Lucida Console","Cambria"};
  if(variant<1||variant>10)return NULL;
  const system_font* fonts;
  int n=imgui_system_fonts(&fonts);
  for(int i=0;i<n;i++)if(!strcmp(fonts[i].name,names[variant-1]))return imgui_font_preview(i);
  return NULL;
}

static const char* decoration_category(int category){
  static const char* const labels[]={"Avatar effects","Profile card effects","Display name fonts","Profile effects"};
  return category>=1&&category<=4?LocalizeLegacyText(labels[category-1]):"";
}

static void decoration_preview(const social_decoration* x){
  ImVec2 at;igGetCursorScreenPos(&at);
  const ImVec2 size={96,56},end={at.x+size.x,at.y+size.y};
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,at,end,0xff281c18,6,0);
  decoration_sample(draw,at,end,x->id,x->category,x->variant,x->palette);
  igDummy(size);
}
// A decoration drawn on a sample (an avatar, a card, a name or a profile) filling at..end; id: its design, if any.
// The studio's editor draws its draft through design (NULL: the catalog's design for id).
static void decoration_sample_design(ImDrawList* draw,ImVec2 at,ImVec2 end,const dfx_design* design,int category,int variant,const int* palette){
  const ImVec2 middle={(at.x+end.x)*.5f,(at.y+end.y)*.5f};float h=end.y-at.y,radius=fminf(16*h/56,(end.x-at.x)*.3f);
  if(design&&!design->base&&category!=3)variant=0;
  ImDrawList_PushClipRect(draw,at,end,true);
  dfx_box panel={middle.x,middle.y,(end.x-at.x)*.5f-3,(end.y-at.y)*.5f-3,0};panel.r=fminf(panel.hw,panel.hh);
  if(category==2||category==4){
    decoration_panel(draw,(ImVec2){at.x+3,at.y+3},(ImVec2){end.x-3,end.y-3},variant,palette,category==4);
    if(design)dfx_draw(draw,design,panel,category,true);
  }
  if(category==3){
    ImFont* selected=decoration_name_font(variant),*font=selected?selected:igGetFont();
    const char* sample="Vlither";ImVec2 text;float px=18*h/56;
    ImFont_CalcTextSizeA(&text,font,px,FLT_MAX,0,sample,NULL,NULL);ImVec2 p={middle.x-text.x/2,middle.y-text.y/2};
    dfx_box name={middle.x,middle.y,text.x*.5f+4,text.y*.5f+2,text.y*.5f};
    if(design){dfx_draw(draw,design,name,3,true);if(design->text_glow)for(int i=0;i<8;i++){float a=i*.7853982f;ImDrawList_AddText_FontPtr(draw,font,px,(ImVec2){p.x+cosf(a)*1.6f,p.y+sinf(a)*1.6f},dfx_color(design->text_glow,.35f),sample,NULL,0,NULL);}}
    ImDrawList_AddText_FontPtr(draw,font,px,p,design&&design->text?dfx_color(design->text,1):0xfff7f3ea,sample,NULL,0,NULL);
    if(design)dfx_draw(draw,design,name,3,false);
  }else{
    if(category==1&&design)dfx_draw(draw,design,(dfx_box){middle.x,middle.y,radius,radius,radius},1,true);
    ImDrawList_AddCircleFilled(draw,middle,radius,0xff574645,24);
    ImDrawList_AddCircleFilled(draw,middle,radius*.25f,0xffeee8df,12);
    if(category==1){decoration_avatar(draw,middle,radius+1,variant,palette);if(design)dfx_draw(draw,design,(dfx_box){middle.x,middle.y,radius,radius,radius},1,false);}
  }
  if((category==2||category==4)&&design)dfx_draw(draw,design,panel,category,false);
  ImDrawList_PopClipRect(draw);
}
static void decoration_sample(ImDrawList* draw,ImVec2 at,ImVec2 end,int id,int category,int variant,const int* palette){
  decoration_sample_design(draw,at,end,dfx_design_of(id),category,variant,palette);
}
