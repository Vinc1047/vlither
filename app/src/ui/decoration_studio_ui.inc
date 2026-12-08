/*
 * File:   app/src/ui/decoration_studio_ui.inc
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-01]
 *
 * Notes:
 *  - Fullscreen developer editor opened from Community administration.
 *  - Creator mode (ds_creator, SVIP 3, VIP_LEVELS.md): the same editor on the player's own decorations and up to 3
 *    packs, through action 256 (backend creator_decorations.go). No art uploads, no prices but a pack's 0 to 100
 *    Scales, and a pack's sharing (only me, friends, everyone).
 *  - The client and website use the same catalog and design format.
 */
// Four tabs:
//   Items: every decoration (listed or not) with its live preview, a search, kind and status filters, and Edit,
//          Duplicate, List/Unlist and Delete (the server keeps decorations someone owns: they can only be unlisted).
//   Editor: basics, glow / wash / name colours, up to 8 artwork layers and 8 particle emitters with every setting,
//           particle presets, and a live preview drawn by decoration_fx.inc with the draft.
//   Packs: whole profile sets (one decoration per kind) sold together.
//   Art library: artwork imported from a file, edited here (crop, turn, flip, hue, saturation, brightness, contrast,
//           colour over, invert, background removal, fades) and uploaded baked as a PNG (action 242).
// Saves go through dev command 128: value 90 a decoration, 91 a pack, 92 a delete, 93 an artwork delete (backend
// decoration_studio.go). The whole page is a new parent feature: one New bubble (DECORATION_STUDIO) on its entry.
#define DECORATION_STUDIO_KEY "DECORATION_STUDIO"
// The Packless filter came later (2026-12-01): its own New bubble on the status filter, child of DECORATION_STUDIO.
#define DECORATION_PACKLESS_KEY "DECORATION_PACKLESS"
#define DS(text) LocalizeLegacyText(text)
static const char* const ds_shapes[]={"Dot","Star","Spark","Ring","Heart","Square","Artwork","Diamond","Snowflake"};
static const char* const ds_emits[]={"Edge / ring","Whole area","Centre","Top edge","Bottom edge","Left and right","Orbit the edge"};
static const char* const ds_anims[]={"None","Spin","Pulse","Float","Flicker","Sway","Orbit"};
static const char* const ds_requirements[]={"Everyone","Verified","VIP","Permanent VIP"};
// Who may wear it (backend clan_decorations.go Decoration.Target).
static const char* const ds_targets[]={"Players and clans","Players only","Clans only"};
static const char* const ds_fades[]={"None","Round (vignette)","To the top","To the bottom","To the left","To the right","All edges","Ring (hollow middle)"};
typedef struct ds_preset{const char* name;dfx_particle p;}ds_preset;
// The website's presets (decoration-studio.mjs particlePresets), the same numbers.
static const ds_preset ds_presets[]={
  {"Embers",{.shape=0,.emit=4,.rate=14,.life=1.6f,.life_var=.4f,.speed=30,.speed_var=.5f,.dir=-90,.spread=40,.gravity=-8,.size=2.4f,.size_end=.4f,.color=0xffa040+1,.color_end=0xff3010+1,.alpha=1,.alpha_end=0,.fade_in=.1f,.wobble=6,.blend=1,.max=40}},
  {"Sparkles",{.shape=1,.emit=0,.rate=8,.life=1.1f,.life_var=.3f,.speed=6,.dir=0,.spread=360,.size=3.5f,.size_end=0,.color=0xffffff+1,.color_end=0xffe27a+1,.alpha=1,.alpha_end=0,.fade_in=.3f,.spin=90,.blend=1,.max=20}},
  {"Snow",{.shape=8,.emit=3,.rate=6,.life=4,.life_var=.3f,.speed=12,.speed_var=.4f,.dir=90,.spread=20,.size=2.6f,.size_end=2,.size_var=.5f,.color=0xe8f6ff+1,.color_end=0xbfe4ff+1,.alpha=.95f,.alpha_end=0,.fade_in=.1f,.spin=40,.wobble=8,.max=40}},
  {"Hearts",{.shape=4,.emit=4,.rate=3,.life=2.4f,.life_var=.3f,.speed=22,.dir=-90,.spread=30,.size=3.5f,.size_end=2,.color=0xff6fa8+1,.color_end=0xff2d6f+1,.alpha=1,.alpha_end=0,.fade_in=.15f,.wobble=10,.max=12}},
  {"Bubbles",{.shape=3,.emit=4,.rate=5,.life=3,.life_var=.4f,.speed=18,.speed_var=.5f,.dir=-90,.spread=25,.size=2,.size_end=4,.size_var=.5f,.color=0x9fe8ff+1,.color_end=0x9fe8ff+1,.alpha=.8f,.alpha_end=0,.wobble=7,.max=20}},
  {"Orbiting stars",{.shape=1,.emit=6,.rate=4,.life=3,.speed=40,.size=3,.size_end=3,.color=0xfff4a0+1,.color_end=0xffb347+1,.alpha=1,.alpha_end=1,.fade_in=.2f,.spin=120,.blend=1,.max=8}},
  {"Confetti",{.shape=5,.emit=3,.rate=16,.life=2.2f,.life_var=.3f,.speed=20,.speed_var=.6f,.dir=90,.spread=60,.gravity=20,.size=2,.size_end=2,.size_var=.4f,.color=0xff5f6d+1,.color_end=0x5fd3ff+1,.alpha=1,.alpha_end=.2f,.spin=360,.wobble=6,.max=40}},
  {"Rising smoke",{.shape=0,.emit=2,.rate=7,.life=3,.life_var=.3f,.speed=16,.dir=-90,.spread=30,.drag=.4f,.size=5,.size_end=14,.color=0x9aa3b5+1,.color_end=0x3a3f4a+1,.alpha=.35f,.alpha_end=0,.fade_in=.2f,.wobble=10,.max=24}},
  {"Burst ring",{.shape=2,.emit=0,.rate=20,.life=.7f,.speed=30,.outward=true,.spread=10,.drag=1.5f,.size=2.5f,.size_end=.5f,.color=0x7ff3ff+1,.color_end=0x3a6bff+1,.alpha=1,.alpha_end=0,.blend=1,.max=30}},
  {"Storm crackle",{.shape=0,.emit=0,.rate=6,.life=1.2f,.life_var=.3f,.speed=2,.spread=360,.size=1.5f,.size_end=1.5f,.color=0xbfd9ff+1,.color_end=0xbfd9ff+1,.alpha=.8f,.alpha_end=0,.max=10,
    .has_chain=true,.chain={.target=-1,.distance=70,.links=4,.chance=.7f,.rate=6,.hold=.5f,.width=1.2f,.glow=8,.color=0xffffff+1,.glow_color=0x7fa8ff+1,.jag=.6f,.segments=7,.branch=.3f}}},
  {"Fireflies",{.shape=0,.emit=1,.rate=4,.life=3.5f,.life_var=.4f,.speed=6,.spread=360,.size=1.8f,.size_end=1.8f,.color=0xd8ff70+1,.color_end=0x8dff4a+1,.alpha=1,.alpha_end=0,.fade_in=.4f,.wobble=12,.blend=1,.max=16}},
};
static const dfx_chain ds_blank_chain={.target=-1,.distance=70,.links=3,.chance=.6f,.rate=5,.hold=.4f,.width=1.2f,.glow=8,.color=0xffffff+1,.glow_color=0x7fa8ff+1,.jag=.55f,.segments=7,.branch=.25f};
static const dfx_particle ds_blank_particle={.shape=0,.emit=0,.rate=10,.life=1.5f,.speed=20,.dir=-90,.spread=360,.size=3,.size_end=0,.color=0xffffff+1,.color_end=0xffffff+1,.alpha=1,.alpha_end=0,.max=30};

static struct{
  int tab,tab_request,filter_kind,filter_status;char search[64];bool dirty;dfx_item draft;
  int editor_section,editor_section_request,draft_action;
  dfx_item next_draft;
  int pending;
  uint64_t feedback;
  bool pack_open;dfx_pack pack;int confirm_delete;char confirm_art[17];
  // The artwork editor: the picture as imported (fitted into 1024 px) and the edits; out is what will be uploaded.
  uint32_t* src;int sw,sh;char art_name[41];int crop[4],turns,hue,saturation,brightness,contrast,tint,tolerance,fade,softness,size;
  float tint_amount;bool flip_x,flip_y,invert,remove_bg,art_dirty;uint32_t* out;int ow,oh;
  // The preview background is shared by the large and small samples.
  int background;
}ds={.filter_kind=0,.size=256};

