// Recent applied/played skins, independent of the saved-skin library.
#define RECENT_SKINS_FILE "app/res/user/recent_skins.dat"
static saved_skin recent_skins[10],recent_skin_pending;
static int recent_skin_count;
static bool recent_skin_loaded,recent_skin_confirm;
static saved_skin recent_skin_current(const user_settings* s){saved_skin v={0};v.custom_skin=s->custom_skin;v.default_skin=s->default_skin;v.accessory=s->accessory;if(v.custom_skin)snprintf(v.skin_code,sizeof(v.skin_code),"%s",s->skin_code);return v;}
// Simple skins are identified by their colors, not how many times each segment
// occurs. Complex designs retain their exact segment sequence and length.
static bool recent_skin_code_same(const char* a,const char* b){
 bool colors_a[256]={0},colors_b[256]={0};int count_a=0,count_b=0;
 for(const unsigned char* p=(const unsigned char*)a;*p;p++)if(!colors_a[*p]){colors_a[*p]=true;count_a++;}
 for(const unsigned char* p=(const unsigned char*)b;*p;p++)if(!colors_b[*p]){colors_b[*p]=true;count_b++;}
 if(count_a>2||count_b>2)return !strcmp(a,b);
 return count_a==count_b&&!memcmp(colors_a,colors_b,sizeof(colors_a));
}
static bool recent_skin_same(const saved_skin* a,const saved_skin* b){return a->custom_skin==b->custom_skin&&a->accessory==b->accessory&&(a->custom_skin?recent_skin_code_same(a->skin_code,b->skin_code):a->default_skin==b->default_skin);}
static void recent_skins_write(void);
static void recent_skins_load(void){
 if(recent_skin_loaded)return;recent_skin_loaded=true;FILE* f=fopen(RECENT_SKINS_FILE,"rb");if(!f)return;
 bool cleaned=false;unsigned magic=0,count=0;if(fread(&magic,sizeof(magic),1,f)==1&&magic==0x31534b52&&fread(&count,sizeof(count),1,f)==1&&count<=10){
  saved_skin values[10];if(fread(values,sizeof(values[0]),count,f)==count)for(unsigned i=0;i<count;i++){
   saved_skin v=values[i];v.skin_code[MAX_SKIN_CODE_LEN]=0;
   if(v.default_skin>=NUM_DEFAULT_SKINS||v.accessory>NO_ACCESSORY||v.custom_skin&&!v.skin_code[0])continue;
   bool duplicate=false;for(int k=0;k<recent_skin_count;k++)duplicate|=recent_skin_same(&v,&recent_skins[k]);if(!duplicate)recent_skins[recent_skin_count++]=v;else cleaned=true;
  }
 }fclose(f);if(cleaned)recent_skins_write();
}
static void recent_skins_write(void){FILE* f=fopen(RECENT_SKINS_FILE ".tmp","wb");if(!f)return;unsigned magic=0x31534b52,count=recent_skin_count;bool ok=fwrite(&magic,sizeof(magic),1,f)==1&&fwrite(&count,sizeof(count),1,f)==1&&fwrite(recent_skins,sizeof(recent_skins[0]),count,f)==count;if(fclose(f))ok=false;if(ok){remove(RECENT_SKINS_FILE);rename(RECENT_SKINS_FILE ".tmp",RECENT_SKINS_FILE);}}
static bool recent_skins_contains(const saved_skin* skin){recent_skins_load();for(int i=0;i<recent_skin_count;i++)if(recent_skin_same(skin,&recent_skins[i]))return true;return false;}
static void recent_skins_remember(const saved_skin* skin){
 recent_skins_load();if(skin->custom_skin&&!skin->skin_code[0])return;
 int found=recent_skin_count;for(int i=0;i<recent_skin_count;i++)if(recent_skin_same(skin,&recent_skins[i])){found=i;break;}
 if(found==0&&recent_skin_count>0)return;int move=found<10?found:9;memmove(recent_skins+1,recent_skins,move*sizeof(recent_skins[0]));recent_skins[0]=*skin;if(found==recent_skin_count&&recent_skin_count<10)recent_skin_count++;recent_skins_write();
}
void ui_skin_editor_remember_used(tenv* env){saved_skin skin=recent_skin_current(&env->usr->usrs);recent_skins_remember(&skin);}
static int recent_skin_colors(tenv* env,const saved_skin* skin){
 bool seen[256]={0};int count=0;
 if(skin->custom_skin){for(const unsigned char* p=(const unsigned char*)skin->skin_code;*p;p++)if(!seen[*p]){seen[*p]=true;count++;}}
 else{game_data* g=&env->usr->gdata;int n=g->default_skins[skin->default_skin][0];for(int i=0;i<n&&i<63;i++){unsigned c=g->default_skins[skin->default_skin][i+1];if(c<256&&!seen[c]){seen[c]=true;count++;}}}
 return count;
}
static bool recent_skin_needs_confirmation(tenv* env){saved_skin current=recent_skin_current(&env->usr->usrs);return recent_skin_colors(env,&current)>2&&!recent_skins_contains(&current);}
static void recent_skin_apply(tenv* env,const saved_skin* skin){
 saved_skin next=*skin,current=recent_skin_current(&env->usr->usrs);recent_skins_remember(&current);user_settings* s=&env->usr->usrs;
 s->custom_skin=next.custom_skin;s->default_skin=next.default_skin;s->accessory=next.accessory;snprintf(s->skin_code,sizeof(s->skin_code),"%s",next.skin_code);recent_skins_remember(&next);
}
static void recent_skins_sidebar(tenv* env,float height,VkDescriptorSet atlas){
 recent_skins_load();ui_social_begin_child("##recent_skin_list",(ImVec2){0,height},0,0);
 const char* title=LocalizeText("TEXT_EDITOR_RECENT_SKINS");ImVec2 size,room;igCalcTextSize(&size,title,NULL,false,-1);igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));igTextDisabled("%s",title);igSpacing();
 saved_skin current=recent_skin_current(&env->usr->usrs);
 if(!recent_skin_count){igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_EDITOR_RECENT_EMPTY"));igPopTextWrapPos();}
 for(int i=0;i<recent_skin_count;i++){
  saved_skin* skin=&recent_skins[i];igPushID_Int(i);ImVec2 at;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float row=fmaxf(26,igGetFrameHeight());
  bool clicked=igSelectable_Bool("##recent_skin",recent_skin_same(skin,&current),0,(ImVec2){0,row}),hovered=igIsItemHovered(0);
  skin_preview_spec spec={.code=skin->skin_code,.default_skin=skin->custom_skin?-1:skin->default_skin,.accessory=skin->accessory,.parts=60};skin_preview_draw(env,atlas,igGetWindowDrawList(),at,room.x,row,row*.8f,&spec);
  if(hovered){igSetNextWindowSize((ImVec2){480,160},ImGuiCond_Always);igBeginTooltip();ImVec2 preview;igGetCursorScreenPos(&preview);skin_preview_draw(env,atlas,igGetWindowDrawList(),preview,450,125,58,&spec);igDummy((ImVec2){450,125});igEndTooltip();}
  if(clicked){recent_skin_pending=*skin;if(recent_skin_needs_confirmation(env))recent_skin_confirm=true;else recent_skin_apply(env,&recent_skin_pending);}
  igPopID();
 }igEndChild();
}
static void recent_skins_confirmation(tenv* env){
 if(recent_skin_confirm){recent_skin_confirm=false;igOpenPopup_Str("##replace_recent_skin",0);}
 ImGuiViewport* viewport=igGetMainViewport();
 igSetNextWindowPos((ImVec2){viewport->WorkPos.x+viewport->WorkSize.x*.5f,viewport->WorkPos.y+viewport->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
 igSetNextWindowSize((ImVec2){fminf(480,viewport->WorkSize.x-20),0},ImGuiCond_Appearing);
 igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,10);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,20}));
 if(igBeginPopupModal("##replace_recent_skin",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar)){
  igTextColored((ImVec4){1,.76f,.4f,1},"\ue905  %s",LocalizeText("TEXT_EDITOR_REPLACE_SKIN"));igSpacing();igSeparator();igSpacing();
  igPushTextWrapPos(igGetWindowWidth()-22);igTextUnformatted(LocalizeText("TEXT_EDITOR_REPLACE_SKIN_CONFIRM"),NULL);igPopTextWrapPos();igSpacing();
  ImVec2 at,room;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
  static VkDescriptorSet replacement_atlas;
  skin_preview_spec spec={.code=recent_skin_pending.skin_code,.default_skin=recent_skin_pending.custom_skin?-1:recent_skin_pending.default_skin,.accessory=recent_skin_pending.accessory,.parts=40,.follow_eyes=true};
  skin_preview_draw(env,skin_preview_texture(env,&replacement_atlas),igGetWindowDrawList(),at,room.x,75,32,&spec);igDummy((ImVec2){room.x,85});
  float width=fmaxf(80,(room.x-12)*.5f);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.16f,.42f,.28f,1});
  if(igButton(LocalizeLabel("TEXT_APPLY_31E392D1"),(ImVec2){width,0})){recent_skin_apply(env,&recent_skin_pending);igCloseCurrentPopup();}igPopStyleColor(1);igSameLine(0,12);
  if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){width,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();igEndPopup();
 }igPopStyleVar(2);
}
