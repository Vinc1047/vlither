// Regions: the continent a player chose. With one chosen they receive the global chat of that region alone
// and their All Users list holds that region's players. It is picked on a map of the world, drawn here from
// rough outlines of the continents (longitude, latitude), which light up under the pointer.
static float action_width(const char* label);
static const char* const region_names[SOCIAL_REGIONS]={"TEXT_REGION_NONE","TEXT_REGION_AFRICA","TEXT_REGION_ASIA","TEXT_REGION_EUROPE","TEXT_REGION_NORTH_AMERICA","TEXT_REGION_SOUTH_AMERICA","TEXT_REGION_OCEANIA"};
// A region's "flag": the globe turned to that side of the world.
static const char* const region_globes[SOCIAL_REGIONS]={"","\xF0\x9F\x8C\x8D","\xF0\x9F\x8C\x8F","\xF0\x9F\x8C\x8D","\xF0\x9F\x8C\x8E","\xF0\x9F\x8C\x8E","\xF0\x9F\x8C\x8F"};
static const ImU32 region_colors[SOCIAL_REGIONS]={0,0xff4aa3e0,0xff5a5ad6,0xffd68a4a,0xff5ab86a,0xff4ac8c8,0xffc86ab0};
static int region_of_self(const social_snapshot* d){const social_profile* me=social_get_profile(d,d->self_id);return me&&me->region>0&&me->region<SOCIAL_REGIONS?me->region:0;}
// "Selected Region [globe] Name", centred on its line. Nothing for a player without one.
static void region_label(int region){
  if(region<=0||region>=SOCIAL_REGIONS)return;
  char line[160];snprintf(line,sizeof(line),"%s %s %s",LocalizeText("TEXT_REGION_SELECTED"),region_globes[region],LocalizeText(region_names[region]));
  centered_heading(line,(ImVec4){.47f,.78f,1,1});
}
#include "world_shapes.h"
#define REGION_PART(region,shape) {region,shape,(int)(sizeof(shape)/sizeof(shape[0])/2)}
static const struct{int region;const float* points;int count;} region_parts[]={
  REGION_PART(SOCIAL_REGION_NORTH_AMERICA,shape_north_america),REGION_PART(SOCIAL_REGION_NORTH_AMERICA,shape_greenland),REGION_PART(SOCIAL_REGION_SOUTH_AMERICA,shape_south_america),
  REGION_PART(SOCIAL_REGION_EUROPE,shape_europe),REGION_PART(SOCIAL_REGION_EUROPE,shape_britain),REGION_PART(SOCIAL_REGION_EUROPE,shape_ireland),REGION_PART(SOCIAL_REGION_EUROPE,shape_iceland),
  REGION_PART(SOCIAL_REGION_AFRICA,shape_africa),REGION_PART(SOCIAL_REGION_AFRICA,shape_madagascar),
  REGION_PART(SOCIAL_REGION_ASIA,shape_asia),REGION_PART(SOCIAL_REGION_ASIA,shape_japan),REGION_PART(SOCIAL_REGION_ASIA,shape_sumatra),REGION_PART(SOCIAL_REGION_ASIA,shape_borneo),REGION_PART(SOCIAL_REGION_ASIA,shape_philippines),REGION_PART(SOCIAL_REGION_ASIA,shape_java),
  REGION_PART(SOCIAL_REGION_OCEANIA,shape_australia),REGION_PART(SOCIAL_REGION_OCEANIA,shape_tasmania),REGION_PART(SOCIAL_REGION_OCEANIA,shape_new_zealand_north),REGION_PART(SOCIAL_REGION_OCEANIA,shape_new_zealand_south),REGION_PART(SOCIAL_REGION_OCEANIA,shape_new_guinea)};