static bool ds_available,ds_open,ds_creator;
#define DS_CREATOR_ITEMS 12
#define DS_CREATOR_PACKS 3
static unsigned ds_self(void){const social_snapshot* d=social_service_get(&service);return d?d->self_id:0;}
static bool ds_mine(unsigned creator){return !ds_creator||creator==ds_self();}
static int ds_own_count(bool packs){int n=0;if(packs){for(int i=0;i<dfx_cat.pack_count;i++)n+=dfx_cat.packs[i].creator&&dfx_cat.packs[i].creator==ds_self();}else for(int i=0;i<dfx_cat.item_count;i++)n+=dfx_cat.items[i].creator&&dfx_cat.items[i].creator==ds_self();return n;}
enum { DS_ITEMS, DS_EDITOR, DS_PACKS, DS_ART };
enum { DS_NEW_DRAFT=1, DS_EDIT_DRAFT, DS_DUPLICATE_DRAFT, DS_DISCARD_DRAFT };
enum { DS_CATALOG_CHANGE=1, DS_SAVE_DRAFT, DS_SAVE_PACK, DS_UPLOAD_ART };
static void ds_draft_new(void){memset(&ds.draft,0,sizeof(ds.draft));ds.draft.category=1;ds.draft.template_id=1;ds.draft.currency=4;ds.draft.price=30;ds.draft.available=true;ds.draft.design.base=true;ds.dirty=false;}
static void ds_art_clear(void){free(ds.src);free(ds.out);ds.src=ds.out=NULL;}
static void ds_reset(void){
  ds_open=false;
  ds_art_clear();
  memset(&ds,0,sizeof(ds));ds.size=256;
}
static bool ds_send(social_command command,int pending){
  if(!ds_available||ds.pending)return false;
  if(!run(command))return false;
  ds.feedback=service.decoration_feedback_revision;
  ds.pending=pending;
  return true;
}
static void ds_check_save(void){
  if(!ds.pending||ds.feedback==service.decoration_feedback_revision)return;
  int pending=ds.pending;ds.pending=0;
  if(service.decoration_feedback_error)return;
  if(pending==DS_SAVE_DRAFT){
    ds.dirty=false;
    if(!ds.draft.id){ds_draft_new();ds.tab_request=DS_ITEMS+1;}
  }
  if(pending==DS_SAVE_PACK)ds.pack_open=false;
  if(pending==DS_UPLOAD_ART)ds_art_clear();
}
static void ds_edit(const dfx_item* x, bool duplicate){
  ds.draft=*x;
  if(!x->has_design){memset(&ds.draft.design,0,sizeof(ds.draft.design));ds.draft.design.base=true;}
  if(duplicate){
    ds.draft.id=0;
    snprintf(ds.draft.name,sizeof(ds.draft.name),"%.34s %s",x->name,DS("copy"));
  }
  ds.dirty=duplicate;
  ds.tab_request=DS_EDITOR+1;
  ds.editor_section_request=1;
}
static void ds_change_draft(int action,const dfx_item* x){
  if(x&&(action==DS_EDIT_DRAFT)&&x->id==ds.draft.id){ds.tab_request=DS_EDITOR+1;return;}
  if(ds.dirty){
    ds.draft_action=action;
    if(x)ds.next_draft=*x;
    return;
  }
  if(x)ds_edit(x,action==DS_DUPLICATE_DRAFT);
  else {ds_draft_new();ds.tab_request=DS_EDITOR+1;ds.editor_section_request=1;}
}
static bool ds_design_used(const dfx_design* d){return d->layer_count||d->particle_count||d->glow_size>0||d->bg_alpha>0||d->text||d->text_glow||!d->base;}

static bool ds_panel(const char* id,ImVec2 size,ImGuiWindowFlags flags){
  return ui_social_begin_child(id,size,ImGuiChildFlags_Borders,flags);
}

static void ds_heading(const char* title){
  ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
  if(bold)igPushFont(bold,bold->LegacySize*1.2f);
  igAlignTextToFramePadding();
  igTextUnformatted(title,NULL);
  if(bold)igPopFont();
}

static void ds_same_line(const char* label){
  ImVec2 room,at,end;
  igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);igGetItemRectMax(&end);
  if(at.x+room.x-end.x>=action_width(label)+igGetStyle()->ItemSpacing.x)igSameLine(0,-1);
}

// ---- Colours: rgb plus one (0 none) through a colour button and a None box.
static bool ds_color(const char* label,int* value,bool allow_none){
  float rgb[3]={1,1,1};if(*value>0){unsigned v=(unsigned)*value-1;rgb[0]=(v>>16&255)/255.f;rgb[1]=(v>>8&255)/255.f;rgb[2]=(v&255)/255.f;}
  igPushID_Str(label);bool changed=false;
  if(allow_none){bool on=*value>0;if(igCheckbox("##on",&on)){*value=on?0xffffff+1:0;changed=true;}igSameLine(0,4);}
  igBeginDisabled(allow_none&&*value==0);
  if(igColorEdit3(label,rgb,ImGuiColorEditFlags_NoInputs)){*value=(((int)(rgb[0]*255+.5f))<<16|((int)(rgb[1]*255+.5f))<<8|(int)(rgb[2]*255+.5f))+1;changed=true;}
  igEndDisabled();igPopID();return changed;
}
static bool ds_slider(const char* label,float* v,float lo,float hi,const char* fmt){return igSliderFloat(DS(label),v,lo,hi,fmt,0);}
static bool ds_combo(const char* label,int* v,const char* const* names,int count){
  bool changed=false;if(*v<0||*v>=count)*v=0;
  if(igBeginCombo(DS(label),DS(names[*v]),0)){for(int i=0;i<count;i++)if(igSelectable_Bool(DS(names[i]),*v==i,0,(ImVec2){0,0})){*v=i;changed=true;}igEndCombo();}
  return changed;
}
// An artwork picker: the library's names, with the chosen one's picture beside.
static bool ds_art_pick(const char* label,char hash[17]){
  bool changed=false;const char* shown=DS("Choose artwork");
  for(int i=0;i<dfx_cat.art_count;i++)if(!strcmp(dfx_cat.art[i].hash,hash))shown=dfx_cat.art[i].name;
  if(igBeginCombo(DS(label),shown,0)){
    for(int i=0;i<dfx_cat.art_count;i++){igPushID_Int(i);ImVec2 at;igGetCursorScreenPos(&at);
      if(igSelectable_Bool("##art",!strcmp(dfx_cat.art[i].hash,hash),0,(ImVec2){0,28})){snprintf(hash,17,"%s",dfx_cat.art[i].hash);changed=true;}
      dfx_picture* pic=igIsItemVisible()?dfx_art_get(dfx_cat.art[i].hash):NULL;if(pic)picture_atlas_draw(igGetWindowDrawList(),pic->pixels,pic->w,pic->h,(ImVec2){at.x+2,at.y+2},(ImVec2){at.x+26,at.y+26},0);
      ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){at.x+34,at.y+6},igGetColorU32_Col(ImGuiCol_Text,1),dfx_cat.art[i].name,NULL);igPopID();}
    if(!dfx_cat.art_count)igTextDisabled("%s",DS("The art library is empty"));
    igEndCombo();}
  return changed;
}

// ---- JSON for the server: one decoration, one pack.
static char* ds_design_json(const dfx_design* d){
  char* layers=calloc(1,1);if(!layers)return NULL;
  for(int i=0;i<d->layer_count;i++){const dfx_layer* l=&d->layers[i];if(!l->art[0])continue;
    char* next=mg_mprintf("%s%s{\"art\":%m,\"x\":%g,\"y\":%g,\"scale\":%g,\"rot\":%g,\"opacity\":%g,\"tint\":%d,\"blend\":%d,\"anim\":%d,\"speed\":%g,\"amount\":%g,\"behind\":%s}",
      layers,layers[0]?",":"",MG_ESC(l->art),(double)l->x,(double)l->y,(double)l->scale,(double)l->rot,(double)l->opacity,l->tint,l->blend,l->anim,(double)l->speed,(double)l->amount,l->behind?"true":"false");free(layers);layers=next;}
  char* parts=calloc(1,1);if(!parts){free(layers);return NULL;}
  for(int i=0;i<d->particle_count;i++){const dfx_particle* p=&d->particles[i];if(p->shape==6&&!p->art[0])continue;
    const dfx_chain* c=&p->chain;char* chain=p->has_chain?mg_mprintf(",\"chain\":{\"target\":%d,\"distance\":%g,\"links\":%d,\"chance\":%g,\"rate\":%g,\"hold\":%g,\"width\":%g,\"glow\":%g,\"color\":%d,\"glowColor\":%d,\"jag\":%g,\"segments\":%d,\"branch\":%g}",
      c->target,(double)c->distance,c->links,(double)c->chance,(double)c->rate,(double)c->hold,(double)c->width,(double)c->glow,c->color,c->glow_color,(double)c->jag,c->segments,(double)c->branch):NULL;
    char* next=mg_mprintf("%s%s{\"shape\":%d,\"art\":%m,\"emit\":%d,\"rate\":%g,\"life\":%g,\"lifeVar\":%g,\"speed\":%g,\"speedVar\":%g,\"dir\":%g,\"spread\":%g,\"gravity\":%g,\"drag\":%g,\"size\":%g,\"sizeEnd\":%g,\"sizeVar\":%g,\"color\":%d,\"colorEnd\":%d,\"alpha\":%g,\"alphaEnd\":%g,\"fadeIn\":%g,\"spin\":%g,\"wobble\":%g,\"blend\":%d,\"max\":%d,\"outward\":%s,\"behind\":%s%s}",
      parts,parts[0]?",":"",p->shape,MG_ESC(p->shape==6?p->art:""),p->emit,(double)p->rate,(double)p->life,(double)p->life_var,(double)p->speed,(double)p->speed_var,(double)p->dir,(double)p->spread,(double)p->gravity,(double)p->drag,
      (double)p->size,(double)p->size_end,(double)p->size_var,p->color,p->color_end,(double)p->alpha,(double)p->alpha_end,(double)p->fade_in,(double)p->spin,(double)p->wobble,p->blend,p->max,p->outward?"true":"false",p->behind?"true":"false",chain?chain:"");free(chain);free(parts);parts=next;}
  char* out=mg_mprintf("{\"base\":%s,\"glow\":%d,\"glowSize\":%g,\"glowPulse\":%g,\"background\":%d,\"background2\":%d,\"bgAlpha\":%g,\"text\":%d,\"text2\":%d,\"textGlow\":%d,\"layers\":[%s],\"particles\":[%s]}",
    d->base?"true":"false",d->glow,(double)d->glow_size,(double)d->glow_pulse,d->background,d->background2,(double)d->bg_alpha,d->text,d->text2,d->text_glow,layers,parts);
  free(layers);free(parts);return out;
}
static char* ds_item_json(const dfx_item* x,bool available){
  char* design=ds_design_used(&x->design)?ds_design_json(&x->design):NULL;
  char* out=mg_mprintf("{\"id\":%d,\"name\":%m,\"description\":%m,\"category\":%d,\"template\":%d,\"currency\":%d,\"price\":%d,\"requirement\":%d,\"target\":%d,\"available\":%s,\"palette\":[%d,%d]%s%s}",
    x->id,MG_ESC(x->name),MG_ESC(x->description),x->category,x->template_id,x->currency,x->price,x->requirement,x->target,available?"true":"false",x->palette[0],x->palette[1],design?",\"design\":":"",design?design:"");
  free(design);return out;
}
static void ds_save_item(const dfx_item* x,bool available,int pending){
  char* json=ds_item_json(x,available);
  if(json)ds_send(ds_creator?(social_command){.action=SOCIAL_DECORATION_CREATOR,.value=1,.text=json}:(social_command){.action=SOCIAL_DEV_CONFIG,.value=90,.text=json},pending);
  free(json);
}

// ---- The preview: the draft on a sample, big, and the four kinds side by side small.
static void ds_preview(const dfx_item* x,ImVec2 size){
  ImVec2 at;igGetCursorScreenPos(&at);ImVec2 end={at.x+size.x,at.y+size.y};ImDrawList* draw=igGetWindowDrawList();
  static const ImU32 backs[3]={0xff1c140c,0xffe8e2da,0xff3a3228};
  ImDrawList_AddRectFilled(draw,at,end,backs[ds.background%3],8,0);
  if(ds.background==2){ImDrawList_PushClipRect(draw,at,end,true);for(float y=at.y;y<end.y;y+=12)for(float xx=at.x+((int)((y-at.y)/12)%2)*12;xx<end.x;xx+=24)ImDrawList_AddRectFilled(draw,(ImVec2){xx,y},(ImVec2){xx+12,y+12},0xff4a4238,0,0);ImDrawList_PopClipRect(draw);}
  decoration_sample_design(draw,at,end,ds_design_used(&x->design)?&x->design:NULL,x->category,x->template_id,x->palette);
  igDummy(size);
}

static void ds_editor_preview(const dfx_item* x,ImVec2 size,bool compact){
  if(ds_panel("##ds_preview",size,0)){
    ds_heading(DS("Live preview"));
    static const char* const backs[]={"Dark","Light","Checker"};
    ImVec2 room;igGetContentRegionAvail(&room);
    if(room.x>igGetFontSize()*18)igSameLine(0,12);
    igSetNextItemWidth(fminf(room.x,igGetFontSize()*8));
    ds_combo("##ds_bg",&ds.background,backs,3);
    igGetContentRegionAvail(&room);
    float height=compact?fmaxf(36,room.y):fminf(room.x*.8f,fmaxf(90,room.y-100));
    ds_preview(x,(ImVec2){fminf(room.x,compact?height*2.6f:room.x),height});
    if(!compact){
      igSpacing();igTextDisabled("%s",DS("Small"));
      ds_preview(x,(ImVec2){120,70});
      igPushTextWrapPos(0);igTextDisabled("%s",DS("Glow (additive) blending shows as a brighter normal blend here."));igPopTextWrapPos();
    }
  }
  igEndChild();
}

// ---- Items tab.
static bool ds_in_pack(int id){for(int k=0;k<dfx_cat.pack_count;k++)for(int s=0;s<4;s++)if(dfx_cat.packs[k].items[s]==id)return true;return false;}
static void ds_items_tab(void){
  ImVec2 room;igGetContentRegionAvail(&room);
  igSetNextItemWidth(fminf(280,room.x));igInputTextWithHint("##ds_search",DS("Search decorations"),ds.search,sizeof(ds.search),0,NULL,NULL);
  static const char* const kinds[]={"All kinds","Avatar effects","Profile card effects","Display name fonts","Profile effects"};
  static const char* const statuses[]={"Any status","In the shop","Unlisted","Custom designs","Packless"};
  bool packless_new=!ui_settings_seen(DECORATION_PACKLESS_KEY);
  float badge_space=packless_new?ui_settings_new_bubble_width()+igGetStyle()->ItemSpacing.x:0;
  float kind_width=fminf(220,room.x),status_width=fmaxf(1,fminf(180,room.x-badge_space));
  if(room.x>=280+kind_width+igGetStyle()->ItemSpacing.x)igSameLine(0,-1);
  igSetNextItemWidth(kind_width);ds_combo("##ds_kind",&ds.filter_kind,kinds,5);
  ImVec2 next,end;igGetCursorScreenPos(&next);igGetItemRectMax(&end);
  if(next.x+room.x-end.x>=status_width+badge_space+igGetStyle()->ItemSpacing.x)igSameLine(0,-1);
  igSetNextItemWidth(status_width);ds_combo("##ds_status",&ds.filter_status,statuses,5);
  if(ds.filter_status==4)ui_settings_mark_seen(DECORATION_PACKLESS_KEY);
  else if(packless_new){
    igSameLine(0,-1);
    ImVec2 at;igGetCursorScreenPos(&at);
    float badge=ui_settings_new_bubble_for(at.x,at.y,igGetFrameHeight(),DECORATION_PACKLESS_KEY);
    igDummy((ImVec2){badge,igGetFrameHeight()});
  }
  ds_same_line(DS("+ New decoration"));
  igBeginDisabled(ds_creator&&ds_own_count(false)>=DS_CREATOR_ITEMS);
  if(colored_action(DS("+ New decoration"),true))ds_change_draft(DS_NEW_DRAFT,NULL);
  igEndDisabled();
  igSpacing();
  ds_panel("##ds_items_list",(ImVec2){0,0},0);
  if(!dfx_cat.loaded){igTextDisabled("%s",DS("Loading the catalog..."));igEndChild();return;}
  igGetContentRegionAvail(&room);
  bool columns=room.x>=igGetFontSize()*50&&igBeginTable("##ds_item_grid",2,ImGuiTableFlags_SizingStretchSame|ImGuiTableFlags_NoPadOuterX,(ImVec2){0,0},0);
  int shown=0;
  for(int i=dfx_cat.item_count-1;i>=0;i--){const dfx_item* x=&dfx_cat.items[i];
    if(!ds_mine(x->creator))continue;
    if(ds.filter_kind&&x->category!=ds.filter_kind)continue;
    if(ds.filter_status==1&&!x->available)continue;if(ds.filter_status==2&&x->available)continue;if(ds.filter_status==3&&!x->has_design)continue;
    if(ds.filter_status==4&&ds_in_pack(x->id))continue;
    if(ds.search[0]&&!contains_case_insensitive(x->name,ds.search))continue;
    if(columns)igTableNextColumn();
    shown++;igPushID_Int(x->id);rewards_card_begin("ds_item");
    ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){120,70});if(igIsItemVisible())decoration_sample(igGetWindowDrawList(),at,(ImVec2){at.x+120,at.y+70},x->id,x->category,x->template_id,x->palette);
    igSameLine(0,10);igBeginGroup();igPushTextWrapPos(0);igTextUnformatted(x->name,NULL);igPopTextWrapPos();
    igTextDisabled("%s%s%s",decoration_category(x->category),x->has_design?" · ":"",x->has_design?DS("Custom"):"");
    if(x->price)igTextDisabled("%d %s%s%s",x->price,gift_item_name(x->currency),x->requirement?" · ":"",x->requirement?DS(ds_requirements[x->requirement]):"");else igTextDisabled("%s",DS("Free"));
    if(x->target>0&&x->target<3)igTextColored((ImVec4){.55f,.8f,1,1},"%s",DS(ds_targets[x->target]));
    if(!x->available)igTextColored((ImVec4){1,.55f,.55f,1},"%s",DS("Unlisted"));
    for(int k=0;k<dfx_cat.pack_count;k++)for(int s=0;s<4;s++)if(dfx_cat.packs[k].items[s]==x->id)igTextDisabled("%s %s",DS("Pack:"),dfx_cat.packs[k].name);
    igEndGroup();
    if(igButton(DS("Edit"),(ImVec2){0,0}))ds_change_draft(DS_EDIT_DRAFT,x);
    ds_same_line(DS("Duplicate"));
    if(igButton(DS("Duplicate"),(ImVec2){0,0}))ds_change_draft(DS_DUPLICATE_DRAFT,x);
    igBeginDisabled(!ds_available);
    if(!ds_creator){ds_same_line(DS(x->available?"Unlist":"List"));
      if(igButton(DS(x->available?"Unlist":"List"),(ImVec2){0,0}))ds_save_item(x,!x->available,DS_CATALOG_CHANGE);}
    ds_same_line(DS("Delete"));
    if(colored_action(DS("Delete"),false))ds.confirm_delete=x->id;
    igEndDisabled();
    rewards_card_end();igPopID();}
  if(columns)igEndTable();
  if(!shown)igTextDisabled("%s",DS("No decorations match"));
  igEndChild();
}