#undef REGION_PART
#define REGION_PARTS ((int)(sizeof(region_parts)/sizeof(region_parts[0])))
// The map shows latitudes 84 north to 58 south: no continent to choose lies beyond.
#define REGION_NORTH WORLD_NORTH
#define REGION_SOUTH WORLD_SOUTH
static bool region_inside(const float* points,int count,float lon,float lat){
  bool inside=false;
  for(int i=0,j=count-1;i<count;j=i++){float xi=points[i*2],yi=points[i*2+1],xj=points[j*2],yj=points[j*2+1];
    if((yi>lat)!=(yj>lat)&&lon<(xj-xi)*(lat-yi)/(yj-yi)+xi)inside=!inside;}
  return inside;
}
// The world map, width pixels wide at the cursor. Returns the region clicked (0 none); *hovered is the one under the pointer.
static int region_map(float width,int selected,int* hovered){
  float height=width*(REGION_NORTH-REGION_SOUTH)/360;ImVec2 min;igGetCursorScreenPos(&min);ImVec2 max={min.x+width,min.y+height};
  igInvisibleButton("##region_map",(ImVec2){width,height},0);bool over=igIsItemHovered(0),clicked=igIsItemClicked(ImGuiMouseButton_Left);
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,min,max,0xff2a1c12,8,0);
  // A faint grid: every 30 degrees.
  for(int lon=-150;lon<=150;lon+=30){float x=min.x+(lon+180)/360.0f*width;ImDrawList_AddLine(draw,(ImVec2){x,min.y},(ImVec2){x,max.y},0x14ffffff,1);}
  for(int lat=-30;lat<=60;lat+=30){float y=min.y+(REGION_NORTH-lat)/(REGION_NORTH-REGION_SOUTH)*height;ImDrawList_AddLine(draw,(ImVec2){min.x,y},(ImVec2){max.x,y},0x14ffffff,1);}
  *hovered=0;
  if(over){ImVec2 mouse;igGetMousePos(&mouse);float lon=(mouse.x-min.x)/width*360-180,lat=REGION_NORTH-(mouse.y-min.y)/height*(REGION_NORTH-REGION_SOUTH);
    for(int p=0;p<REGION_PARTS;p++)if(region_inside(region_parts[p].points,region_parts[p].count,lon,lat))*hovered=region_parts[p].region;
    // The small ones (islands, the narrow lands) are easier to hit with some room around them.
    if(!*hovered){float best=6*6;for(int p=0;p<REGION_PARTS;p++)for(int k=0;k<region_parts[p].count;k++){float dx=region_parts[p].points[k*2]-lon,dy=region_parts[p].points[k*2+1]-lat;if(dx*dx+dy*dy<best){best=dx*dx+dy*dy;*hovered=region_parts[p].region;}}}
  }
  ImDrawList_PushClipRect(draw,min,max,true);
  for(int p=0;p<REGION_PARTS;p++){
    ImVec2 points[128];int count=region_parts[p].count<128?region_parts[p].count:128,region=region_parts[p].region;
    for(int k=0;k<count;k++)points[k]=(ImVec2){min.x+(region_parts[p].points[k*2]+180)/360*width,min.y+(REGION_NORTH-region_parts[p].points[k*2+1])/(REGION_NORTH-REGION_SOUTH)*height};
    // The filling wants its outline clockwise on the screen; one drawn the other way round (Asia and
    // Australia are) comes out as a shape around the whole of it. Those are turned.
    {float turn=0;for(int k=0;k<count;k++){ImVec2 a=points[k],b=points[(k+1)%count];turn+=a.x*b.y-b.x*a.y;}
      if(turn<0)for(int k=0;k<count/2;k++){ImVec2 swap=points[k];points[k]=points[count-1-k];points[count-1-k]=swap;}}
    bool lit=region==*hovered,chosen=region==selected;ImU32 color=region_colors[region];
    // Dim until the pointer or the choice is on it.
    ImU32 fill=lit||chosen?color:(color&0x00ffffff)|0x70000000;
    ImDrawList_AddConcavePolyFilled(draw,points,count,fill);
    ImDrawList_AddPolyline(draw,points,count,lit?0xffffffff:chosen?0xffe0e0e0:0x60000000,ImDrawFlags_Closed,lit||chosen?2:1);
  }
  ImDrawList_PopClipRect(draw);
  ImDrawList_AddRect(draw,min,max,0x40ffffff,8,0,1);
  if(over&&*hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
  return clicked?*hovered:0;
}
// The Select your Region window. Open it with igOpenPopup_Str("###region_picker",0) in the same place it is
// called from. True when a choice was made: *chosen is the region, 0 for none.
// What the picker says above the map, and whether it offers No region: a clan's picker has its own words and no
// way back (clan_region_setting).
static const char* region_picker_about="TEXT_REGION_ABOUT";static bool region_picker_required;
static bool region_picker(int current,int* chosen){
  ImGuiViewport* viewport=igGetMainViewport();bool picked=false;
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  char title[160];snprintf(title,sizeof(title),"%s###region_picker",LocalizeText("TEXT_REGION_SELECT"));
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,18}));igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,10);igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
  if(igBeginPopupModal(title,NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings)){
    const float width=fminf(760,viewport->Size.x-90);
    igPushTextWrapPos(igGetCursorPosX()+width);igTextColored((ImVec4){.65f,.7f,.75f,1},"%s",LocalizeText(region_picker_about));igPopTextWrapPos();
    int hovered=0,clicked=region_map(width,current,&hovered);
    // Under the map: the continent under the pointer, else the one chosen now.
    int named=hovered?hovered:current;char line[160];
    if(named)snprintf(line,sizeof(line),"%s %s",region_globes[named],LocalizeText(region_names[named]));else snprintf(line,sizeof(line),"%s",LocalizeText("TEXT_REGION_HOVER"));
    {ImVec2 size;igCalcTextSize(&size,line,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(width-size.x)*.5f));igTextColored(named?(ImVec4){1,1,1,1}:(ImVec4){.65f,.7f,.75f,1},"%s",line);}
    if(clicked){*chosen=clicked;picked=true;}
    float none_width=region_picker_required?0:action_width(LocalizeText("TEXT_REGION_CLEAR"))+igGetStyle()->ItemSpacing.x,cancel_width=action_width(LocalizeText("TEXT_CANCEL_19766ED6"));
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(width-none_width-cancel_width)*.5f));
    if(!region_picker_required){
      if(igButton(LocalizeLabel("TEXT_REGION_CLEAR"),(ImVec2){0,0})){*chosen=0;picked=true;}
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_REGION_CLEAR_HINT"));
      igSameLine(0,-1);}
    bool cancel=igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0});
    if(picked||cancel)igCloseCurrentPopup();
    igEndPopup();
  }
  igPopStyleVar(3);
  return picked;
}
// The line and the button that go together wherever the region is set: "Selected Region ..." (or that none
// is) and Select your Region. True when another was chosen: *chosen.
// unset: the text shown while none is chosen.
static bool region_setting(int current,int* chosen,const char* unset){
  char line[200];
  if(current>0&&current<SOCIAL_REGIONS)snprintf(line,sizeof(line),"%s %s %s",LocalizeText("TEXT_REGION_SELECTED"),region_globes[current],LocalizeText(region_names[current]));
  else snprintf(line,sizeof(line),"%s",LocalizeText(unset));
  ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,line,NULL,false,-1);float button=action_width(LocalizeText("TEXT_REGION_SELECT")),total=size.x+10+button;
  if(room.x>total)igSetCursorPosX(igGetCursorPosX()+(room.x-total)*.5f);
  igAlignTextToFramePadding();igTextColored(current?(ImVec4){.47f,.78f,1,1}:(ImVec4){.65f,.7f,.75f,1},"%s",line);igSameLine(0,10);
  if(igButton(LocalizeLabel("TEXT_REGION_SELECT"),(ImVec2){0,0}))igOpenPopup_Str("###region_picker",0);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_REGION_SELECT_HINT"));
  return region_picker(current,chosen);
}
// A clan's region on the same map: required (no No region), with words about clans.
static bool clan_region_setting(int current,int* chosen){
  region_picker_about="TEXT_CLAN_REGION_ABOUT";region_picker_required=true;
  bool picked=region_setting(current,chosen,"TEXT_CLAN_REGION_REQUIRED");
  region_picker_about="TEXT_REGION_ABOUT";region_picker_required=false;
  return picked;
}
int ui_social_self_region(void){const social_snapshot* d=social_service_get(&service);return d->available?region_of_self(d):0;}
const char* ui_social_region_label(int region){
  static char labels[SOCIAL_REGIONS][96];if(region<=0||region>=SOCIAL_REGIONS)return "";
  snprintf(labels[region],sizeof(labels[region]),"%s %s",region_globes[region],LocalizeText(region_names[region]));return labels[region];
}
// Chosen while the account is being created; sent once the account exists.
static int account_region;

// A ticket staff have summoned this player into and are still waiting in: until the player answers
// there, nothing else of the social windows is theirs to use.
static const social_report* pending_summon(const social_snapshot* d){
  if(!d->available||!d->self_id)return NULL;
  for(size_t i=0;i<d->report_count;i++)if(d->reports[i].summoned==d->self_id&&!d->reports[i].summon_answered&&!d->reports[i].closed)return &d->reports[i];
  return NULL;
}