// ---- Editor tab.
static void ds_layer_controls(dfx_design* d,int i){
  dfx_layer* l=&d->layers[i];bool c=false;
  c|=ds_art_pick("Artwork",l->art);
  c|=ds_slider("Left / right",&l->x,-2,2,"%.2f");c|=ds_slider("Up / down",&l->y,-2,2,"%.2f");
  c|=ds_slider("Size",&l->scale,.02f,6,"%.2f");c|=ds_slider("Turn",&l->rot,-360,360,"%.0f°");c|=ds_slider("Opacity",&l->opacity,0,1,"%.2f");
  c|=ds_color(DS("Tint"),&l->tint,true);
  {static const char* const blends[]={"Normal","Glow (additive)"};c|=ds_combo("Blend",&l->blend,blends,2);}
  c|=igCheckbox(DS("Behind the content"),&l->behind);
  c|=ds_combo("Animation",&l->anim,ds_anims,7);
  if(l->anim){c|=ds_slider("Speed",&l->speed,0,10,"%.2f");c|=ds_slider("Strength",&l->amount,0,2,"%.2f");}
  if(c)ds.dirty=true;
}
static void ds_particle_controls(dfx_design* d,int i){
  dfx_particle* p=&d->particles[i];bool c=false;
  igSeparatorText(DS("Shape and start"));
  c|=ds_combo("Shape",&p->shape,ds_shapes,9);if(p->shape==6)c|=ds_art_pick("Particle artwork",p->art);
  c|=ds_combo("Starts from",&p->emit,ds_emits,7);
  {static const char* const blends[]={"Normal","Glow (additive)"};c|=ds_combo("Blend",&p->blend,blends,2);}
  c|=igCheckbox(DS("Behind the content"),&p->behind);igSameLine(0,12);c|=igCheckbox(DS("Fly away from the middle"),&p->outward);
  igSeparatorText(DS("Amount and life"));
  c|=ds_slider("Per second",&p->rate,0,120,"%.1f");{float m=(float)p->max;if(ds_slider("At most at once",&m,1,200,"%.0f")){p->max=(int)m;c=true;}}
  c|=ds_slider("Life (s)",&p->life,.1f,12,"%.2f");c|=ds_slider("Life variation",&p->life_var,0,1,"%.2f");
  igSeparatorText(DS("Movement"));
  c|=ds_slider("Speed",&p->speed,0,400,"%.0f");c|=ds_slider("Speed variation",&p->speed_var,0,1,"%.2f");
  igBeginDisabled(p->outward);c|=ds_slider("Direction (°)",&p->dir,-360,360,"%.0f");igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",DS("0 right, 90 down, -90 up"));
  c|=ds_slider("Spread (°)",&p->spread,0,360,"%.0f");c|=ds_slider("Gravity",&p->gravity,-400,400,"%.0f");
  c|=ds_slider("Drag",&p->drag,0,5,"%.2f");c|=ds_slider("Wobble",&p->wobble,0,60,"%.0f");c|=ds_slider("Spin (°/s)",&p->spin,-1440,1440,"%.0f");
  igSeparatorText(DS("Size, colour and fade"));
  c|=ds_slider("Start size",&p->size,.2f,80,"%.1f");c|=ds_slider("End size",&p->size_end,0,80,"%.1f");c|=ds_slider("Size variation",&p->size_var,0,1,"%.2f");
  c|=ds_color(DS(p->shape==6?"Start tint":"Start colour"),&p->color,p->shape==6);igSameLine(0,16);c|=ds_color(DS(p->shape==6?"End tint":"End colour"),&p->color_end,p->shape==6);
  c|=ds_slider("Start opacity",&p->alpha,0,1,"%.2f");c|=ds_slider("End opacity",&p->alpha_end,0,1,"%.2f");c|=ds_slider("Fade in",&p->fade_in,0,.9f,"%.2f");
  // Chain lightning: bolts from these particles to the nearest particles of this or another emitter.
  igSeparatorText(DS("Chain lightning"));
  if(!p->has_chain){if(igButton(DS("+ Add chain lightning"),(ImVec2){0,0})){p->has_chain=true;p->chain=ds_blank_chain;c=true;}
    igPushTextWrapPos(0);igTextDisabled("%s",DS("Bolts jump from these particles to the nearest particles of this or another emitter. Set the particles' opacity to 0 to show only the bolts."));igPopTextWrapPos();}
  else{dfx_chain* ch=&p->chain;
    if(igSmallButton(DS("Remove chain lightning"))){p->has_chain=false;c=true;}
    char current[48];if(ch->target<0||ch->target>=d->particle_count||ch->target==i)snprintf(current,sizeof(current),"%s",DS("Its own particles"));else snprintf(current,sizeof(current),"%s %d",DS("Emitter"),ch->target+1);
    if(igBeginCombo(DS("Strikes to"),current,0)){if(igSelectable_Bool(DS("Its own particles"),ch->target<0,0,(ImVec2){0,0})){ch->target=-1;c=true;}
      for(int j=0;j<d->particle_count;j++){if(j==i)continue;char label[48];snprintf(label,sizeof(label),"%s %d",DS("Emitter"),j+1);if(igSelectable_Bool(label,ch->target==j,0,(ImVec2){0,0})){ch->target=j;c=true;}}igEndCombo();}
    c|=ds_slider("Reach",&ch->distance,1,300,"%.0f");if(igIsItemHovered(0))igSetTooltip("%s",DS("50 is half the decoration's short side"));
    {float links=(float)ch->links;if(ds_slider("Bolts at once",&links,1,40,"%.0f")){ch->links=(int)links;c=true;}}
    c|=ds_slider("Strikes per second",&ch->rate,.2f,30,"%.1f");c|=ds_slider("Chance per particle",&ch->chance,0,1,"%.2f");c|=ds_slider("Flash length",&ch->hold,.05f,1,"%.2f");
    c|=ds_slider("Bolt width",&ch->width,.2f,12,"%.1f");c|=ds_slider("Glow",&ch->glow,0,40,"%.1f");c|=ds_slider("Jaggedness",&ch->jag,0,1,"%.2f");
    {float seg=(float)ch->segments;if(ds_slider("Segments",&seg,2,16,"%.0f")){ch->segments=(int)seg;c=true;}}
    c|=ds_slider("Branches",&ch->branch,0,1,"%.2f");
    c|=ds_color(DS("Bolt colour"),&ch->color,false);igSameLine(0,16);c|=ds_color(DS("Glow colour"),&ch->glow_color,false);}
  if(c)ds.dirty=true;
}
// Up, down, copy and remove for entry i of a list of count (layers or emitters); returns what was done.
enum{DS_NONE,DS_UP,DS_DOWN,DS_COPY,DS_REMOVE};
static int ds_entry_tools(int i,int count,int limit){
  int r=DS_NONE;igBeginDisabled(i==0);if(igSmallButton("↑"))r=DS_UP;igEndDisabled();
  if(igIsItemHovered(0))igSetTooltip("%s",DS("Move up"));igSameLine(0,4);
  igBeginDisabled(i==count-1);if(igSmallButton("↓"))r=DS_DOWN;igEndDisabled();
  if(igIsItemHovered(0))igSetTooltip("%s",DS("Move down"));igSameLine(0,4);
  igBeginDisabled(count>=limit);if(igSmallButton(DS("Copy")))r=DS_COPY;igEndDisabled();igSameLine(0,4);
  if(igSmallButton(DS("Remove")))r=DS_REMOVE;return r;
}
#define DS_APPLY(list,count,limit,i,op) do{ \
  if((op)==DS_UP){__typeof__(list[0]) t=list[i];list[i]=list[i-1];list[i-1]=t;} \
  else if((op)==DS_DOWN){__typeof__(list[0]) t=list[i];list[i]=list[i+1];list[i+1]=t;} \
  else if((op)==DS_COPY&&(count)<(limit)){memmove(&list[i+1],&list[i],sizeof(list[0])*(size_t)((count)-i));(count)++;} \
  else if((op)==DS_REMOVE){memmove(&list[i],&list[i+1],sizeof(list[0])*(size_t)((count)-i-1));(count)--;} \
  if(op)ds.dirty=true;}while(0)
static void ds_editor_tab(void){
  dfx_item* x=&ds.draft;dfx_design* d=&x->design;
  ds_heading(x->id&&x->name[0]?x->name:DS("New decoration"));
  if(ds.dirty){ds_same_line(DS("Unsaved changes"));igTextColored((ImVec4){1,.8f,.35f,1},"%s",DS("Unsaved changes"));}
  igBeginDisabled(!ds.dirty);
  if(igButton(DS("Discard"),(ImVec2){0,0}))ds_change_draft(DS_DISCARD_DRAFT,NULL);
  igEndDisabled();
  const char* save=DS(x->id?"Save changes":"Create decoration");
  ds_same_line(save);
  igBeginDisabled(!x->name[0]||(!x->template_id&&!ds_design_used(d))||!ds_available||(x->id&&!ds.dirty));
  if(colored_action(save,true))ds_save_item(x,x->available,DS_SAVE_DRAFT);
  igEndDisabled();
  if(!x->name[0]&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",DS("Give the decoration a name"));
  int request=ds.editor_section_request;ds.editor_section_request=0;
  if(igBeginTabBar("##ds_editor_sections",ImGuiTabBarFlags_FittingPolicyScroll)){
    static const char* const sections[]={"Basics","Colours","Artwork layers","Particles"};
    for(int i=0;i<4;i++){
      char label[96];
      if(i>=2)snprintf(label,sizeof(label),"%s (%d/%d)###ds_section%d",DS(sections[i]),i==2?d->layer_count:d->particle_count,i==2?DFX_LAYERS:DFX_PARTICLES,i);
      else snprintf(label,sizeof(label),"%s###ds_section%d",DS(sections[i]),i);
      if(igBeginTabItem(label,NULL,request==i+1?ImGuiTabItemFlags_SetSelected:0)){ds.editor_section=i;igEndTabItem();}
    }
    igEndTabBar();
  }
  ImVec2 room;igGetContentRegionAvail(&room);
  float side=fminf(440,room.x*.38f),gap=igGetStyle()->ItemSpacing.x;
  bool narrow=room.x<igGetFontSize()*34;
  if(narrow)ds_editor_preview(x,(ImVec2){0,fminf(190,room.y*.45f)},true);
  char controls[40];snprintf(controls,sizeof(controls),"##ds_controls_%d",ds.editor_section);
  ds_panel(controls,(ImVec2){narrow?0:room.x-side-gap,0},0);
  ImVec2 form;igGetContentRegionAvail(&form);igPushItemWidth(fminf(440,form.x*.52f));
  bool c=false;
  if(ds.editor_section==0){
    c|=igInputText(DS("Name"),x->name,41,0,NULL,NULL);c|=igInputText(DS("Description"),x->description,201,0,NULL,NULL);
    static const char* const kinds[]={"Avatar effects","Profile card effects","Display name fonts","Profile effects"};
    int kind=x->category-1;igBeginDisabled(x->id!=0);if(ds_combo("Category",&kind,kinds,4)){x->category=kind+1;c=true;}igEndDisabled();
    {static const char* const fonts[]={"None (custom only)","Georgia","Courier New","Trebuchet MS","Segoe Script","Consolas","Palatino Italic","Verdana","Impact","Lucida Console","Cambria"};
     static const char* const plain[]={"None (custom only)","Template 1","Template 2","Template 3","Template 4","Template 5","Template 6","Template 7","Template 8","Template 9","Template 10"};
     c|=ds_combo("Template",&x->template_id,x->category==3?fonts:plain,11);}
    // A player's own decorations are not sold one by one: only their packs are shared (creator_decorations.go).
    if(!ds_creator){
    {static const char* const money[]={"Scales","Clan points"};int m=x->currency==5;if(ds_combo("Currency",&m,money,2)){x->currency=m?5:4;c=true;}}
    if(igInputInt(DS("Price"),&x->price,5,50,0)){x->price=x->price<0?0:x->price>100000?100000:x->price;c=true;}
    c|=ds_combo("Account requirement",&x->requirement,ds_requirements,4);
    c|=ds_combo("Who can wear it",&x->target,ds_targets,3);
    c|=igCheckbox(DS("Available in the shop"),&x->available);}
    if(x->category!=3){c|=ds_color(DS("Template primary colour"),&x->palette[0],true);c|=ds_color(DS("Template accent colour"),&x->palette[1],true);}
  }
  if(ds.editor_section==1){
    c|=igCheckbox(DS("Draw the template under the design"),&d->base);
    c|=ds_color(DS("Glow colour"),&d->glow,true);c|=ds_slider("Glow size",&d->glow_size,0,60,"%.0f");c|=ds_slider("Glow pulse",&d->glow_pulse,0,1,"%.2f");
    if(x->category==2||x->category==4){c|=ds_color(DS("Wash colour"),&d->background,true);c|=ds_color(DS("Wash second colour"),&d->background2,true);c|=ds_slider("Wash opacity",&d->bg_alpha,0,1,"%.2f");}
    if(x->category==3){c|=ds_color(DS("Name colour"),&d->text,true);c|=ds_color(DS("Name glow"),&d->text_glow,true);}
  }
  if(c)ds.dirty=true;
  if(ds.editor_section==2){
    if(igButton(DS("Art library"),(ImVec2){0,0}))ds.tab_request=DS_ART+1;
    igSpacing();
    for(int i=0;i<d->layer_count;i++){igPushID_Int(i);char name[96];const char* art=DS("No artwork");for(int k=0;k<dfx_cat.art_count;k++)if(!strcmp(dfx_cat.art[k].hash,d->layers[i].art))art=dfx_cat.art[k].name;
      snprintf(name,sizeof(name),"%s %d · %s###layer",DS("Layer"),i+1,art);bool open=igTreeNodeEx_Str(name,0);int op=ds_entry_tools(i,d->layer_count,DFX_LAYERS);
      if(open){if(!op)ds_layer_controls(d,i);igTreePop();}igPopID();DS_APPLY(d->layers,d->layer_count,DFX_LAYERS,i,op);if(op)break;}
    igBeginDisabled(d->layer_count>=DFX_LAYERS);if(igButton(DS("+ Add layer"),(ImVec2){0,0})){dfx_layer* l=&d->layers[d->layer_count++];memset(l,0,sizeof(*l));l->scale=1;l->opacity=1;l->speed=1;l->amount=1;if(dfx_cat.art_count)snprintf(l->art,sizeof(l->art),"%s",dfx_cat.art[dfx_cat.art_count-1].hash);ds.dirty=true;}igEndDisabled();
  }
  if(ds.editor_section==3){
    igTextDisabled("%s",DS("Presets"));igBeginDisabled(d->particle_count>=DFX_PARTICLES);
    for(size_t k=0;k<sizeof(ds_presets)/sizeof(ds_presets[0]);k++){if(k)igSameLine(0,4);ImVec2 room2;igGetContentRegionAvail(&room2);if(k&&room2.x<action_width(DS(ds_presets[k].name)))igNewLine();
      if(igSmallButton(DS(ds_presets[k].name))){d->particles[d->particle_count++]=ds_presets[k].p;ds.dirty=true;}}
    igEndDisabled();
    for(int i=0;i<d->particle_count;i++){igPushID_Int(100+i);char name[128];snprintf(name,sizeof(name),"%s %d · %s · %s###emitter",DS("Emitter"),i+1,DS(ds_shapes[d->particles[i].shape%9]),DS(ds_emits[d->particles[i].emit%7]));
      bool open=igTreeNodeEx_Str(name,0);int op=ds_entry_tools(i,d->particle_count,DFX_PARTICLES);
      if(open){if(!op)ds_particle_controls(d,i);igTreePop();}igPopID();
      // Chain targets follow the emitters they point at.
      if(op&&!(op==DS_COPY&&d->particle_count>=DFX_PARTICLES))for(int k=0;k<d->particle_count;k++){dfx_chain* ch=&d->particles[k].chain;if(!d->particles[k].has_chain||ch->target<0)continue;
        if(op==DS_UP)ch->target=ch->target==i?i-1:ch->target==i-1?i:ch->target;else if(op==DS_DOWN)ch->target=ch->target==i?i+1:ch->target==i+1?i:ch->target;
        else if(op==DS_COPY)ch->target+=ch->target>i;else if(op==DS_REMOVE)ch->target=ch->target==i?-1:ch->target-(ch->target>i);}
      DS_APPLY(d->particles,d->particle_count,DFX_PARTICLES,i,op);if(op)break;}
    igBeginDisabled(d->particle_count>=DFX_PARTICLES);if(igButton(DS("+ Add emitter"),(ImVec2){0,0})){d->particles[d->particle_count++]=ds_blank_particle;ds.dirty=true;}igEndDisabled();
  }
  igPopItemWidth();igEndChild();
  if(!narrow){igSameLine(0,gap);ds_editor_preview(x,(ImVec2){side,0},false);}
}

// ---- Packs tab.
static void ds_packs_tab(void){
  if(!dfx_cat.loaded){igTextDisabled("%s",DS("Loading the catalog..."));return;}
  igBeginDisabled(ds_creator&&ds_own_count(true)>=DS_CREATOR_PACKS);
  if(!ds.pack_open&&colored_action(DS("+ New pack"),true)){memset(&ds.pack,0,sizeof(ds.pack));ds.pack.currency=4;ds.pack.price=ds_creator?0:100;ds.pack.available=true;ds.pack_open=true;}
  igEndDisabled();
  if(ds_creator&&!ds.pack_open){ds_same_line(DS("3 packs"));igTextDisabled("%d / %d",ds_own_count(true),DS_CREATOR_PACKS);}
  if(ds.pack_open){dfx_pack* p=&ds.pack;
    ds_heading(DS(p->id?"Edit pack":"New pack"));
    if(igButton(DS("Cancel"),(ImVec2){0,0})){ds.pack_open=false;return;}
    igSameLine(0,-1);
    bool any=p->items[0]||p->items[1]||p->items[2]||p->items[3];
    igBeginDisabled(!p->name[0]||!any||!ds_available);
    if(colored_action(DS(p->id?"Save pack":"Create pack"),true)){
      char* json=mg_mprintf("{\"id\":%d,\"name\":%m,\"description\":%m,\"items\":[%d,%d,%d,%d],\"currency\":%d,\"price\":%d,\"requirement\":%d,\"available\":%s,\"sharing\":%d}",p->id,MG_ESC(p->name),MG_ESC(p->description),p->items[0],p->items[1],p->items[2],p->items[3],p->currency,p->price,p->requirement,p->available?"true":"false",p->sharing);
      if(json)ds_send(ds_creator?(social_command){.action=SOCIAL_DECORATION_CREATOR,.value=2,.text=json}:(social_command){.action=SOCIAL_DEV_CONFIG,.value=91,.text=json},DS_SAVE_PACK);
      free(json);
    }
    igEndDisabled();
    ds_panel("##ds_pack_editor",(ImVec2){0,0},0);
    ImVec2 room;igGetContentRegionAvail(&room);igPushItemWidth(fminf(room.x*.52f,440));
    igInputText(DS("Pack name"),p->name,41,0,NULL,NULL);igInputText(DS("Description"),p->description,201,0,NULL,NULL);
    for(int s=0;s<4;s++){igPushID_Int(s);const dfx_item* chosen=p->items[s]?dfx_item_by_id(p->items[s]):NULL;
      ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){96,56});if(chosen)decoration_sample(igGetWindowDrawList(),at,(ImVec2){at.x+96,at.y+56},chosen->id,chosen->category,chosen->template_id,chosen->palette);
      if(room.x>igGetFontSize()*32)igSameLine(0,8);
      igSetNextItemWidth(fminf(room.x*.52f,320));
      if(igBeginCombo(decoration_category(s+1),chosen?chosen->name:DS("Nothing"),0)){
        if(igSelectable_Bool(DS("Nothing"),!p->items[s],0,(ImVec2){0,0}))p->items[s]=0;
        for(int i=0;i<dfx_cat.item_count;i++){const dfx_item* x=&dfx_cat.items[i];if(x->category!=s+1||!ds_mine(x->creator)||ds_creator&&!x->creator)continue;char label[200];snprintf(label,sizeof(label),"%s%s##%d",x->name,x->available?"":"  (unlisted)",x->id);
          if(igSelectable_Bool(label,p->items[s]==x->id,0,(ImVec2){0,0}))p->items[s]=x->id;}
        igEndCombo();}
      igPopID();}
    if(ds_creator){
      // Who sees it in the shop; the Scales paid leave the game, nobody is paid (backend creator_decorations.go).
      static const char* const sharing[]={"Only me","My friends","Everyone"};ds_combo("Shared with",&p->sharing,sharing,3);
      if(igInputInt(DS("Price"),&p->price,5,10,0))p->price=p->price<0?0:p->price>100?100:p->price;
    }else{
    {static const char* const money[]={"Scales","Clan points"};int m=p->currency==5;if(ds_combo("Currency",&m,money,2))p->currency=m?5:4;}
    if(igInputInt(DS("Price"),&p->price,5,50,0))p->price=p->price<0?0:p->price>100000?100000:p->price;
    ds_combo("Account requirement",&p->requirement,ds_requirements,4);igCheckbox(DS("Available in the shop"),&p->available);}
    igPushTextWrapPos(0);igTextDisabled("%s",DS("Buying a pack gives one of each decoration in it; Equip pack puts them all on. Decorations can be unlisted and still sold in a pack."));igPopTextWrapPos();
    igPopItemWidth();igEndChild();return;
  }
  igSpacing();
  ds_panel("##ds_pack_list",(ImVec2){0,0},0);
  for(int i=0;i<dfx_cat.pack_count;i++){const dfx_pack* p=&dfx_cat.packs[i];if(!ds_mine(p->creator)||ds_creator&&!p->creator)continue;igPushID_Int(p->id);rewards_card_begin("ds_pack");
    for(int s=0;s<4;s++){const dfx_item* x=p->items[s]?dfx_item_by_id(p->items[s]):NULL;ImVec2 at,space;
      if(s){igSameLine(0,6);igGetContentRegionAvail(&space);if(space.x<96)igNewLine();}
      igGetCursorScreenPos(&at);igDummy((ImVec2){96,56});
      if(igIsItemVisible()){if(x)decoration_sample(igGetWindowDrawList(),at,(ImVec2){at.x+96,at.y+56},x->id,x->category,x->template_id,x->palette);else ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+96,at.y+56},0x20ffffff,6,0);}}
    igPushTextWrapPos(0);igTextUnformatted(p->name,NULL);if(p->description[0])igTextDisabled("%s",p->description);igPopTextWrapPos();
    igTextDisabled("%d %s%s%s",p->price,gift_item_name(p->currency),p->available?"":" · ",p->available?"":DS("Unlisted"));
    if(igButton(DS("Edit"),(ImVec2){0,0})){ds.pack=*p;ds.pack_open=true;}
    igSameLine(0,6);
    igBeginDisabled(!ds_available);if(colored_action(DS("Delete"),false))ds.confirm_delete=p->id;igEndDisabled();
    rewards_card_end();igPopID();}
  if(!dfx_cat.pack_count)igTextDisabled("%s",DS("No packs yet"));
  igEndChild();
}

// ---- Art library and the artwork editor (decoration-studio.mjs renderArt, the same steps).
static void ds_rgb_hsl(float r,float g,float b,float* h,float* s,float* l){float mx=fmaxf(r,fmaxf(g,b)),mn=fminf(r,fminf(g,b));*l=(mx+mn)/2;if(mx==mn){*h=*s=0;return;}float d=mx-mn;*s=*l>.5f?d/(2-mx-mn):d/(mx+mn);
  *h=mx==r?((g-b)/d+(g<b?6:0))/6:mx==g?((b-r)/d+2)/6:((r-g)/d+4)/6;}
static float ds_hue(float p,float q,float t){t=fmodf(t+1,1);return t<1.f/6?p+(q-p)*6*t:t<.5f?q:t<2.f/3?p+(q-p)*(2.f/3-t)*6:p;}
static void ds_hsl_rgb(float h,float s,float l,float* r,float* g,float* b){if(!s){*r=*g=*b=l;return;}float q=l<.5f?l*(1+s):l+s-l*s,p=2*l-q;*r=ds_hue(p,q,h+1.f/3);*g=ds_hue(p,q,h);*b=ds_hue(p,q,h-1.f/3);}
static unsigned char ds_byte(float v){return (unsigned char)fmaxf(0,fminf(255,roundf(v*255)));}
static void ds_art_render(void){
  if(!ds.src)return;int W=ds.sw,H=ds.sh;
  int sx=W*ds.crop[0]/100,sy=H*ds.crop[1]/100,sw=W-sx-W*ds.crop[2]/100,sh=H-sy-H*ds.crop[3]/100;if(sw<1)sw=1;if(sh<1)sh=1;
  int odd=ds.turns&1,cw=odd?sh:sw,ch=odd?sw:sh;float k=fminf(1,(float)ds.size/(cw>ch?cw:ch));int w=(int)fmaxf(1,roundf(cw*k)),h=(int)fmaxf(1,roundf(ch*k));
  uint32_t* out=malloc((size_t)w*h*4);if(!out)return;
  // Map each output pixel back through the turn and flip to the cropped source.
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){float u=(x+.5f)/w,v=(y+.5f)/h,tu=u,tv=v;
    for(int t=0;t<ds.turns;t++){float nu=tv,nv=1-tu;tu=nu;tv=nv;}
    if(ds.flip_x)tu=1-tu;if(ds.flip_y)tv=1-tv;
    int px=sx+(int)fminf(sw-1,tu*sw),py=sy+(int)fminf(sh-1,tv*sh);out[(size_t)y*w+x]=ds.src[(size_t)py*W+px];}
  if(ds.remove_bg){unsigned char* seen=calloc((size_t)w*h,1);int* stack=malloc((size_t)w*h*sizeof(int));
    if(seen&&stack){int corners[4]={0,w-1,(h-1)*w,w*h-1};for(int c=0;c<4;c++){int corner=corners[c];uint32_t ref=out[corner];if(seen[corner]||!(ref>>24))continue;int r=ref&255,g=ref>>8&255,b=ref>>16&255,top=0;seen[corner]=1;stack[top++]=corner;
      while(top){int i=stack[--top];uint32_t q=out[i];if(!(q>>24))continue;int dd=abs((int)(q&255)-r)+abs((int)(q>>8&255)-g)+abs((int)(q>>16&255)-b);if(dd>ds.tolerance*3)continue;
        unsigned a=q>>24;a=dd>ds.tolerance*2?a*(unsigned)(dd-ds.tolerance*2)/(unsigned)ds.tolerance:0;out[i]=(q&0xffffff)|a<<24;int xx=i%w,yy=i/w;
        int neighbors[]={xx>0?i-1:-1,xx<w-1?i+1:-1,yy>0?i-w:-1,yy<h-1?i+w:-1};
        for(int n=0;n<4;n++){int j=neighbors[n];if(j>=0&&!seen[j]){seen[j]=1;stack[top++]=j;}}
      }
      memset(seen,0,(size_t)w*h);
    }}
    free(seen);free(stack);}
  float tr=0,tg=0,tb=0;if(ds.tint){unsigned t=(unsigned)ds.tint-1;tr=(t>>16&255)/255.f;tg=(t>>8&255)/255.f;tb=(t&255)/255.f;}
  float hue=ds.hue/360.f,sat=ds.saturation/100.f,bri=ds.brightness/100.f,con=ds.contrast/100.f,soft=fmaxf(.01f,ds.softness/100.f);
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){uint32_t q=out[(size_t)y*w+x];unsigned a=q>>24;if(!a)continue;float r=(q&255)/255.f,g=(q>>8&255)/255.f,b=(q>>16&255)/255.f;
    if(ds.hue||ds.saturation!=100){float hh,ss,ll;ds_rgb_hsl(r,g,b,&hh,&ss,&ll);hh=fmodf(hh+hue+1,1);ss=fminf(1,ss*sat);ds_hsl_rgb(hh,ss,ll,&r,&g,&b);}
    r=((r-.5f)*con+.5f)*bri;g=((g-.5f)*con+.5f)*bri;b=((b-.5f)*con+.5f)*bri;
    if(ds.invert){r=1-r;g=1-g;b=1-b;}
    if(ds.tint&&ds.tint_amount>0){float l=.3f*r+.59f*g+.11f*b;r+=(l*tr*1.6f-r)*ds.tint_amount;g+=(l*tg*1.6f-g)*ds.tint_amount;b+=(l*tb*1.6f-b)*ds.tint_amount;}
    if(ds.fade){float u=(x+.5f)/w,v=(y+.5f)/h,f=1;
      switch(ds.fade){case 1:f=(1-hypotf(u-.5f,v-.5f)*2)/soft;break;case 2:f=v/soft;break;case 3:f=(1-v)/soft;break;case 4:f=u/soft;break;case 5:f=(1-u)/soft;break;
        case 6:f=fminf(fminf(u,v),fminf(1-u,1-v))*2/soft;break;case 7:{float dd=hypotf(u-.5f,v-.5f)*2;f=fminf(dd-.35f,1-dd)/(soft*.5f);break;}}
      a=(unsigned)roundf(a*fmaxf(0,fminf(1,f)));}
    out[(size_t)y*w+x]=ds_byte(r)|(uint32_t)ds_byte(g)<<8|(uint32_t)ds_byte(b)<<16|a<<24;}
  free(ds.out);ds.out=out;ds.ow=w;ds.oh=h;ds.art_dirty=false;
}
static void ds_art_reset(void){memset(ds.crop,0,sizeof(ds.crop));ds.turns=0;ds.flip_x=ds.flip_y=ds.invert=ds.remove_bg=false;ds.hue=0;ds.saturation=ds.brightness=ds.contrast=100;ds.tint=0;ds.tint_amount=0;ds.tolerance=40;ds.fade=0;ds.softness=40;ds.art_dirty=true;}
static void ds_art_take(unsigned char* pixels,int w,int h,const char* name){
  float k=fminf(1,1024.f/(w>h?w:h));int sw=(int)fmaxf(1,roundf(w*k)),sh=(int)fmaxf(1,roundf(h*k));uint32_t* src=malloc((size_t)sw*sh*4);if(!src)return;
  for(int y=0;y<sh;y++)for(int x=0;x<sw;x++){const unsigned char* q=pixels+((size_t)(y*h/sh)*w+(x*w/sw))*4;src[(size_t)y*sw+x]=q[0]|q[1]<<8|q[2]<<16|(uint32_t)q[3]<<24;}
  free(ds.src);ds.src=src;ds.sw=sw;ds.sh=sh;snprintf(ds.art_name,sizeof(ds.art_name),"%.40s",name);ds_art_reset();ds.size=sw>256||sh>256?256:sw>128||sh>128?256:128;
}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static void ds_art_import(void){
  wchar_t path[1024]={0};const wchar_t filter[]=L"Images\0*.png;*.jpg;*.jpeg;*.gif;*.bmp\0";
  OPENFILENAMEW dlg={0};dlg.lStructSize=sizeof(dlg);dlg.lpstrFile=path;dlg.nMaxFile=1024;dlg.lpstrFilter=filter;dlg.Flags=OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  if(!native_open_file(&dlg))return;
  FILE* f=_wfopen(path,L"rb");if(!f)return;fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
  if(size<=0||size>16*1024*1024){fclose(f);show_toast(DS("Artwork can be 16 MB at most"),true);return;}
  unsigned char* raw=malloc((size_t)size);if(!raw){fclose(f);return;}bool read=fread(raw,1,(size_t)size,f)==(size_t)size;fclose(f);if(!read){free(raw);return;}
  int w=0,h=0,c=0;unsigned char* pixels=stbi_info_from_memory(raw,(int)size,&w,&h,&c)&&w>0&&h>0&&w<=8192&&h<=8192?stbi_load_from_memory(raw,(int)size,&w,&h,&c,4):NULL;free(raw);
  if(!pixels){show_toast(DS("This file is not an image that can be used (PNG, JPEG, GIF or BMP)"),true);return;}
  char name[48]={0};const wchar_t* base=wcsrchr(path,L'\\');base=base?base+1:path;WideCharToMultiByte(CP_UTF8,0,base,-1,name,sizeof(name)-1,NULL,NULL);char* dot=strrchr(name,'.');if(dot)*dot=0;
  ds_art_take(pixels,w,h,name);stbi_image_free(pixels);
}
#else
static void ds_art_import(void){show_toast(DS("Importing artwork is available in the Windows build"),true);}
#endif
static void ds_art_upload(void){
  if(ds.art_dirty)ds_art_render();
  if(!ds.out||ds.art_dirty){show_toast(DS("The artwork could not be saved"),true);return;}
  struct{unsigned char* bytes;size_t length,room;bool failed;} out={0};
  bool written=stbi_write_png_to_func(sticker_png_append,&out,ds.ow,ds.oh,4,ds.out,ds.ow*4)&&!out.failed;
  char* encoded=written?malloc(4*(out.length+2)/3+1):NULL;if(encoded)mg_base64_encode(out.bytes,out.length,encoded,4*(out.length+2)/3+1);free(out.bytes);
  if(!encoded){show_toast(DS("The artwork could not be saved"),true);return;}
  ds_send((social_command){.action=SOCIAL_UPLOAD_DECORATION_ART,.asset=encoded,.text=ds.art_name[0]?ds.art_name:"Artwork"},DS_UPLOAD_ART);
  free(encoded);
}
static void ds_art_preview(ImVec2 size,bool compact){
  if(ds_panel("##ds_art_preview",size,0)){
    ds_heading(DS("Live preview"));
    ImVec2 room;igGetContentRegionAvail(&room);
    float side=fmaxf(1,fminf(room.x,room.y-igGetTextLineHeightWithSpacing()));
    if(!compact)side=fminf(side,460);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-side)*.5f));
    ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){side,side});ImDrawList* draw=igGetWindowDrawList();
    ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+side,at.y+side},true);
    for(float y=0;y<side;y+=12)for(float x=((int)(y/12)%2)*12;x<side;x+=24)ImDrawList_AddRectFilled(draw,(ImVec2){at.x+x,at.y+y},(ImVec2){at.x+x+12,at.y+y+12},0xff3a3228,0,0);
    ImDrawList_AddRect(draw,at,(ImVec2){at.x+side,at.y+side},0x40ffffff,0,0,1);
    if(ds.out){float k=fminf(side/ds.ow,side/ds.oh),w=ds.ow*k,h=ds.oh*k;ImVec2 lo={at.x+(side-w)/2,at.y+(side-h)/2};picture_atlas_draw(draw,ds.out,ds.ow,ds.oh,lo,(ImVec2){lo.x+w,lo.y+h},0);}
    ImDrawList_PopClipRect(draw);if(ds.out)igTextDisabled("%d x %d",ds.ow,ds.oh);
  }
  igEndChild();
}

static void ds_art_editor(void){
    ds_heading(DS("Edit artwork"));
    if(igButton(DS("Cancel"),(ImVec2){0,0})){ds_art_clear();return;}
    ds_same_line(DS("Reset edits"));
    if(igButton(DS("Reset edits"),(ImVec2){0,0}))ds_art_reset();
    ds_same_line(DS("Upload to the library"));
    igBeginDisabled(!ds_available);if(colored_action(DS("Upload to the library"),true))ds_art_upload();igEndDisabled();
    ImVec2 room;igGetContentRegionAvail(&room);
    float side=fminf(460,room.x*.4f),gap=igGetStyle()->ItemSpacing.x;
    bool narrow=room.x<igGetFontSize()*34;
    if(ds.art_dirty)ds_art_render();
    if(narrow)ds_art_preview((ImVec2){0,fminf(190,room.y*.45f)},true);
    ds_panel("##ds_art_editor",(ImVec2){narrow?0:room.x-side-gap,0},0);
    ImVec2 form;igGetContentRegionAvail(&form);igPushItemWidth(fminf(400,form.x*.5f));bool c=false;
    igInputText(DS("Artwork name"),ds.art_name,sizeof(ds.art_name),0,NULL,NULL);
    igSeparatorText(DS("Crop and turn"));
    c|=igSliderInt(DS("Crop left %"),&ds.crop[0],0,90,"%d",0);c|=igSliderInt(DS("Crop top %"),&ds.crop[1],0,90,"%d",0);c|=igSliderInt(DS("Crop right %"),&ds.crop[2],0,90,"%d",0);c|=igSliderInt(DS("Crop bottom %"),&ds.crop[3],0,90,"%d",0);
    if(igButton(DS("Turn"),(ImVec2){0,0})){ds.turns=(ds.turns+1)%4;c=true;}
    c|=igCheckbox(DS("Flip left-right"),&ds.flip_x);c|=igCheckbox(DS("Flip upside down"),&ds.flip_y);
    igSeparatorText(DS("Colour"));
    c|=igSliderInt(DS("Hue"),&ds.hue,-180,180,"%d",0);c|=igSliderInt(DS("Saturation %"),&ds.saturation,0,300,"%d",0);c|=igSliderInt(DS("Brightness %"),&ds.brightness,0,300,"%d",0);c|=igSliderInt(DS("Contrast %"),&ds.contrast,0,300,"%d",0);
    c|=ds_color(DS("Colour over"),&ds.tint,true);c|=igSliderFloat(DS("Colour strength"),&ds.tint_amount,0,1,"%.2f",0);c|=igCheckbox(DS("Invert"),&ds.invert);
    igSeparatorText(DS("Fades and background"));
    c|=ds_combo("Fade",&ds.fade,ds_fades,8);c|=igSliderInt(DS("Fade softness %"),&ds.softness,1,100,"%d",0);
    c|=igCheckbox(DS("Remove background (from the corners)"),&ds.remove_bg);if(ds.remove_bg)c|=igSliderInt(DS("Tolerance"),&ds.tolerance,1,160,"%d",0);
    {static const char* const sizes[]={"64 px","128 px","256 px","512 px"};int s=ds.size<=64?0:ds.size<=128?1:ds.size<=256?2:3;if(ds_combo("Saved size",&s,sizes,4)){ds.size=64<<s;c=true;}}
    if(c)ds.art_dirty=true;
    igPopItemWidth();igEndChild();
    if(!narrow){
      if(c)ds_art_render();
      igSameLine(0,gap);ds_art_preview((ImVec2){side,0},false);
    }
}

static void ds_art_tab(void){
  if(ds.src){ds_art_editor();return;}
  if(colored_action(DS("Import artwork"),true))ds_art_import();
  igTextDisabled("%s  |  %d/512",DS("PNG, JPEG, GIF or BMP"),dfx_cat.art_count);
  igSpacing();
  ds_panel("##ds_art_library",(ImVec2){0,0},0);
  ImVec2 room;igGetContentRegionAvail(&room);
  float cell=fmaxf(140,action_width(DS("Edit a copy"))+action_width(DS("Delete"))+8);
  int columns=(int)fmaxf(1,(room.x+8)/(cell+8));
  for(int i=0;i<dfx_cat.art_count;i++){const dfx_art* a=&dfx_cat.art[i];if(i%columns)igSameLine(0,8);igPushID_Int(i);igBeginGroup();
    ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){cell,100});ImDrawList* draw=igGetWindowDrawList();
    dfx_picture* pic=NULL;
    if(igIsItemVisible()){
      ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+cell,at.y+100},igGetColorU32_Col(ImGuiCol_FrameBg,1),6,0);
      pic=dfx_art_get(a->hash);
      if(pic){float k=fminf((cell-10)/pic->w,90.f/pic->h),w=pic->w*k,h=pic->h*k;ImVec2 lo={at.x+(cell-w)/2,at.y+(100-h)/2};picture_atlas_draw(draw,pic->pixels,pic->w,pic->h,lo,(ImVec2){lo.x+w,lo.y+h},0);}
    }
    igPushTextWrapPos(igGetCursorPosX()+cell);igTextUnformatted(a->name,NULL);igPopTextWrapPos();igTextDisabled("%dx%d",a->w,a->h);
    igBeginDisabled(!pic);
    if(igButton(DS("Edit a copy"),(ImVec2){0,0})&&pic){unsigned char* px=malloc((size_t)pic->w*pic->h*4);if(px){for(int k=0;k<pic->w*pic->h;k++){uint32_t q=pic->pixels[k];px[k*4]=q&255;px[k*4+1]=q>>8&255;px[k*4+2]=q>>16&255;px[k*4+3]=q>>24;}ds_art_take(px,pic->w,pic->h,a->name);free(px);}}
    igEndDisabled();
    igSameLine(0,4);igBeginDisabled(!ds_available);
    if(igButton(DS("Delete"),(ImVec2){0,0}))snprintf(ds.confirm_art,sizeof(ds.confirm_art),"%s",a->hash);
    igEndDisabled();
    igEndGroup();igPopID();}
  if(!dfx_cat.art_count)igTextDisabled("%s",DS(dfx_cat.loaded?"The art library is empty":"Loading the catalog..."));
  igEndChild();
}

static void ds_draw_tabs(void){
  int request=ds.tab_request;ds.tab_request=0;
  if(igBeginTabBar("##decoration_studio",ImGuiTabBarFlags_FittingPolicyScroll)){
    static const char* const tabs[]={"Items","Editor","Packs","Art library"};
    int counts[]={ds_creator?ds_own_count(false):dfx_cat.item_count,0,ds_creator?ds_own_count(true):dfx_cat.pack_count,dfx_cat.art_count};
    // Players do not upload artwork: no Art library tab in creator mode (layers still pick from the library).
    for(int i=0;i<(ds_creator?3:4);i++){
      char label[128];
      bool packless_new=i==DS_ITEMS&&!ui_settings_seen(DECORATION_PACKLESS_KEY);
      if(i==DS_EDITOR)snprintf(label,sizeof(label),"%s%s###ds_tab%d",DS(tabs[i]),ds.dirty?" *":"",i);
      else snprintf(label,sizeof(label),"%s (%d)###ds_tab%d",DS(tabs[i]),counts[i],i);
      if(packless_new){
        ImVec2 text;igCalcTextSize(&text,label,NULL,true,-1);
        igSetNextItemWidth(text.x+igGetStyle()->FramePadding.x*2+ui_settings_new_bubble_width()+6);
      }
      ImGuiTabItemFlags flags=request==i+1?ImGuiTabItemFlags_SetSelected:0;
      bool open=igBeginTabItem(label,NULL,flags);
      if(packless_new&&!open&&igIsItemVisible()){
        ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
        ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,DECORATION_PACKLESS_KEY);
      }
      if(open){ds.tab=i;igEndTabItem();}
    }
    igEndTabBar();
  }
}

static void ds_confirm_actions(void){
  if(ds.draft_action)igOpenPopup_Str("##ds_replace_draft",0);
  if(igBeginPopupModal("##ds_replace_draft",NULL,ImGuiWindowFlags_AlwaysAutoResize)){
    igTextUnformatted(DS("Discard unsaved changes?"),NULL);
    if(colored_action(DS("Discard"),false)){
      int action=ds.draft_action;ds.draft_action=0;ds.dirty=false;
      if(action==DS_DISCARD_DRAFT){
        const dfx_item* saved=dfx_item_by_id(ds.draft.id);
        if(saved)ds_edit(saved,false);else ds_draft_new();
      }else if(action==DS_NEW_DRAFT)ds_change_draft(action,NULL);
      else ds_edit(&ds.next_draft,action==DS_DUPLICATE_DRAFT);
      igCloseCurrentPopup();
    }
    igSameLine(0,-1);
    if(igButton(DS("Cancel"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false)){
      ds.draft_action=0;igCloseCurrentPopup();
    }
    igEndPopup();
  }
  if(ds.confirm_delete||ds.confirm_art[0])igOpenPopup_Str("##ds_confirm",0);
  if(igBeginPopupModal("##ds_confirm",NULL,ImGuiWindowFlags_AlwaysAutoResize)){
    igPushTextWrapPos(igGetCursorPosX()+fminf(440,igGetMainViewport()->WorkSize.x*.65f));
    igTextUnformatted(DS(ds.confirm_art[0]?"Delete this artwork from the library?":ds.confirm_delete>=20000?"Delete this pack? Players keep the decorations they got from it.":"Delete this decoration? Decorations someone owns can only be unlisted."),NULL);
    igPopTextWrapPos();
    igBeginDisabled(!ds_available);
    if(colored_action(DS("Delete"),false)){
      bool sent=ds.confirm_art[0]?ds_send((social_command){.action=SOCIAL_DEV_CONFIG,.value=93,.text=ds.confirm_art},DS_CATALOG_CHANGE):
        ds_creator?ds_send((social_command){.action=SOCIAL_DECORATION_CREATOR,.value=ds.confirm_delete>=20000?3:4,.item_id=(social_id)ds.confirm_delete},DS_CATALOG_CHANGE):
        ds_send((social_command){.action=SOCIAL_DEV_CONFIG,.value=92,.item_id=(social_id)ds.confirm_delete},DS_CATALOG_CHANGE);
      if(sent){ds.confirm_delete=0;ds.confirm_art[0]=0;igCloseCurrentPopup();}
    }
    igEndDisabled();
    igSameLine(0,8);if(igButton(DS("Cancel"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false)){ds.confirm_delete=0;ds.confirm_art[0]=0;igCloseCurrentPopup();}
    igEndPopup();}
}

static void decoration_studio_page(const social_snapshot* d){
  ds_check_save();
  ds_available=d->available&&!ds.pending;
  dfx_sync(d->decoration_revision,false);
  if(!ds.draft.category)ds_draft_new();
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos(viewport->WorkPos,ImGuiCond_Always,(ImVec2){0,0});
  igSetNextWindowSize(viewport->WorkSize,ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,8});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));
  bool visible=igBegin("##decoration_studio_fullscreen",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollWithMouse);
  igPopStyleVar(1);
  if(visible){
    ui_social_theme_background();track_social_keyboard_focus();
    ui_settings_mark_seen(DECORATION_STUDIO_KEY);
    bool back=igButton(LocalizeLabel("TEXT_BACK_76900F1B"),(ImVec2){0,0});
    igSameLine(0,14);ds_heading(LocalizeText("TEXT_DECORATION_STUDIO"));
    if(ds.pending){ds_same_line(DS("Saving..."));igTextDisabled("%s",DS("Saving..."));}
    igSeparator();
    ImGuiStyle* style=igGetStyle();
    igPushStyleColor_Vec4(ImGuiCol_TabSelected,style->Colors[ImGuiCol_ButtonHovered]);
    igPushStyleColor_Vec4(ImGuiCol_TabSelectedOverline,style->Colors[ImGuiCol_ButtonActive]);
    igPushStyleColor_Vec4(ImGuiCol_TabDimmedSelected,style->Colors[ImGuiCol_ButtonHovered]);
    ds_draw_tabs();
    igSpacing();
    char body[36];snprintf(body,sizeof(body),"##ds_workspace_%d",ds.tab);
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});
    bool body_visible=ui_social_begin_child(body,(ImVec2){0,0},0,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
    igPopStyleColor(1);
    if(body_visible){
      igBeginDisabled(ds.pending!=0);
      if(ds.tab==DS_ITEMS)ds_items_tab();
      else if(ds.tab==DS_EDITOR)ds_editor_tab();
      else if(ds.tab==DS_PACKS)ds_packs_tab();
      else ds_art_tab();
      igEndDisabled();
    }
    igEndChild();
    igPopStyleColor(3);
    bool popup=ds.draft_action||ds.confirm_delete||ds.confirm_art[0]||igIsPopupOpen_Str("",ImGuiPopupFlags_AnyPopupId);
    ds_confirm_actions();
    if(back||(!popup&&!igIsAnyItemActive()&&!igGetIO_Nil()->WantTextInput&&
      igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))){
      ds_open=false;
      if(!ds_creator)raise_window(&admin_open);
    }
  }
  igEnd();
  igPopStyleVar(1);
}
