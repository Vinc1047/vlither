// Custom snake tags: the Snake Tags window (the player's own tag and its editor, their list, the
// repository, the admins' review), the picker of the skin editor and the invitation card a chat
// message carries. Part of social_ui.c.
#define TAG_SIDE 64
#define TAG_PIXELS (TAG_SIDE*TAG_SIDE)
#define TAG_UNDO 12
static bool tags_open;
// The tag editor: shown when the player has no tag, or pressed Replace.
static bool tag_form_open;
static char tag_form_name[32];
static int tag_form_access;
static bool tag_form_private;
// Rotation in degrees, scale in percent, distance in tenths of a body width.
static int tag_form_look[3]={0,SOCIAL_TAG_SCALE,SOCIAL_TAG_DISTANCE};
// A submitted drawing stays in the editor until the server has taken it: the tags the player had when it was sent.
static bool tag_form_sent;static uint64_t tag_form_sent_mine;
// The picture being drawn, the steps that can be taken back, and the tool in hand.
static uint32_t tag_canvas[TAG_PIXELS],tag_undo[TAG_UNDO][TAG_PIXELS];
static int tag_undo_count;
enum {TAG_TOOL_PEN,TAG_TOOL_ERASER,TAG_TOOL_FILL};
static int tag_tool,tag_brush=2,tag_last_x=-1,tag_last_y=-1;
static float tag_color[4]={1,1,1,1};
// The tag the editor was opened on (0 for a new one): while the canvas still holds its picture, saving is an
// edit of name and settings that needs no approval.
static social_id tag_form_from;
// How many players the next invitation lets in, and the tag a delete was asked for.
static int tag_share_uses=1;
static social_id tag_delete_asked;static bool tag_delete_request;
static char tag_search[32],tag_deny_reason[128];
static int tag_filter,tag_sort;

// ---- NTL MOD tags: its built-in and public tag pictures, shipped as one sheet (tools/make_ntl_tags.py).
// A tag is named as NTL sends it with the skin: 0 to 255 a built-in tag, 256 and up a public one.
#define NTL_TAGS 320
// NTL_TAG_SCALE (social_ui.h): how large NTL tags are drawn, in percent.
#define NTL_SHEET_MARGIN 96
static struct{int tag;unsigned rope,inner;}ntl_tags[NTL_TAGS];
static int ntl_tag_count,ntl_worn=-1;static uint32_t* ntl_pixels;static bool ntl_loaded,ntl_worn_loaded;
static void ntl_tags_load(void){
  if(ntl_loaded)return;ntl_loaded=true;
  FILE* list=fopen("app/res/ntl/tags.txt","r");if(!list)return;
  int w=0,h=0,components=0;unsigned char* sheet=stbi_load("app/res/ntl/tags.png",&w,&h,&components,4);
  // The sheet carries a band on every side naming NTL MOD as the owner of the pictures; the tags are cut out from inside it.
  int columns=sheet&&w>2*NTL_SHEET_MARGIN&&h>2*NTL_SHEET_MARGIN?(w-2*NTL_SHEET_MARGIN)/TAG_SIDE:0;
  int cells=columns*((h-2*NTL_SHEET_MARGIN)/TAG_SIDE),kind=0,number=0;unsigned c1=0,c2=0;
  if(cells>NTL_TAGS)cells=NTL_TAGS;
  ntl_pixels=cells?malloc((size_t)cells*TAG_PIXELS*4):NULL;
  while(ntl_pixels&&ntl_tag_count<cells&&fscanf(list,"%d %d %x %x",&kind,&number,&c1,&c2)==4){
    int cell=ntl_tag_count;
    for(int y=0;y<TAG_SIDE;y++)memcpy(ntl_pixels+(size_t)cell*TAG_PIXELS+y*TAG_SIDE,sheet+4*((size_t)(NTL_SHEET_MARGIN+cell/columns*TAG_SIDE+y)*w+NTL_SHEET_MARGIN+cell%columns*TAG_SIDE),TAG_SIDE*4);
    ntl_tags[cell].tag=kind==38?256+number:number;ntl_tags[cell].rope=c1;ntl_tags[cell].inner=c2;ntl_tag_count++;
  }
  if(sheet)stbi_image_free(sheet);fclose(list);
}
// Wearing an NTL tag is a developer feature for now: without access none is worn or offered. The tags other
// snakes wear are drawn for everyone.
static bool ntl_tags_unlocked(void){return ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_NTL_TAGS)==1;}
const uint32_t* ui_ntl_tag_pixels(int tag,unsigned* rope){
  ntl_tags_load();
  for(int i=0;i<ntl_tag_count;i++)if(ntl_tags[i].tag==tag){if(rope)*rope=ntl_tags[i].rope;return ntl_pixels+(size_t)i*TAG_PIXELS;}
  return NULL;
}
// The inner colour of an NTL tag's rope, drawn at half strength over the outer one.
unsigned ui_ntl_tag_rope_inner(int tag){
  ntl_tags_load();
  for(int i=0;i<ntl_tag_count;i++)if(ntl_tags[i].tag==tag)return ntl_tags[i].inner;
  return 0xffffff;
}
// The player's choice is kept on this computer: it needs no account.
int ui_ntl_tag_worn(void){
  if(!ntl_worn_loaded){ntl_worn_loaded=true;FILE* f=fopen("app/res/config/ntl_tag.cfg","r");if(f){if(fscanf(f,"%d",&ntl_worn)!=1)ntl_worn=-1;fclose(f);}}
  return ntl_worn>=0&&ntl_tags_unlocked()&&ui_ntl_tag_pixels(ntl_worn,NULL)?ntl_worn:-1;
}
static void ntl_tag_wear(int tag){ntl_worn=tag;ntl_worn_loaded=true;FILE* f=fopen("app/res/config/ntl_tag.cfg","w");if(f){fprintf(f,"%d\n",tag);fclose(f);}}
// The player's own tags and uploads waiting, as one number that changes when one comes or goes.
static uint64_t tag_mine_signature(const social_snapshot* d){uint64_t sum=0;for(size_t i=0;i<d->tag_count;i++)if(d->tags[i].creator_id==d->self_id&&!d->tags[i].deleted)sum=sum*1000003u+d->tags[i].id*2u+d->tags[i].pending;return sum;}
// The slots in use: approved tags of the player's own, and uploads waiting that do not replace one of them.
static int tag_slots_used(const social_snapshot* d){int n=0;for(size_t i=0;i<d->tag_count;i++){const social_snake_tag* t=&d->tags[i];if(t->creator_id==d->self_id&&!t->deleted&&(!t->pending||!t->replaces))n++;}return n;}
static int tag_list_count(const social_snapshot* d){int n=0;for(size_t i=0;i<d->tag_count;i++)if(d->tags[i].held)n++;return n;}
static int tag_list_limit(const social_snapshot* d){return shown_vip(d,social_get_profile(d,d->self_id))?SOCIAL_TAG_LIST_VIP:SOCIAL_TAG_LIST;}
static int tag_review_count(const social_snapshot* d){int n=0;for(size_t i=0;i<d->tag_count;i++)if(d->tags[i].pending&&d->tags[i].creator_id!=d->self_id)n++;return n;}
static const social_tag_invite* tag_invite_by_id(const social_snapshot* d,social_id id){for(size_t i=0;i<d->tag_invite_count;i++)if(d->tag_invites[i].id==id)return &d->tag_invites[i];return NULL;}
// What a tag shows now: its animation's frame while it moves and that is loaded (gif_ui.inc), else its picture.
static const uint32_t* tag_shown_pixels(const social_snake_tag* tag);
// A tag's picture as a square of `side` at pos; a grey one with a cross for a tag whose author deleted it.
static void tag_picture_at(const social_snake_tag* tag,ImVec2 pos,float side){
  ImDrawList* draw=igGetWindowDrawList();ImVec2 end={pos.x+side,pos.y+side};
  ImDrawList_AddRectFilled(draw,pos,end,0xff2a2622,4,0);
  if(tag&&tag->has_picture&&!tag->deleted)draw_picture_shape(tag_shown_pixels(tag),TAG_SIDE,TAG_SIDE,pos,(ImVec2){side,side},false);
  else{float in=side*.3f;ImDrawList_AddLine(draw,(ImVec2){pos.x+in,pos.y+in},(ImVec2){end.x-in,end.y-in},0xff6a6660,2);ImDrawList_AddLine(draw,(ImVec2){end.x-in,pos.y+in},(ImVec2){pos.x+in,end.y-in},0xff6a6660,2);}
  ImDrawList_AddRect(draw,pos,end,0xff4a4640,4,0,1);
}
// The same as an item of the window.
static void tag_picture(const social_snake_tag* tag,float side){ImVec2 pos;igGetCursorScreenPos(&pos);tag_picture_at(tag,pos,side);igDummy((ImVec2){side,side});}
// A snake going to the right, its body `body` wide and swaying in a wave, with the tag on its rope as the
// three settings make it hang. It wears the skin the player has chosen for their own snake, and its eyes
// follow their target when Snake Preview Eyes is on.
// The picture is drawn pixel by pixel, so that one still being edited shows as it is.
static int preview_decode(const game_data* data,const char* code,int* colors,int limit);
static void tag_look_preview(const uint32_t* pixels,const int* look,float width,float body){
 ImVec2 at;igGetCursorScreenPos(&at);float height=fmaxf(body*3.4f,body*1.5f*look[1]/100.f*1.45f+12)+body*.56f;
 if(social_env){const user_settings* own=&social_env->usr->usrs;skin_preview_spec spec={.code=own->skin_code,.default_skin=own->custom_skin?-1:own->default_skin,.accessory=own->accessory,.parts=80,.follow_eyes=own->preview_eyes,.social=true,.tag=pixels,.tag_rotation=look[0],.tag_scale=look[1]/100.f,.tag_distance=look[2]/10.f,.rope=0xdbe673};
  skin_preview_draw(social_env,skin_preview_texture(social_env,&preview_atlas),igGetWindowDrawList(),at,width,height,body,&spec);
 }igDummy((ImVec2){width,height});
}
static const char* tag_access_text(int access,bool private_tag){
  if(private_tag)return LocalizeText("TEXT_TAG_ACCESS_PRIVATE");
  return LocalizeText(access==SOCIAL_TAG_FRIENDS?"TEXT_TAG_ACCESS_FRIENDS":access==SOCIAL_TAG_CLAN?"TEXT_TAG_ACCESS_CLAN":access==(SOCIAL_TAG_FRIENDS|SOCIAL_TAG_CLAN)?"TEXT_TAG_ACCESS_BOTH":"TEXT_TAG_ACCESS_EVERYONE");
}
// Who may add the tag: a list for the repository, and Private, which takes it out of the repository.
// Returns whether the player changed either.
static bool tag_access_controls(int* access,bool* private_tag){
  bool changed=false;
  igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_TAG_WHO_CAN_ADD"),NULL);igSameLine(0,8);
  igBeginDisabled(*private_tag);igSetNextItemWidth(230);
  if(igBeginCombo("##tag_access",tag_access_text(*access,false),0)){
    for(int value=0;value<4;value++)if(igSelectable_Bool(tag_access_text(value,false),*access==value,0,(ImVec2){0,0})){*access=value;changed=true;}
    igEndCombo();
  }
  igEndDisabled();
  privacy_hint(LocalizeText("TEXT_TAG_PRIVATE_HINT"));
  if(igCheckbox(LocalizeLabel("TEXT_TAG_PRIVATE"),private_tag))changed=true;
  return changed;
}
// Rotation, scale and distance from the head, a row each: the label in a column of its own (so wide), the
// slider after it (so wide). Returns whether a slider was let go of after a change.
#define TAG_LABEL_COLUMN 130.0f
#define TAG_LABEL_COLOR ((ImVec4){.62f,.78f,.95f,1})
// The label of a row, and the cursor moved to where the row's control starts: column further right.
static void tag_row_label(const char* key,float column){
  float left=igGetCursorPosX();igAlignTextToFramePadding();igTextColored(TAG_LABEL_COLOR,"%s",LocalizeText(key));igSameLine(0,0);igSetCursorPosX(left+column);
}
static bool tag_look_controls(int* look,float column,float control){
  bool done=false;
  const char* labels[3]={"TEXT_TAG_ROTATION","TEXT_TAG_SCALE","TEXT_TAG_DISTANCE"};const int low[3]={0,50,15},high[3]={359,250,80},usual[3]={0,SOCIAL_TAG_SCALE,SOCIAL_TAG_DISTANCE};
  for(int k=0;k<3;k++){
    igPushID_Int(k);tag_row_label(labels[k],column);igSetNextItemWidth(control);
    char shown[32];if(k==0)snprintf(shown,sizeof(shown),"%d\xc2\xb0",look[0]);else if(k==1)snprintf(shown,sizeof(shown),"%d%%%%",look[1]);else snprintf(shown,sizeof(shown),"%.1f",look[2]/10.f);
    igSliderInt("##tag_look",&look[k],low[k],high[k],shown,ImGuiSliderFlags_AlwaysClamp);
    if(igIsItemDeactivatedAfterEdit())done=true;
    // Right click: back to the usual value.
    if(igIsItemClicked(ImGuiMouseButton_Right)){look[k]=usual[k];done=true;}
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TAG_LOOK_RESET_HINT"));
    igPopID();
  }
  return done;
}
static void tag_look_code(const int* look,char* out,size_t cap){snprintf(out,cap,"%d,%d,%d",look[0],look[1],look[2]);}
// The chat an invitation goes to, as the popup opened by Share.
static void tag_share_popup(const social_snapshot* d,const social_snake_tag* tag){
  if(!igBeginPopup("##share_snake_tag",0))return;
  igTextUnformatted(LocalizeText("TEXT_TAG_SHARE_USES"),NULL);igSetNextItemWidth(220);
  igSliderInt("##tag_share_uses",&tag_share_uses,1,500,LocalizeText(tag_share_uses==1?"TEXT_TAG_SHARE_ONE":"TEXT_TAG_SHARE_MANY"),ImGuiSliderFlags_AlwaysClamp|ImGuiSliderFlags_Logarithmic);
  igSeparator();igTextDisabled("%s",LocalizeText("TEXT_TAG_SHARE_WHERE"));
  social_command share={.action=SOCIAL_SHARE_TAG,.item_id=tag->id,.value=tag_share_uses};
  if(igSelectable_Bool(LocalizeLabel("TEXT_GLOBAL_CHAT_A3337D96"),false,0,(ImVec2){0,0})){share.channel=SOCIAL_GLOBAL;send_chat_command(share);}
  if(igBeginMenu(LocalizeLabel("TEXT_TEAM_CHAT_8801E114"),true)){
    for(size_t i=0;i<d->team_count;i++){
      const social_team* team=&d->teams[i];const social_membership* member=social_get_membership(d,team->id,d->self_id);
      if(!member||social_is_suspended(member)||team->pending_review)continue;
      igPushID_Int(team->id);char entry[96];if(team->tag[0])snprintf(entry,sizeof(entry),"[%s] %s",team->tag,team->name);else snprintf(entry,sizeof(entry),"%s",team->name);
      if(igSelectable_Bool(entry,false,0,(ImVec2){0,0})){share.channel=SOCIAL_TEAM;share.team_id=team->id;run(share);}
      igPopID();
    }
    igEndMenu();
  }
  if(igBeginMenu(LocalizeLabel("TEXT_PRIVATE_CHAT_11BBFF5F"),true)){
    for(size_t i=0;i<d->user_count;i++){
      const social_profile* p=&d->users[i];if(p->id==d->self_id||p->id==99999||own_block(d,p->id)||other_block(d,p->id)||!private_conversation_listed(d,p->id))continue;
      char label[120];snprintf(label,sizeof(label),"%s (@%s)###%u",p->name,p->handle,p->id);
      if(igSelectable_Bool(label,false,0,(ImVec2){0,0})){share.channel=SOCIAL_DM;share.user_id=p->id;run(share);}
    }
    igEndMenu();
  }
  igEndPopup();
}
// ---- the tag editor
// A permanent VIP member's imported animated GIF, sent as it is (the server fits its frames): the canvas shows its
// first frame. Any edit of the canvas makes the tag a still one again.
static char* tag_gif_asset;
static void tag_gif_drop(void){free(tag_gif_asset);tag_gif_asset=NULL;}
static bool tag_gif_allowed(void){const social_snapshot* d=social_service_get(&service);const social_profile* me=d->available?social_get_profile(d,d->self_id):NULL;return me&&me->vip&&d->wallet.vip_permanent;}
static bool tag_canvas_empty(void){for(int i=0;i<TAG_PIXELS;i++)if(tag_canvas[i]>>24)return false;return true;}
static void tag_undo_push(void){
  tag_gif_drop();
  if(tag_undo_count==TAG_UNDO){memmove(tag_undo[0],tag_undo[1],sizeof(tag_undo[0])*(TAG_UNDO-1));tag_undo_count--;}
  memcpy(tag_undo[tag_undo_count++],tag_canvas,sizeof(tag_canvas));
}
// A picture file from the computer onto the canvas: fitted into it whole, its shape kept.
static void tag_canvas_import(void){
  char* encoded=choose_image_limit(tag_gif_allowed(),4);if(!encoded)return;
  size_t n=strlen(encoded);unsigned char* raw=malloc(n+1);int w=0,h=0,components=0;size_t bytes=raw?mg_base64_decode(encoded,n,(char*)raw,n+1):0;
  bool safe=bytes&&stbi_info_from_memory(raw,(int)bytes,&w,&h,&components)&&w>0&&h>0&&w<=2048&&h<=2048&&(int64_t)w*h<=2097152;
  unsigned char* image=safe?stbi_load_from_memory(raw,(int)bytes,&w,&h,&components,4):NULL;
  if(image){
    tag_undo_push();memset(tag_canvas,0,sizeof(tag_canvas));
    int larger=w>h?w:h,fit_w=w*TAG_SIDE/larger,fit_h=h*TAG_SIDE/larger;if(fit_w<1)fit_w=1;if(fit_h<1)fit_h=1;
    int left=(TAG_SIDE-fit_w)/2,top=(TAG_SIDE-fit_h)/2;
    for(int y=0;y<fit_h;y++)for(int x=0;x<fit_w;x++){
      // The average of the source pixels each canvas pixel covers.
      int x0=x*w/fit_w,x1=(x+1)*w/fit_w,y0=y*h/fit_h,y1=(y+1)*h/fit_h;if(x1<=x0)x1=x0+1;if(y1<=y0)y1=y0+1;
      unsigned long sum[4]={0,0,0,0},count=0;
      for(int sy=y0;sy<y1&&sy<h;sy++)for(int sx=x0;sx<x1&&sx<w;sx++){const unsigned char* p=image+4*(sy*w+sx);sum[0]+=p[0]*p[3];sum[1]+=p[1]*p[3];sum[2]+=p[2]*p[3];sum[3]+=p[3];count++;}
      if(!count||!sum[3])continue;
      unsigned char out[4]={(unsigned char)(sum[0]/sum[3]),(unsigned char)(sum[1]/sum[3]),(unsigned char)(sum[2]/sum[3]),(unsigned char)(sum[3]/count)};
      memcpy(&tag_canvas[(top+y)*TAG_SIDE+left+x],out,4);
    }
    stbi_image_free(image);
    // An animated GIF of a permanent VIP member's: kept to be sent as it is, so the tag moves.
    if(bytes>6&&!memcmp(raw,"GIF8",4)&&tag_gif_allowed()){int frames=0,gw=0,gh=0,gc=0;int* delays=NULL;unsigned char* all=stbi_load_gif_from_memory(raw,(int)bytes,&delays,&gw,&gh,&frames,&gc,4);
      if(all&&frames>1){tag_gif_asset=encoded;encoded=NULL;}stbi_image_free(all);stbi_image_free(delays);}
  } else show_toast(LocalizeText("TEXT_TAG_IMPORT_FAILED"),true);
  free(raw);free(encoded);
}
static void tag_canvas_stamp(int cx,int cy,uint32_t color){
  int reach=tag_brush-1;
  for(int y=cy-reach;y<=cy+reach;y++)for(int x=cx-reach;x<=cx+reach;x++){
    if(x<0||y<0||x>=TAG_SIDE||y>=TAG_SIDE||(x-cx)*(x-cx)+(y-cy)*(y-cy)>reach*reach+reach)continue;
    tag_canvas[y*TAG_SIDE+x]=color;
  }
}
static void tag_canvas_fill(int x,int y,uint32_t color){
  uint32_t from=tag_canvas[y*TAG_SIDE+x];if(from==color)return;
  static uint16_t stack[TAG_PIXELS];int count=0;stack[count++]=(uint16_t)(y*TAG_SIDE+x);tag_canvas[y*TAG_SIDE+x]=color;
  while(count){
    int at=stack[--count],px=at%TAG_SIDE,py=at/TAG_SIDE;
    const int next[4][2]={{px-1,py},{px+1,py},{px,py-1},{px,py+1}};
    for(int k=0;k<4;k++){int nx=next[k][0],ny=next[k][1];if(nx<0||ny<0||nx>=TAG_SIDE||ny>=TAG_SIDE||tag_canvas[ny*TAG_SIDE+nx]!=from)continue;tag_canvas[ny*TAG_SIDE+nx]=color;stack[count++]=(uint16_t)(ny*TAG_SIDE+nx);}
  }
}
// The canvas, four screen pixels to each of its own, on a chequered ground that shows what is see-through.
// Always upright, whatever the tag's Rotation: that shows in the preview below.
static void tag_canvas_widget(void){
  const float cell=4,side=cell*TAG_SIDE;ImVec2 pos;igGetCursorScreenPos(&pos);ImDrawList* draw=igGetWindowDrawList();
  igInvisibleButton("##tag_canvas",(ImVec2){side,side},0);bool held=igIsItemActive(),started=igIsItemActivated();
  for(int y=0;y<8;y++)for(int x=0;x<8;x++)ImDrawList_AddRectFilled(draw,(ImVec2){pos.x+x*side/8,pos.y+y*side/8},(ImVec2){pos.x+(x+1)*side/8,pos.y+(y+1)*side/8},(x+y)&1?0xff3a3632:0xff2a2622,0,0);
  for(int y=0;y<TAG_SIDE;y++)for(int x=0;x<TAG_SIDE;x++){
    uint32_t color=tag_canvas[y*TAG_SIDE+x];if(!(color>>24))continue;
    // One rectangle for a run of the same colour.
    int end=x;while(end+1<TAG_SIDE&&tag_canvas[y*TAG_SIDE+end+1]==color)end++;
    ImDrawList_AddRectFilled(draw,(ImVec2){pos.x+x*cell,pos.y+y*cell},(ImVec2){pos.x+(end+1)*cell,pos.y+(y+1)*cell},color,0,0);x=end;
  }
  ImDrawList_AddRect(draw,pos,(ImVec2){pos.x+side,pos.y+side},0xff5a5650,0,0,1);
  if(!held){tag_last_x=tag_last_y=-1;return;}
  ImVec2 mouse;igGetMousePos(&mouse);int x=(int)floorf((mouse.x-pos.x)/cell),y=(int)floorf((mouse.y-pos.y)/cell);
  if(started)tag_undo_push();
  uint32_t color=tag_tool==TAG_TOOL_ERASER?0:igColorConvertFloat4ToU32((ImVec4){tag_color[0],tag_color[1],tag_color[2],tag_color[3]});
  if(tag_tool==TAG_TOOL_FILL){if(started&&x>=0&&y>=0&&x<TAG_SIDE&&y<TAG_SIDE)tag_canvas_fill(x,y,color);return;}
  // A line from where the mouse was the frame before, so a quick stroke leaves no gaps.
  if(tag_last_x<0){tag_last_x=x;tag_last_y=y;}
  int steps=abs(x-tag_last_x)>abs(y-tag_last_y)?abs(x-tag_last_x):abs(y-tag_last_y);
  for(int k=0;k<=steps;k++)tag_canvas_stamp(tag_last_x+(steps?(x-tag_last_x)*k/steps:0),tag_last_y+(steps?(y-tag_last_y)*k/steps:0),color);
  tag_last_x=x;tag_last_y=y;
}
// A button of the editor: an icon in its own colour, then the label, centred together. icon 0 draws the
// eraser, which the icon font has none for. chosen: the tool in use, on blue.
static bool tag_editor_button(const char* id,ImWchar icon,ImU32 icon_color,const char* label,float width,bool chosen){
  if(chosen){igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.16f,.42f,.7f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.2f,.5f,.82f,1});}
  bool clicked=igButton(id,(ImVec2){width,igGetFrameHeight()+6});
  if(chosen)igPopStyleColor(2);
  ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);ImDrawList* draw=igGetWindowDrawList();
  char glyph[5]="";ImVec2 icon_size={igGetFontSize(),igGetFontSize()},text_size;if(icon){emoji_utf8(icon,glyph);igCalcTextSize(&icon_size,glyph,NULL,false,-1);}
  igCalcTextSize(&text_size,label,NULL,true,-1);
  // A disabled button's text is dimmed by the style; its icon the same way.
  ImU32 text=igGetColorU32_Col(ImGuiCol_Text,1);icon_color=(icon_color&0x00ffffff)|((ImU32)((icon_color>>24)*igGetStyle()->Alpha)<<24);
  float x=roundf(min.x+(max.x-min.x-icon_size.x-6-text_size.x)*.5f),y=roundf(min.y+(max.y-min.y-igGetFontSize())*.5f);
  if(icon)ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},icon_color,glyph,NULL);
  else{
    // The eraser: a slanted block, its rubber end in the icon's colour and its sleeve lighter.
    float h=igGetFontSize(),cx=x+icon_size.x*.5f,cy=y+h*.5f,r=h*.42f;
    ImVec2 a={cx-r,cy+r*.15f},b={cx+r*.15f,cy-r},c={cx+r,cy-r*.15f},d={cx-r*.15f,cy+r},mid_ab={(a.x+b.x)*.5f,(a.y+b.y)*.5f},mid_dc={(d.x+c.x)*.5f,(d.y+c.y)*.5f};
    ImDrawList_AddQuadFilled(draw,a,mid_ab,mid_dc,d,icon_color);ImDrawList_AddQuadFilled(draw,mid_ab,b,c,mid_dc,(icon_color&0xff000000)|0x00f0f0f0);
  }
  ImDrawList_AddText_Vec2(draw,(ImVec2){x+icon_size.x+6,y},text,label,igFindRenderedTextEnd(label,NULL));
  return clicked;
}
static void tag_section(const char* key,ImVec4 color){igSpacing();igPushStyleColor_Vec4(ImGuiCol_Text,color);igSeparatorText(LocalizeText(key));igPopStyleColor(1);}
static void tag_editor_open(const social_snake_tag* from){
  tag_gif_drop();tag_form_open=true;tag_form_sent=false;tag_undo_count=0;memset(tag_canvas,0,sizeof(tag_canvas));tag_form_from=from?from->id:0;
  tag_form_name[0]=0;tag_form_access=0;tag_form_private=false;tag_form_look[0]=0;tag_form_look[1]=SOCIAL_TAG_SCALE;tag_form_look[2]=SOCIAL_TAG_DISTANCE;
  if(!from)return;
  if(from->has_picture)memcpy(tag_canvas,from->picture,sizeof(tag_canvas));
  snprintf(tag_form_name,sizeof(tag_form_name),"%s",from->name);tag_form_access=from->access;tag_form_private=from->private_tag;
  tag_form_look[0]=from->rotation;tag_form_look[1]=from->scale;tag_form_look[2]=from->distance;
}
// The tag editor, a small window of its own: the canvas with its tools, how the tag hangs, a preview and the name.
static void draw_tag_editor(const social_snapshot* d){
  if(!tag_form_open)return;
  const social_snake_tag* from=social_get_tag(d,tag_form_from);
  // The tag the editor replaces once approved: one of the player's own, or an upload of theirs still waiting.
  bool replacing=from&&from->creator_id==d->self_id&&!from->deleted,replacing_approved=replacing&&!from->pending;
  // The upload arrived (a new one waits, or an admin's own was published at once): the editor is done.
  if(tag_form_sent&&tag_mine_signature(d)!=tag_form_sent_mine){tag_form_sent=false;tag_form_open=false;return;}
  // With the picture the tag already has, saving changes its name and how it hangs at once.
  bool same_picture=!tag_gif_asset&&from&&!from->deleted&&from->has_picture&&!memcmp(tag_canvas,from->picture,sizeof(tag_canvas));
  ImVec2 centre;ImGuiViewport_GetCenter(&centre,igGetMainViewport());igSetNextWindowPos(centre,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(igBegin(LocalizeLabel("TEXT_TAG_EDITOR"),&tag_form_open,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)){
    track_social_keyboard_focus();
    const float canvas=4*TAG_SIDE,gap=16,panel=TAG_LABEL_COLUMN+230,width=canvas+gap+panel,spacing=6;
    igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){spacing,8});
    igPushTextWrapPos(igGetCursorPosX()+width);igTextDisabled("%s",LocalizeText("TEXT_TAG_EDITOR_HINT"));igPopTextWrapPos();
    igSpacing();
    // Left: the canvas. Right: what is done with it, in three parts, each under its own coloured heading.
    igBeginGroup();tag_canvas_widget();igEndGroup();
    igSameLine(0,gap);igBeginGroup();
    float third=floorf((panel-2*spacing)/3);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.45f,.75f,1,1});igSeparatorText(LocalizeText("TEXT_TAG_SECTION_DRAW"));igPopStyleColor(1);
    if(tag_editor_button("##tool_pen",0xe905,0xffffc878,LocalizeText("TEXT_TAG_TOOL_PEN"),third,tag_tool==TAG_TOOL_PEN))tag_tool=TAG_TOOL_PEN;
    igSameLine(0,spacing);if(tag_editor_button("##tool_eraser",0,0xffb48cf0,LocalizeText("TEXT_FOOD_TOOL_ERASER"),third,tag_tool==TAG_TOOL_ERASER))tag_tool=TAG_TOOL_ERASER;
    igSameLine(0,spacing);if(tag_editor_button("##tool_fill",0xe90b,0xfff0c850,LocalizeText("TEXT_FOOD_TOOL_FILL"),third,tag_tool==TAG_TOOL_FILL))tag_tool=TAG_TOOL_FILL;
    tag_row_label("TEXT_TAG_BRUSH",TAG_LABEL_COLUMN);igSetNextItemWidth(230);igSliderInt("##tag_brush",&tag_brush,1,8,"%d",ImGuiSliderFlags_AlwaysClamp);
    tag_row_label("TEXT_TAG_COLOR",TAG_LABEL_COLUMN);igColorEdit4("##tag_color",tag_color,ImGuiColorEditFlags_AlphaBar|ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_NoLabel);
    // Ready colours beside the picker: one click each.
    {static const ImU32 ready[8]={0xffffffff,0xff000000,0xff3c3ce6,0xff28a0ff,0xff3cdcf0,0xff50c850,0xffe6963c,0xffc850b4};float side=igGetFrameHeight(),swatch=floorf((230-side-8*4)/8);
      for(int k=0;k<8;k++){igSameLine(0,4);igPushID_Int(k);ImVec2 at;igGetCursorScreenPos(&at);
        if(igInvisibleButton("##ready_color",(ImVec2){swatch,side},0)){ImVec4 picked;igColorConvertU32ToFloat4(&picked,ready[k]);tag_color[0]=picked.x;tag_color[1]=picked.y;tag_color[2]=picked.z;tag_color[3]=1;if(tag_tool==TAG_TOOL_ERASER)tag_tool=TAG_TOOL_PEN;}
        ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){at.x,at.y+2},(ImVec2){at.x+swatch,at.y+side-2},ready[k],3,0);
        ImDrawList_AddRect(igGetWindowDrawList(),(ImVec2){at.x,at.y+2},(ImVec2){at.x+swatch,at.y+side-2},igIsItemHovered(0)?0xffffffff:0xff5a5650,3,0,1);igPopID();}}
    tag_section("TEXT_TAG_SECTION_PICTURE",(ImVec4){1,.72f,.35f,1});
    if(tag_editor_button("##import",0xe960,0xff78c8ff,LocalizeText("TEXT_TAG_IMPORT_SHORT"),third,false))tag_canvas_import();
    if(igIsItemHovered(0)){if(tag_gif_allowed())igSetTooltip("%s\n%s",LocalizeText("TEXT_TAG_PICTURE_HINT"),LocalizeText("TEXT_TAG_GIF_VIP_HINT"));else igSetTooltip("%s",LocalizeText("TEXT_TAG_PICTURE_HINT"));}
    igSameLine(0,spacing);igBeginDisabled(!tag_undo_count);if(tag_editor_button("##undo",0xe965,0xffe0e0e0,LocalizeText("TEXT_FOOD_SHAPE_UNDO"),third,false)&&tag_undo_count){tag_gif_drop();memcpy(tag_canvas,tag_undo[--tag_undo_count],sizeof(tag_canvas));}igEndDisabled();
    igSameLine(0,spacing);igBeginDisabled(tag_canvas_empty());if(tag_editor_button("##clear",0xe9ac,0xff6464f0,LocalizeText("TEXT_FOOD_SHAPE_CLEAR"),third,false)){tag_undo_push();memset(tag_canvas,0,sizeof(tag_canvas));}igEndDisabled();
    igEndGroup();
    // The tag's own settings, under the canvas and as wide as the window: labels at the left edge, the
    // inputs from one column on to the right edge.
    tag_section("TEXT_TAG_SECTION_TAG",(ImVec4){.45f,.9f,.55f,1});
    {float column=0;const char* keys[4]={"TEXT_TAG_NAME_LABEL","TEXT_TAG_ROTATION","TEXT_TAG_SCALE","TEXT_TAG_DISTANCE"};
      for(int k=0;k<4;k++){ImVec2 text;igCalcTextSize(&text,LocalizeText(keys[k]),NULL,false,-1);column=fmaxf(column,text.x+24);}
      column=fmaxf(column,canvas+gap);
      tag_row_label("TEXT_TAG_NAME_LABEL",column);igSetNextItemWidth(width-column);igInputTextWithHint("##tag_form_name",LocalizeText("TEXT_TAG_NAME_HINT"),tag_form_name,sizeof(tag_form_name),0,NULL,NULL);
      tag_look_controls(tag_form_look,column,width-column);}
    tag_section("TEXT_FOOD_SHAPE_PREVIEW",(ImVec4){.75f,.78f,.82f,1});
    tag_look_preview(tag_canvas,tag_form_look,width,40);
    igPushTextWrapPos(igGetCursorPosX()+width);
    if(same_picture)igTextColored((ImVec4){.4f,1,.5f,1},"%s",LocalizeText("TEXT_TAG_NO_APPROVAL_NOTE"));
    else{igTextColored((ImVec4){1,.68f,.3f,1},"%s",LocalizeText("TEXT_TAG_APPROVAL_NOTE"));if(replacing_approved)igTextDisabled("%s",LocalizeText("TEXT_TAG_REPLACE_WARNING"));}
    igPopTextWrapPos();
    igSeparator();
    // Cancel and the green button that sends it, together in the middle.
    bool filled=!tag_canvas_empty()&&tag_form_name[strspn(tag_form_name," ")];
    const char* send=LocalizeText(same_picture?"TEXT_TAG_SAVE":replacing_approved?"TEXT_TAG_REPLACE_CONFIRM":"TEXT_TAG_UPLOAD");const char* cancel=LocalizeText("TEXT_CANCEL_19766ED6");
    ImVec2 send_size,cancel_size;igCalcTextSize(&send_size,send,NULL,true,-1);igCalcTextSize(&cancel_size,cancel,NULL,true,-1);
    float send_width=send_size.x+igGetFontSize()+40,cancel_width=cancel_size.x+igGetFontSize()+40;
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(width-send_width-cancel_width-spacing)*.5f));
    if(tag_editor_button("##cancel",0xea0f,0xff8c8cf0,cancel,cancel_width,false))tag_form_open=false;
    igSameLine(0,spacing);
    igBeginDisabled(!filled||!d->available||tag_form_sent);
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.13f,.42f,.22f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.17f,.54f,.28f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.1f,.34f,.18f,1});
    bool sending=tag_editor_button("##send",0xea10,0xff80ff96,send,send_width,false);
    igPopStyleColor(3);
    if(sending&&filled){
      // The canvas as it is: 64 x 64 pixels of four bytes, which the server takes without scaling.
      static char encoded[TAG_PIXELS*4*4/3+8];char look[32];tag_look_code(tag_form_look,look,sizeof(look));
      mg_base64_encode((const unsigned char*)tag_canvas,sizeof(tag_canvas),encoded,sizeof(encoded));
      // item_id: the tag it replaces once approved, 0 for a slot of its own.
      if(run((social_command){.action=SOCIAL_UPLOAD_TAG,.item_id=replacing?from->id:0,.text=tag_form_name,.asset=tag_gif_asset?tag_gif_asset:encoded,.code=look,.value=tag_form_access|(tag_form_private?SOCIAL_TAG_PRIVATE:0)})){
        if(same_picture)tag_form_open=false;
        else{tag_form_sent=true;tag_form_sent_mine=tag_mine_signature(d);}
      }
    }
    igEndDisabled();
    if(!filled&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_TAG_NEEDS_PICTURE_AND_NAME"));
    igPopStyleVar(1);
  }
  igEnd();
  // A refused upload leaves the editor as it was, to try again.
  static uint64_t seen_feedback;if(seen_feedback!=service.feedback_revision){seen_feedback=service.feedback_revision;if(service.feedback_error)tag_form_sent=false;}
}
// Wear / Take off for a tag the player may wear.
static void tag_wear_button(const social_profile* me,const social_snake_tag* tag){
  bool worn=me->tag==tag->id;
  if(worn){if(igButton(LocalizeLabel("TEXT_TAG_TAKE_OFF"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_WEAR_TAG});}
  else if(colored_action(LocalizeLabel("TEXT_TAG_WEAR"),true)){run((social_command){.action=SOCIAL_WEAR_TAG,.item_id=tag->id});ntl_tag_wear(-1);}
}
static void tag_ask_delete(social_id tag){tag_delete_asked=tag;tag_delete_request=true;}
// At the right end of one of the player's own tags: a pencil that opens the editor on it, and a cogwheel
// for who may add it and whether it is private. `right` is where the row ends.
static void tag_own_icons(const social_snake_tag* tag,float right){
  const float side=igGetFrameHeight();
  igSameLine(right-side*2-6,0);
  if(icon_button("##edit_tag",0xe905,side))tag_editor_open(tag);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TAG_EDIT_TOOLTIP"));
  igSameLine(0,6);
  if(icon_button("##tag_settings",0xe994,side))igOpenPopup_Str("##tag_settings_popup",0);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TAG_SETTINGS_TOOLTIP"));
  if(igBeginPopup("##tag_settings_popup",0)){
    igTextDisabled("%s",LocalizeText("TEXT_TAG_SETTINGS_TITLE"));igSeparator();
    int access=tag->access;bool private_tag=tag->private_tag;
    if(tag_access_controls(&access,&private_tag))run((social_command){.action=SOCIAL_SET_TAG_ACCESS,.item_id=tag->id,.value=access|(private_tag?SOCIAL_TAG_PRIVATE:0)});
    igEndPopup();
  }
}
static void rewards_open_store(void); // gifts_ui.inc
// Create a tag with every slot in use: a small prompt that says so, with OK and Buy More, which opens the
// store (My Profile -> Settings -> Rewards -> Store), where tag slots are sold.
static void tag_slots_full_popup(const social_snapshot* d){
  if(!igBeginPopupModal("###tag_slots_full",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoTitleBar))return;
  centered_heading(LocalizeText("TEXT_TAG_SLOTS_NONE_LEFT"),(ImVec4){1,.75f,.4f,1});
  char text[192];snprintf(text,sizeof(text),LocalizeText(d->wallet.tag_slots_buy?"TEXT_TAG_SLOTS_NONE_LEFT_BUY":"TEXT_TAG_SLOTS_NONE_LEFT_MAX"),d->wallet.tag_slots>0?d->wallet.tag_slots:1);
  igPushTextWrapPos(igGetCursorPosX()+360);igTextUnformatted(text,NULL);igPopTextWrapPos();igSpacing();
  const char* ok=LocalizeText("TEXT_OK_565339BC"),*more=LocalizeText("TEXT_TAG_SLOTS_BUY_MORE");bool buy=d->wallet.tag_slots_buy;
  center_row(action_width(ok)+(buy?igGetStyle()->ItemSpacing.x+action_width(more):0));
  if(igButton(LocalizeLabel("TEXT_OK_565339BC"),(ImVec2){0,0}))igCloseCurrentPopup();
  if(buy){igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_TAG_SLOTS_BUY_MORE"),true)){igCloseCurrentPopup();rewards_open_store();}}
  igEndPopup();
}
static void tag_card_begin(float width){
  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);
  ui_social_begin_child("##tag_card",(ImVec2){width,0},
      ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,ImGuiWindowFlags_NoScrollbar);
  igPopStyleVar(1);
}
static void tag_card_title(const char* title,float width,float height){
  ImVec2 at;
  igGetCursorScreenPos(&at);
  const float line=igGetTextLineHeight();
  at.y+=(height-line)*.5f;
  const float right=at.x+width;
  igRenderTextEllipsis(igGetWindowDrawList(),at,(ImVec2){right,at.y+line},right,title,NULL,NULL);
  igDummy((ImVec2){width,height});
  if(igIsItemHovered(0))igSetTooltip("%s",title);
}
static void tag_mine_card(const social_snapshot* d,const social_profile* me,const social_snake_tag* tag,float width){
  igPushID_Int(tag->id);
  tag_card_begin(width);
  ImVec2 room;
  igGetContentRegionAvail(&room);
  const float side=igGetFrameHeight(),right=igGetCursorPosX()+room.x;
  tag_card_title(tag->name,fmaxf(1,room.x-2*side-12),side);
  tag_own_icons(tag,right);

  tag_picture(tag,56);
  igSameLine(0,10);
  igBeginGroup();
  igPushTextWrapPos(right);
  if(tag->pending){
    igTextColored((ImVec4){1,.68f,.3f,1},"%s",LocalizeText("TEXT_TAG_AWAITING"));
    const social_snake_tag* old=tag->replaces?social_get_tag(d,tag->replaces):NULL;
    if(old&&!old->deleted)igTextDisabled(LocalizeText("TEXT_TAG_REPLACES"),old->name);
  }else{
    char users[96],votes[96];
    snprintf(users,sizeof(users),LocalizeText("TEXT_TAG_USERS"),tag->users);
    snprintf(votes,sizeof(votes),LocalizeText("TEXT_TAG_VOTES"),tag->upvotes,tag->downvotes);
    igTextDisabled("%s",users);
    igTextDisabled("%s",votes);
    igTextDisabled("%s %s",LocalizeText("TEXT_TAG_WHO_CAN_ADD"),tag_access_text(tag->access,tag->private_tag));
  }
  igPopTextWrapPos();
  igEndGroup();

  if(tag->pending){
    if(colored_action(LocalizeLabel("TEXT_TAG_WITHDRAW"),false))
      run((social_command){.action=SOCIAL_DELETE_TAG,.item_id=tag->id});
  }else{
    const float gap=8;
    const float wear=action_width(LocalizeText(me->tag==tag->id?"TEXT_TAG_TAKE_OFF":"TEXT_TAG_WEAR"));
    const float share=action_width(LocalizeText("TEXT_TAG_SHARE"));
    const float remove=action_width(LocalizeText("TEXT_DELETE_E2D0A549"));
    tag_wear_button(me,tag);
    bool share_inline=wear+gap+share<=room.x;
    if(share_inline)igSameLine(0,gap);
    if(colored_action(LocalizeLabel("TEXT_TAG_SHARE"),true))igOpenPopup_Str("##share_snake_tag",0);
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TAG_SHARE_HINT"));
    tag_share_popup(d,tag);
    if((share_inline?wear+gap:0)+share+gap+remove<=room.x)igSameLine(0,gap);
    if(colored_action(LocalizeLabel("TEXT_DELETE_E2D0A549"),false))tag_ask_delete(tag->id);
    const int look[3]={tag->rotation,tag->scale,tag->distance};
    tag_look_preview(tag_shown_pixels(tag),look,room.x,22);
  }
  igEndChild();
  igPopID();
}
static void tags_mine(const social_snapshot* d,const social_profile* me){
  bool verified=self_verified(d);
  int used=tag_slots_used(d),slots=d->wallet.tag_slots>0?d->wallet.tag_slots:1;
  char heading[96];
  snprintf(heading,sizeof(heading),LocalizeText("TEXT_TAG_YOUR_TAGS"),used,slots);
  igSeparatorText(heading);
  if(!verified){
    igPushTextWrapPos(0);
    igTextColored((ImVec4){1,.68f,.3f,1},"%s",LocalizeText("TEXT_TAG_VERIFY_SLOTS"));
    igPopTextWrapPos();
  }

  if(colored_action(LocalizeLabel("TEXT_TAG_CREATE"),true)){
    if(used>=slots)igOpenPopup_Str("###tag_slots_full",0);
    else tag_editor_open(NULL);
  }
  tag_slots_full_popup(d);
  igPushTextWrapPos(0);
  igTextDisabled(LocalizeText("TEXT_TAG_SLOTS_RULE"),d->wallet.tag_slot_cost,d->wallet.tag_slots_max);
  igPopTextWrapPos();
  igSpacing();

  ImVec2 room;
  igGetContentRegionAvail(&room);
  const float gap=8,card=fminf(room.x,fmaxf(380,igGetFontSize()*24));
  const int columns=(int)fmaxf(1,floorf((room.x+gap)/(card+gap)));
  int count=0;
  for(int pass=0;pass<2;pass++)for(size_t i=0;i<d->tag_count;i++){
    const social_snake_tag* tag=&d->tags[i];
    if(tag->creator_id!=d->self_id||tag->deleted||tag->pending!=(pass==0))continue;
    if(count++%columns)igSameLine(0,gap);
    tag_mine_card(d,me,tag,card);
  }
  if(!count){
    igPushTextWrapPos(0);
    igTextDisabled("%s",LocalizeText("TEXT_TAG_NONE_YET"));
    igPopTextWrapPos();
  }
}
static void tags_saved(const social_snapshot* d,const social_profile* me){
  int count=tag_list_count(d);
  char heading[96];
  snprintf(heading,sizeof(heading),LocalizeText("TEXT_TAG_YOUR_LIST"),count,tag_list_limit(d));
  igSeparatorText(heading);
  if(!count){
    igPushTextWrapPos(0);
    igTextDisabled("%s",LocalizeText("TEXT_TAG_LIST_EMPTY"));
    igPopTextWrapPos();
    return;
  }

  bool verified=self_verified(d);
  ImVec2 room;
  igGetContentRegionAvail(&room);
  const float gap=8,card=fminf(room.x,fmaxf(246,igGetFontSize()*15));
  const int columns=(int)fmaxf(1,floorf((room.x+gap)/(card+gap)));
  int shown=0;
  for(size_t i=0;i<d->tag_count;i++){
    const social_snake_tag* tag=&d->tags[i];
    if(!tag->held)continue;
    if(shown++%columns)igSameLine(0,gap);

    igPushID_Int(tag->id);
    tag_card_begin(card);
    ImVec2 at,inner;
    igGetCursorScreenPos(&at);
    igGetContentRegionAvail(&inner);
    const float side=igGetFrameHeight(),thumbnail=fmaxf(48,side);
    igSetCursorScreenPos((ImVec2){at.x+inner.x-side,at.y});
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.55f,.5f,1});
    bool remove=icon_button("##remove_saved_tag",0xe9ac,side);
    igPopStyleColor(1);
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TAG_REMOVE"));
    if(remove)run((social_command){.action=SOCIAL_REMOVE_TAG,.item_id=tag->id});

    igSetCursorScreenPos(at);
    tag_picture(tag,thumbnail);
    if(!tag->deleted&&tag->has_picture&&igIsItemHovered(0)){
      const int look[3]={tag->rotation,tag->scale,tag->distance};
      igBeginTooltip();
      tag_look_preview(tag_shown_pixels(tag),look,320,34);
      igEndTooltip();
    }
    igSameLine(0,8);
    igBeginGroup();
    const float right=igGetCursorPosX()+fmaxf(1,inner.x-thumbnail-16-side);
    tag_card_title(tag->name,fmaxf(1,right-igGetCursorPosX()),igGetTextLineHeight());
    igPushTextWrapPos(right);
    if(tag->deleted)igTextColored((ImVec4){1,.45f,.45f,1},"%s",LocalizeText("TEXT_TAG_AUTHOR_DELETED"));
    else igTextDisabled(LocalizeText("TEXT_TAG_BY"),name_of(d,tag->creator_id));
    igPopTextWrapPos();
    igEndGroup();

    if(!tag->deleted){
      igBeginDisabled(!verified);
      tag_wear_button(me,tag);
      igEndDisabled();
    }
    igEndChild();
    igPopID();
  }
}
// ---- the repository
enum {TAG_FILTER_ALL,TAG_FILTER_ADDABLE,TAG_FILTER_FRIENDS,TAG_FILTER_CLAN,TAG_FILTER_LIKED,TAG_FILTER_NOT_MINE,TAG_FILTERS};
enum {TAG_SORT_NEWEST,TAG_SORT_LIKED,TAG_SORT_USED,TAG_SORT_NAME,TAG_SORTS};
static const char* tag_filter_text(int filter){static const char* ids[TAG_FILTERS]={"TEXT_TAG_FILTER_ALL","TEXT_TAG_FILTER_ADDABLE","TEXT_TAG_FILTER_FRIENDS","TEXT_TAG_FILTER_CLAN","TEXT_TAG_FILTER_LIKED","TEXT_TAG_FILTER_NOT_MINE"};return LocalizeText(ids[filter]);}
static const char* tag_sort_text(int sort){static const char* ids[TAG_SORTS]={"TEXT_TAG_SORT_NEWEST","TEXT_TAG_SORT_LIKED","TEXT_TAG_SORT_USED","TEXT_TAG_SORT_NAME"};return LocalizeText(ids[sort]);}
static bool tag_matches(const social_snapshot* d,const social_snake_tag* tag){
  if(tag_filter==TAG_FILTER_ADDABLE&&!tag->can_add)return false;
  if(tag_filter==TAG_FILTER_FRIENDS&&!social_are_friends(d,d->self_id,tag->creator_id))return false;
  if(tag_filter==TAG_FILTER_CLAN&&!social_same_clan(d,d->self_id,tag->creator_id))return false;
  if(tag_filter==TAG_FILTER_LIKED&&tag->my_vote!=1)return false;
  if(tag_filter==TAG_FILTER_NOT_MINE&&tag->held)return false;
  if(!tag_search[0])return true;
  char name[160],find[32];snprintf(name,sizeof(name),"%s %s",tag->name,name_of(d,tag->creator_id));snprintf(find,sizeof(find),"%s",tag_search);
  for(char* c=name;*c;c++)*c=(char)tolower((unsigned char)*c);for(char* c=find;*c;c++)*c=(char)tolower((unsigned char)*c);
  return strstr(name,find)!=NULL;
}
static int tag_order(const void* a,const void* b){
  const social_snake_tag* x=*(const social_snake_tag* const*)a,*y=*(const social_snake_tag* const*)b;int by=0;
  if(tag_sort==TAG_SORT_LIKED)by=(y->upvotes-y->downvotes)-(x->upvotes-x->downvotes);
  else if(tag_sort==TAG_SORT_USED)by=y->users-x->users;
  else if(tag_sort==TAG_SORT_NAME){char p[32],q[32];snprintf(p,sizeof(p),"%s",x->name);snprintf(q,sizeof(q),"%s",y->name);for(char* c=p;*c;c++)*c=(char)tolower((unsigned char)*c);for(char* c=q;*c;c++)*c=(char)tolower((unsigned char)*c);by=strcmp(p,q);}
  if(by)return by;
  if(x->created_at!=y->created_at)return x->created_at>y->created_at?-1:1;
  return x->id>y->id?-1:x->id<y->id;
}
// Like and dislike with their counts; the player's own vote is the lit one.
// Like and dislike; with room given (the width they stand in), the pair is centred in it.
static void tag_vote_buttons(const social_snapshot* d,const social_snake_tag* tag,bool allowed,float room){
  char like[48],dislike[48];snprintf(like,sizeof(like),"+ %d###like",tag->upvotes);snprintf(dislike,sizeof(dislike),"- %d###dislike",tag->downvotes);
  if(room>0){ImVec2 a,b;igCalcTextSize(&a,like,NULL,true,-1);igCalcTextSize(&b,dislike,NULL,true,-1);float width=a.x+b.x+igGetStyle()->FramePadding.x*4+4;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room-width)*.5f));}
  igBeginDisabled(!allowed||!d->available);
  igPushStyleColor_Vec4(ImGuiCol_Button,tag->my_vote==1?(ImVec4){.12f,.48f,.2f,1}:(ImVec4){.14f,.17f,.2f,1});igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,1,.5f,1});
  if(igButton(like,(ImVec2){0,0})&&allowed)run((social_command){.action=SOCIAL_VOTE_TAG,.item_id=tag->id,.value=tag->my_vote==1?0:1});
  igPopStyleColor(2);if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_TAG_LIKE"));
  igSameLine(0,4);
  igPushStyleColor_Vec4(ImGuiCol_Button,tag->my_vote==-1?(ImVec4){.55f,.15f,.15f,1}:(ImVec4){.14f,.17f,.2f,1});igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.4f,.4f,1});
  if(igButton(dislike,(ImVec2){0,0})&&allowed)run((social_command){.action=SOCIAL_VOTE_TAG,.item_id=tag->id,.value=tag->my_vote==-1?0:-1});
  igPopStyleColor(2);if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_TAG_DISLIKE"));
  igEndDisabled();
}
static void tags_repository(const social_snapshot* d,const social_profile* me){
  bool verified=self_verified(d),admin=me->community_role>=2,full=tag_list_count(d)>=tag_list_limit(d);
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_TAG_REPO_HINT"));igPopTextWrapPos();
  ImVec2 room;igGetContentRegionAvail(&room);float third=(room.x-16)/3;
  igSetNextItemWidth(third);igInputTextWithHint("##tag_search",LocalizeText("TEXT_TAG_SEARCH"),tag_search,sizeof(tag_search),0,NULL,NULL);
  igSameLine(0,8);igSetNextItemWidth(third);
  if(igBeginCombo("##tag_filter",tag_filter_text(tag_filter),0)){for(int k=0;k<TAG_FILTERS;k++)if(igSelectable_Bool(tag_filter_text(k),tag_filter==k,0,(ImVec2){0,0}))tag_filter=k;igEndCombo();}
  igSameLine(0,8);igSetNextItemWidth(third);
  if(igBeginCombo("##tag_sort",tag_sort_text(tag_sort),0)){for(int k=0;k<TAG_SORTS;k++)if(igSelectable_Bool(tag_sort_text(k),tag_sort==k,0,(ImVec2){0,0}))tag_sort=k;igEndCombo();}
  // The repository: every published tag of other players. An admin is also sent the private ones, to be able to remove them.
  static const social_snake_tag* listed[SOCIAL_TAGS];int count=0;
  for(size_t i=0;i<d->tag_count;i++){const social_snake_tag* tag=&d->tags[i];if(tag->deleted||tag->pending||tag->creator_id==d->self_id||(tag->private_tag&&!admin&&!tag->held)||!tag_matches(d,tag))continue;listed[count++]=tag;}
  qsort(listed,(size_t)count,sizeof(listed[0]),tag_order);
  char found[64];snprintf(found,sizeof(found),LocalizeText("TEXT_TAG_REPO_COUNT"),count);igTextDisabled("%s",found);
  ui_social_begin_child("##tag_cards",(ImVec2){0,0},0,0);
  igGetContentRegionAvail(&room);
  // Cards side by side, as many as fit.
  const float gap=8,wanted=168;int columns=(int)((room.x+gap)/(wanted+gap));if(columns<1)columns=1;float card=(room.x-gap*(columns-1))/columns,picture=96;
  float card_height=picture+igGetTextLineHeightWithSpacing()*3+igGetFrameHeightWithSpacing()*(admin?3:2)+22;
  for(int n=0;n<count;n++){
    const social_snake_tag* tag=listed[n];
    if(n%columns)igSameLine(0,gap);
    igPushID_Int(tag->id);
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,tag->held?(ImVec4){.07f,.15f,.1f,1}:(ImVec4){.09f,.11f,.14f,1});igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);
    ui_social_begin_child("##tag_card",(ImVec2){card,card_height},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar);
    ImVec2 inner;igGetContentRegionAvail(&inner);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(inner.x-picture)*.5f));tag_picture(tag,picture);
    if(igIsItemHovered(0)){
      // A closer look: the tag on a snake, as it will hang.
      int look[3]={tag->rotation,tag->scale,tag->distance};igBeginTooltip();tag_look_preview(tag_shown_pixels(tag),look,320,34);igEndTooltip();
    }
    ImVec2 name;igCalcTextSize(&name,tag->name,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(inner.x-name.x)*.5f));igTextUnformatted(tag->name,NULL);
    // Whose it is: their handle, which opens their profile.
    {const social_profile* author=social_get_profile(d,tag->creator_id);char by[96];snprintf(by,sizeof(by),LocalizeText("TEXT__05820957"),author?author->handle:name_of(d,tag->creator_id));
      igCalcTextSize(&name,by,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(inner.x-name.x)*.5f));
      if(author){igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.7f,1,1});user_link(d,author->id,by);igPopStyleColor(1);if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);}else igTextDisabled("%s",by);}
    char users[96];snprintf(users,sizeof(users),LocalizeText("TEXT_TAG_USERS"),tag->users);igCalcTextSize(&name,users,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(inner.x-name.x)*.5f));igTextDisabled("%s",users);
    if(igIsItemHovered(0))igSetTooltip("%s: %s",LocalizeText("TEXT_TAG_WHO_CAN_ADD"),tag_access_text(tag->access,tag->private_tag));
    tag_vote_buttons(d,tag,verified,inner.x);
    if(tag->held){const char* listed=LocalizeText("TEXT_TAG_IN_LIST");igCalcTextSize(&name,listed,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(inner.x-name.x)*.5f));igAlignTextToFramePadding();igTextColored((ImVec4){.4f,1,.5f,1},"%s",listed);}
    else{
      bool allowed=verified&&tag->can_add&&!full;
      igBeginDisabled(!allowed);
      igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,1,.5f,1});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.08f,.28f,.12f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.12f,.48f,.2f,1});
      if(igButton(LocalizeLabel("TEXT_TAG_ADD"),(ImVec2){-1,0})&&allowed)run((social_command){.action=SOCIAL_ADD_TAG,.item_id=tag->id});
      igPopStyleColor(3);igEndDisabled();
      if(!allowed&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(!verified?"TEXT_TAG_VERIFY_ADD":!tag->can_add?"TEXT_TAG_NOT_FOR_YOU":"TEXT_TAG_LIST_FULL"));
    }
    if(admin){
      igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.4f,.4f,1});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.32f,.08f,.08f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.55f,.15f,.15f,1});
      if(igButton(LocalizeLabel("TEXT_TAG_ADMIN_DELETE"),(ImVec2){-1,0}))tag_ask_delete(tag->id);
      igPopStyleColor(3);
    }
    igEndChild();igPopStyleVar(1);igPopStyleColor(1);
    igPopID();
  }
  if(!count)igTextDisabled("%s",LocalizeText(tag_search[0]||tag_filter?"TEXT_TAG_REPO_NO_MATCH":"TEXT_TAG_REPO_EMPTY"));
  igEndChild();
}
// For community admins: the uploads that wait, each to approve or to deny with a reason.
static void tags_review(const social_snapshot* d){
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_TAG_REVIEW_HINT"));igPopTextWrapPos();int shown=0;
  for(size_t i=0;i<d->tag_count;i++){
    const social_snake_tag* tag=&d->tags[i];if(!tag->pending||(tag->creator_id==d->self_id&&social_get_profile(d,d->self_id)->community_role<3))continue;
    shown++;igPushID_Int(tag->id);igSeparator();
    tag_picture(tag,128);igSameLine(0,12);igBeginGroup();
    igTextUnformatted(tag->name,NULL);igTextDisabled(LocalizeText("TEXT_TAG_BY"),name_of(d,tag->creator_id));
    igTextDisabled("%s: %s",LocalizeText("TEXT_TAG_WHO_CAN_ADD"),tag_access_text(tag->access,tag->private_tag));
    if(colored_action(LocalizeLabel("TEXT_TAG_APPROVE"),true))run((social_command){.action=SOCIAL_REVIEW_TAG,.item_id=tag->id,.value=1});
    igSetNextItemWidth(240);igInputTextWithHint("##tag_deny_reason",LocalizeText("TEXT_TAG_DENY_REASON"),tag_deny_reason,sizeof(tag_deny_reason),0,NULL,NULL);
    bool reason=tag_deny_reason[strspn(tag_deny_reason," ")]!=0;
    igSameLine(0,8);igBeginDisabled(!reason);if(colored_action(LocalizeLabel("TEXT_DENY_05A2D733"),false)&&reason){run((social_command){.action=SOCIAL_REVIEW_TAG,.item_id=tag->id,.text=tag_deny_reason});tag_deny_reason[0]=0;}igEndDisabled();
    igEndGroup();
    int look[3]={tag->rotation,tag->scale,tag->distance};ImVec2 room;igGetContentRegionAvail(&room);tag_look_preview(tag_shown_pixels(tag),look,room.x,30);
    igPopID();
  }
  if(!shown)igTextDisabled("%s",LocalizeText("TEXT_TAG_REVIEW_EMPTY"));
}
// Every NTL tag as a square to click: the one worn is framed, and clicking it again takes it off.
// custom_worn: the player wears one of their own tags, which a click here takes off.
static void ntl_tag_grid(bool custom_worn){
  ntl_tags_load();int worn=custom_worn?-1:ui_ntl_tag_worn();
  if(!ntl_tag_count){igTextDisabled("%s",LocalizeText("TEXT_NTL_TAGS_MISSING"));return;}
  const float side=56,gap=6;ImVec2 room;igGetContentRegionAvail(&room);int columns=(int)((room.x+gap)/(side+gap));if(columns<1)columns=1;
  for(int i=0;i<ntl_tag_count;i++){
    if(i%columns)igSameLine(0,gap);
    igPushID_Int(i);ImVec2 pos;igGetCursorScreenPos(&pos);bool chosen=worn==ntl_tags[i].tag;
    if(igInvisibleButton("##ntl",(ImVec2){side,side},0)){
      ntl_tag_wear(chosen?-1:ntl_tags[i].tag);
      if(!chosen&&custom_worn)run((social_command){.action=SOCIAL_WEAR_TAG});
    }
    bool hovered=igIsItemHovered(0);ImDrawList* draw=igGetWindowDrawList();ImVec2 end={pos.x+side,pos.y+side};
    ImDrawList_AddRectFilled(draw,pos,end,0xff2a2622,4,0);
    draw_picture_shape(ntl_pixels+(size_t)i*TAG_PIXELS,TAG_SIDE,TAG_SIDE,pos,(ImVec2){side,side},false);
    ImDrawList_AddRect(draw,pos,end,chosen?0xff80ff66:hovered?0xffffffff:0xff4a4640,4,0,chosen?3:1);
    if(hovered){int look[3]={0,NTL_TAG_SCALE,SOCIAL_TAG_DISTANCE};igBeginTooltip();tag_look_preview(ntl_pixels+(size_t)i*TAG_PIXELS,look,300,34);igEndTooltip();}
    igPopID();
  }
}
static void tags_ntl(const social_profile* me){
  if(!ntl_tags_unlocked()){
    int state=ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_NTL_TAGS);bool waiting=ui_social_dev_feature_requested(SOCIAL_DEV_FEATURE_NTL_TAGS);
    igTextColored((ImVec4){1,.72f,.3f,1},"%s",LocalizeText("TEXT_DEVELOPER_FEATURE"));
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_NTL_TAGS_LOCKED"));
    igTextDisabled("%s",LocalizeText(state<0?"TEXT_DEVELOPER_FEATURE_SIGN_IN":waiting?"TEXT_DEVELOPER_FEATURE_WAITING":"TEXT_DEVELOPER_FEATURE_ABOUT"));igPopTextWrapPos();igSpacing();
    igBeginDisabled(state!=0||waiting);
    if(igButton(LocalizeLabel(waiting?"TEXT_ACCESS_REQUESTED":"TEXT_REQUEST_ACCESS"),(ImVec2){0,0}))ui_social_request_dev_feature(SOCIAL_DEV_FEATURE_NTL_TAGS);
    igEndDisabled();return;
  }
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_NTL_TAGS_HINT"));igPopTextWrapPos();igSpacing();
  ntl_tag_grid(me&&me->tag);
}
// Asked by a Delete button anywhere in the window; opened here so that it belongs to the window itself.
static void tag_delete_popup(const social_snapshot* d){
  if(tag_delete_request){tag_delete_request=false;igOpenPopup_Str("##delete_snake_tag",0);}
  if(!igBeginPopupModal("##delete_snake_tag",NULL,ImGuiWindowFlags_AlwaysAutoResize))return;
  const social_snake_tag* tag=social_get_tag(d,tag_delete_asked);
  if(!tag||tag->deleted){igCloseCurrentPopup();igEndPopup();return;}
  tag_picture(tag,64);igSameLine(0,12);igBeginGroup();igTextUnformatted(tag->name,NULL);
  igTextUnformatted(LocalizeText(tag->creator_id==d->self_id?"TEXT_TAG_DELETE_CONFIRM":"TEXT_TAG_ADMIN_DELETE_CONFIRM"),NULL);igEndGroup();igSpacing();
  if(colored_action(LocalizeLabel(tag->creator_id==d->self_id?"TEXT_DELETE_E2D0A549":"TEXT_TAG_ADMIN_DELETE"),false)){run((social_command){.action=SOCIAL_DELETE_TAG,.item_id=tag_delete_asked});igCloseCurrentPopup();}
  igSameLine(0,8);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
  igEndPopup();
}
// Opened from the Social tour: a short tour of the window (ui/tour.c).
static const tour_step tags_tour[]={
 {"tabs","TEXT_TOUR_TAGS_TABS","TEXT_TOUR_TAGS_TABS_BODY",{"tags.tabs"}},
 {"window","TEXT_TOUR_TAGS_WINDOW","TEXT_TOUR_TAGS_WINDOW_BODY",{"tags.window"}},
};
// A full-screen page like the Skin Repository (2026-11-23; a side window before): Back and the title at the top, the
// sections in a sidebar on the left, the section on the right
// with as many items per row as fit.
enum { TAGS_SECTION_MINE, TAGS_SECTION_SAVED, TAGS_SECTION_REPO, TAGS_SECTION_NTL, TAGS_SECTION_REVIEW };
static int tags_section=TAGS_SECTION_MINE;
static bool tags_section_item(const char* label,ImWchar icon,bool selected,float width,float tall){
  ImVec2 at;igGetCursorScreenPos(&at);
  bool clicked=igInvisibleButton(label,(ImVec2){width,tall},0),hovered=igIsItemHovered(0);ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+width,at.y+tall},selected?0xffaa3c78:hovered?0x90aa3c78:0x14ffffff,6,0);
  if(selected)ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+4,at.y+tall},0xffffaad2,6,ImDrawFlags_RoundCornersLeft);
  char glyph[5]={0};igImTextCharToUtf8(glyph,icon);float y=at.y+(tall-igGetTextLineHeight())*.5f;
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+14,y},selected?0xffffffff:0xffc8d0d8,glyph,NULL);
  const char* text=label;const char* hash=strstr(label,"##");
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+50,y},selected||hovered?0xffffffff:0xffc8d0d8,text,hash);
  if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
  return clicked;
}
static void draw_snake_tags(void){
  if(tags_open&&tour_part_done("sub_tags"))tags_open=false;
  if(!tags_open){tag_form_open=false;return;}const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);
  if(!me){tags_open=false;return;}
  ImGuiViewport* v=igGetMainViewport();igSetNextWindowPos(v->WorkPos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(v->WorkSize,ImGuiCond_Always);
  ImGuiStyle saved=ui_social_theme_begin();igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));
  char title[96];snprintf(title,sizeof(title),"%s###snake_tags_page",LocalizeText("TEXT_TAG_WINDOW"));
  bool shown=igBegin(title,NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar);
  igPopStyleVar(1);
  if(shown){
    if(!igIsPopupOpen_ID(0,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel))igBringWindowToDisplayFront(igGetCurrentWindow());
    ui_social_theme_background();
    tour_offer_sub("sub_tags",tags_tour,(int)(sizeof(tags_tour)/sizeof(tags_tour[0])),false,true);tour_target_window("tags.window");
    track_social_keyboard_focus();
    // The top: Back (and Escape) and the title, as the Skin Repository's.
    char back_label[96],back_text[80];snprintf(back_text,sizeof(back_text),"\uea38  %s",LocalizeText("TEXT_BACK_76900F1B"));snprintf(back_label,sizeof(back_label),"%s###tags_back",back_text);
    if(igButton(back_label,(ImVec2){action_width(back_text)+32,0}))tags_open=false;igSameLine(0,12);igAlignTextToFramePadding();igText("%s",LocalizeText("TEXT_TAG_WINDOW"));
    if(!ui_social_game_keyboard_captured()&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))tags_open=false;
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_TAG_WINDOW_HINT"));igPopTextWrapPos();igSeparator();
    bool admin=me->community_role>=2;if(tags_section==TAGS_SECTION_REVIEW&&!admin)tags_section=TAGS_SECTION_MINE;
    bool saved_new=!ui_settings_seen("TEXT_TAG_TAB_SAVED");
    const char* keys[]={"TEXT_TAG_TAB_MINE","TEXT_TAG_TAB_SAVED","TEXT_TAG_TAB_REPO","TEXT_TAG_TAB_NTL","TEXT_TAG_TAB_REVIEW"};
    const ImWchar icons[]={0xe9ce,0xe9d9,0xe92e,0xe9d9,0xea10};
    ImVec2 room,nav_low,nav_high;igGetContentRegionAvail(&room);
    bool dropdown=false;
#ifdef __ANDROID__
    dropdown=v->WorkSize.y>v->WorkSize.x;
#endif
    ImVec2 saved_size;igCalcTextSize(&saved_size,LocalizeText(keys[TAGS_SECTION_SAVED]),NULL,false,-1);
    const float sidebar=fmaxf(230,2*ui_social_window_padding(igGetStyle()->WindowPadding).x+saved_size.x+62+
        (saved_new?ui_settings_new_bubble_width()+8:0));
    bool nav_visible=dropdown?social_section_dropdown("##tag_sections",LocalizeText(keys[tags_section]),&nav_low,&nav_high):
        ui_social_begin_child("##tags_sidebar",(ImVec2){sidebar,room.y},ImGuiChildFlags_Borders,0);
    if(nav_visible){
      if(!dropdown)ui_settings_social_logo();
      ImVec2 nav_room;igGetContentRegionAvail(&nav_room);
      const float width=nav_room.x,button_height=igGetFrameHeight()*1.35f;
      const int button_count=admin?5:4;
      const float group_height=button_count*button_height+(button_count-1)*igGetStyle()->ItemSpacing.y;
      if(!dropdown)igSetCursorPosY(igGetCursorPosY()+fmaxf(0,(nav_room.y-group_height)*.5f));
      ImVec2 at;igGetCursorScreenPos(&at);
      int waiting=admin?tag_review_count(d):0;
      for(int section=0;section<button_count;section++){
        char label[128];const char* name=LocalizeText(keys[section]);
        if(section==TAGS_SECTION_REVIEW&&waiting)snprintf(label,sizeof(label),"%s (%d)###tag_section_%d",name,waiting,section);
        else snprintf(label,sizeof(label),"%s###tag_section_%d",name,section);
        if(tags_section_item(label,icons[section],tags_section==section,width,button_height)){
          tags_section=section;
          if(dropdown)igCloseCurrentPopup();
        }
        if(section==TAGS_SECTION_SAVED&&saved_new){
          ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);
          float tall=igGetTextLineHeight();
          ui_settings_new_bubble_for(high.x-ui_settings_new_bubble_width()-6,low.y+(high.y-low.y-tall)*.5f,tall,keys[section]);
        }
      }
      if(!dropdown){ImVec2 end;igGetCursorScreenPos(&end);tour_target_rect("tags.tabs",at,(ImVec2){at.x+width,end.y});}
    }
    if(dropdown){
      if(nav_visible)igEndCombo();
      tour_target_rect("tags.tabs",nav_low,nav_high);
      if(saved_new){float tall=igGetTextLineHeight();ui_settings_new_bubble(nav_high.x-(nav_high.y-nav_low.y)-ui_settings_new_bubble_width()-6,(nav_low.y+nav_high.y-tall)*.5f,tall);}
      igGetContentRegionAvail(&room);
    }else{igEndChild();igSameLine(0,12);}
    igPushID_Int(tags_section);
    bool visible=ui_social_begin_child("##tags_section",(ImVec2){0,room.y},ImGuiChildFlags_Borders,0);
    if(visible)switch(tags_section){
      case TAGS_SECTION_SAVED:tags_saved(d,me);ui_settings_mark_seen("TEXT_TAG_TAB_SAVED");break;
      case TAGS_SECTION_REPO:tags_repository(d,me);break;
      case TAGS_SECTION_NTL:tags_ntl(me);break;
      case TAGS_SECTION_REVIEW:tags_review(d);break;
      default:tags_mine(d,me);break;
    }
    igEndChild();
    igPopID();
    tag_delete_popup(d);
  }
  igEnd();ui_social_theme_end(saved);
  draw_tag_editor(d);
}
// In the skin editor: the player's tags (their own and their list), to pick the one their snake wears.
void ui_social_tag_picker_button(tenv* env,float width){
  const social_snapshot* d=social_service_get(&service);const social_profile* me=d->available?social_get_profile(d,d->self_id):NULL;
  // The player's own tags and list need a verified account; NTL tags need none.
  bool account=me&&me->ready&&self_verified(d);
  if(igButton(LocalizeLabel("TEXT_TAG_PICKER_BUTTON"),(ImVec2){width,0}))igOpenPopup_Str(LocalizeLabel("TEXT_TAG_PICKER"),0);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TAG_PICKER_TOOLTIP"));
  // The classic layout's way to the Tag Browser and the new Snake Tags section (the modern layout's own bubble shares the key).
  if(!ui_settings_seen("TEXT_EDITOR_SNAKE_TAGS")){ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);float tall=igGetTextLineHeight();ui_settings_new_bubble_for(high.x-ui_settings_new_bubble_width()-6,low.y+(high.y-low.y-tall)*.5f,tall,"TEXT_EDITOR_SNAKE_TAGS");}
  ImVec2 centre;ImGuiViewport_GetCenter(&centre,igGetMainViewport());igSetNextWindowPos(centre,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){560,0},ImGuiCond_Appearing);
  if(!igBeginPopupModal(LocalizeLabel("TEXT_TAG_PICKER"),NULL,ImGuiWindowFlags_NoSavedSettings))return;
  ui_settings_mark_seen("TEXT_EDITOR_SNAKE_TAGS");
  const social_snake_tag* worn=account?social_get_tag(d,me->tag):NULL;int ntl=worn?-1:ui_ntl_tag_worn();
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_TAG_PICKER_HINT"));igPopTextWrapPos();
  {int look[3]={worn?worn->rotation:0,worn?worn->scale:ntl>=0?NTL_TAG_SCALE:SOCIAL_TAG_SCALE,worn?worn->distance:SOCIAL_TAG_DISTANCE};ImVec2 room;igGetContentRegionAvail(&room);
    tag_look_preview(worn?(tag_shown_pixels(worn)):ui_ntl_tag_pixels(ntl,NULL),look,room.x,34);}
  igTextUnformatted(worn?worn->name:ntl>=0?LocalizeText("TEXT_TAG_PICKER_NTL"):LocalizeText("TEXT_TAG_PICKER_NONE"),NULL);igSpacing();
  // The same sections as the modern layout's Snake Tags: My Tags, the Tag Browser and the NTL tags.
  ui_social_begin_child("##tag_picker_list",(ImVec2){0,380},0,0);ui_social_tag_panel(env);igEndChild();
  if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){100,0}))igCloseCurrentPopup();
  igEndPopup();
}
// In a chat, under a message that carries an invitation: the tag, how many of its places are taken, and Redeem.
static void tag_invite_card(const social_snapshot* d,const social_message* message){
  const social_tag_invite* invite=tag_invite_by_id(d,message->tag_invite);const social_snake_tag* tag=invite?social_get_tag(d,invite->tag_id):NULL;
  if(!invite||!tag||tag->deleted){igTextDisabled("%s",LocalizeText("TEXT_TAG_INVITE_GONE"));return;}
  igPushID_Int(message->id);
  // A card as wide as the message's text column, like the other cards shared in a chat (clips, gifts): its background
  // goes under what is drawn first, on a splitter of its own (the window's may already be split).
  ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);float width=fmaxf(room.x-60,220),pad=8;
  static ImDrawListSplitter* splitter;if(!splitter)splitter=ImDrawListSplitter_ImDrawListSplitter();
  ImDrawList* draw=igGetWindowDrawList();ImDrawListSplitter_Split(splitter,draw,2);ImDrawListSplitter_SetCurrentChannel(splitter,draw,1);
  igSetCursorScreenPos((ImVec2){at.x+pad,at.y+pad});
  tag_picture(tag,48);
  // Pointing at the picture shows the tag as it hangs on a snake: the player's own, in the skin they have on.
  if(igIsItemHovered(0)){int look[3]={tag->rotation,tag->scale,tag->distance};igBeginTooltip();tag_look_preview(tag_shown_pixels(tag),look,320,34);igEndTooltip();}
  igSameLine(0,10);igBeginGroup();
  igTextUnformatted(tag->name,NULL);igSameLine(0,6);igTextDisabled(LocalizeText("TEXT_TAG_BY"),name_of(d,tag->creator_id));
  char used[96];snprintf(used,sizeof(used),LocalizeText("TEXT_TAG_INVITE_USED"),invite->used,invite->limit);igTextDisabled("%s",used);
  bool own=tag->creator_id==d->self_id,verified=self_verified(d),full=tag_list_count(d)>=tag_list_limit(d);
  if(own){}
  else if(tag->held)igTextColored((ImVec4){.4f,1,.5f,1},"%s",LocalizeText("TEXT_TAG_IN_LIST"));
  else if(invite->used>=invite->limit)igTextColored((ImVec4){1,.45f,.45f,1},"%s",LocalizeText("TEXT_TAG_INVITE_USED_UP"));
  else{
    bool allowed=verified&&!full;
    igBeginDisabled(!allowed);if(colored_action(LocalizeLabel("TEXT_TAG_REDEEM"),true)&&allowed)run((social_command){.action=SOCIAL_REDEEM_TAG,.item_id=invite->id});igEndDisabled();
    if(!allowed&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(!verified?"TEXT_TAG_VERIFY_ADD":"TEXT_TAG_LIST_FULL"));
  }
  igEndGroup();
  // At the bottom of the card (user, 2026-11-14): the tag hanging behind a snake in the player's current skin, across the card.
  {ImVec2 below;igGetCursorScreenPos(&below);igSetCursorScreenPos((ImVec2){at.x+pad,below.y+4});int look[3]={tag->rotation,tag->scale,tag->distance};tag_look_preview(tag_shown_pixels(tag),look,width-pad*2,26);}
  ImVec2 end;igGetItemRectMax(&end);float height=end.y-at.y+pad;ImVec2 max={at.x+width,at.y+height};
  ImDrawListSplitter_SetCurrentChannel(splitter,draw,0);bool hovered=igIsMouseHoveringRect(at,max,true);
  ImDrawList_AddRectFilled(draw,at,max,hovered?0xff3a2e24:0xff2b221b,8,0);ImDrawList_AddRect(draw,at,max,hovered?0xffffb060:0x40ffffff,8,0,1);
  ImDrawListSplitter_Merge(splitter,draw);
  igSetCursorScreenPos((ImVec2){at.x,max.y});igDummy((ImVec2){width,2});
  igPopID();
}
// ---- the skin editor's Snake Tags section, in place of the colour palette: the player's tags (theirs and their
// list), the Tag Browser of everyone's public tags (four rows, then Load More), and the NTL tags.
#define TAG_PANEL_TILE 56
#define TAG_PANEL_GAP 8
#define TAG_BROWSER_ROWS 4
// Puts the next tile of a grid of `total` in place: rows centred in the width `room` that starts at `left`.
static void tag_panel_place(int i,int total,int columns,float left,float room){
  if(i%columns){igSameLine(0,TAG_PANEL_GAP);return;}
  int row=total-i<columns?total-i:columns;float width=row*TAG_PANEL_TILE+(row-1)*TAG_PANEL_GAP;
  igSetCursorPosX(left+fmaxf(0,(room-width)*.5f));
}
// One square: the picture, framed green when worn and white under the cursor. Returns whether it was clicked.
static bool tag_panel_tile(const social_snake_tag* tag,const uint32_t* ntl,bool chosen,bool allowed){
  ImVec2 pos;igGetCursorScreenPos(&pos);const float side=TAG_PANEL_TILE;
  bool clicked=igInvisibleButton("##tag_tile",(ImVec2){side,side},0)&&allowed;
  bool hovered=igIsItemHovered(0);ImDrawList* draw=igGetWindowDrawList();ImVec2 end={pos.x+side,pos.y+side};
  if(ntl){ImDrawList_AddRectFilled(draw,pos,end,0xff2a2622,4,0);draw_picture_shape(ntl,TAG_SIDE,TAG_SIDE,pos,(ImVec2){side,side},false);}
  else tag_picture_at(tag,pos,side);
  if(!allowed)ImDrawList_AddRectFilled(draw,pos,end,0x90000000,4,0);
  if(chosen||hovered)ImDrawList_AddRect(draw,pos,end,chosen?0xff80ff66:allowed?0xffffffff:0xff6a6660,4,0,chosen?3:1);
  if(hovered&&!allowed)igSetMouseCursor(ImGuiMouseCursor_NotAllowed);
  return clicked;
}
static void tag_panel_heading(const char* key,const char* count){
  igSpacing();igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.7f,.78f,.9f,1});
  if(count){char text[128];snprintf(text,sizeof(text),"%s  %s",LocalizeText(key),count);igSeparatorText(text);}else igSeparatorText(LocalizeText(key));
  igPopStyleColor(1);
}
void ui_social_tag_panel(tenv* env){
  (void)env;const social_snapshot* d=social_service_get(&service);const social_profile* me=d->available?social_get_profile(d,d->self_id):NULL;
  bool account=me&&me->ready&&self_verified(d);static int browser_rows=TAG_BROWSER_ROWS;
  const social_snake_tag* worn=account?social_get_tag(d,me->tag):NULL;int ntl_worn_now=worn?-1:ui_ntl_tag_worn();
  ImVec2 room;igGetContentRegionAvail(&room);float left=igGetCursorPosX();
  int columns=(int)fmaxf(1,floorf((room.x+TAG_PANEL_GAP)/(TAG_PANEL_TILE+TAG_PANEL_GAP)));
  // My Tags: no tag at all first, then the player's own tags and those of their list.
  {static const social_snake_tag* mine[SOCIAL_TAGS+1];int count=0;mine[count++]=NULL;
    for(size_t i=0;account&&i<d->tag_count;i++){const social_snake_tag* t=&d->tags[i];if(!t->deleted&&!t->pending&&(t->held||t->creator_id==d->self_id))mine[count++]=t;}
    tag_panel_heading("TEXT_TAG_TAB_MINE",NULL);
    if(!account){igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_TAG_PICKER_UNAVAILABLE"));igPopTextWrapPos();}
    for(int n=0;n<count;n++){
      const social_snake_tag* tag=mine[n];tag_panel_place(n,count,columns,left,room.x);
      igPushID_Int(tag?(int)tag->id:0);bool chosen=tag?worn==tag:!worn&&ntl_worn_now<0;
      if(tag_panel_tile(tag,NULL,chosen,true)&&!chosen){ntl_tag_wear(-1);if(account&&(tag||worn))run((social_command){.action=SOCIAL_WEAR_TAG,.item_id=tag?tag->id:0});}
      if(igIsItemHovered(0)){
        if(tag){int look[3]={tag->rotation,tag->scale,tag->distance};igBeginTooltip();igTextUnformatted(tag->name,NULL);tag_look_preview(tag_shown_pixels(tag),look,300,34);igEndTooltip();}
        else igSetTooltip("%s",LocalizeText("TEXT_TAG_PICKER_NONE"));
      }
      igPopID();
    }
  }
  // Tag Browser: every public tag of other players not on the list yet. A click puts it on the list and wears it.
  {static const social_snake_tag* listed[SOCIAL_TAGS];int count=0;bool admin=me&&me->community_role>=2,full=account&&tag_list_count(d)>=tag_list_limit(d);
    for(size_t i=0;d->available&&i<d->tag_count;i++){const social_snake_tag* t=&d->tags[i];if(t->deleted||t->pending||t->creator_id==d->self_id||t->held||(t->private_tag&&!admin))continue;listed[count++]=t;}
    int saved_sort=tag_sort;tag_sort=TAG_SORT_NEWEST;qsort(listed,(size_t)count,sizeof(listed[0]),tag_order);tag_sort=saved_sort;
    char found[64];snprintf(found,sizeof(found),"(%d)",count);tag_panel_heading("TEXT_TAG_BROWSER",count?found:NULL);
    if(!count)igTextDisabled("%s",LocalizeText(d->available?"TEXT_TAG_REPO_EMPTY":"TEXT_TAG_PICKER_UNAVAILABLE"));
    int shown=count<browser_rows*columns?count:browser_rows*columns;
    for(int n=0;n<shown;n++){
      const social_snake_tag* tag=listed[n];tag_panel_place(n,shown,columns,left,room.x);igPushID_Int((int)tag->id);
      bool allowed=account&&tag->can_add&&!full;
      if(tag_panel_tile(tag,NULL,false,allowed)){run((social_command){.action=SOCIAL_ADD_TAG,.item_id=tag->id});run((social_command){.action=SOCIAL_WEAR_TAG,.item_id=tag->id});ntl_tag_wear(-1);}
      if(igIsItemHovered(0)){
        int look[3]={tag->rotation,tag->scale,tag->distance};igBeginTooltip();
        igTextUnformatted(tag->name,NULL);igSameLine(0,6);igTextDisabled(LocalizeText("TEXT_TAG_BY"),name_of(d,tag->creator_id));
        char users[96];snprintf(users,sizeof(users),LocalizeText("TEXT_TAG_USERS"),tag->users);igTextDisabled("%s",users);
        tag_look_preview(tag_shown_pixels(tag),look,300,34);
        if(allowed)igTextColored((ImVec4){.4f,1,.5f,1},"%s",LocalizeText("TEXT_TAG_BROWSER_ADD_TIP"));
        else igTextColored((ImVec4){1,.68f,.3f,1},"%s",LocalizeText(!me||!me->ready?"TEXT_TAG_PICKER_UNAVAILABLE":!account?"TEXT_TAG_VERIFY_ADD":!tag->can_add?"TEXT_TAG_NOT_FOR_YOU":"TEXT_TAG_LIST_FULL"));
        igEndTooltip();
      }
      igPopID();
    }
    if(shown<count){igSpacing();center_row(action_width(LocalizeText("TEXT_LOAD_MORE")));if(igButton(LocalizeLabel("TEXT_LOAD_MORE"),(ImVec2){0,0}))browser_rows+=TAG_BROWSER_ROWS;}
  }
  // NTL tags, for those the developers let in.
  if(ntl_tags_unlocked()){
    ntl_tags_load();tag_panel_heading("TEXT_TAG_TAB_NTL",NULL);
    if(!ntl_tag_count)igTextDisabled("%s",LocalizeText("TEXT_NTL_TAGS_MISSING"));
    for(int i=0;i<ntl_tag_count;i++){
      tag_panel_place(i,ntl_tag_count,columns,left,room.x);igPushID_Int(i+100000);const uint32_t* pixels=ntl_pixels+(size_t)i*TAG_PIXELS;
      bool chosen=!worn&&ntl_worn_now==ntl_tags[i].tag;
      if(tag_panel_tile(NULL,pixels,chosen,true)){ntl_tag_wear(chosen?-1:ntl_tags[i].tag);if(!chosen&&worn)run((social_command){.action=SOCIAL_WEAR_TAG});}
      if(igIsItemHovered(0)){int look[3]={0,NTL_TAG_SCALE,SOCIAL_TAG_DISTANCE};igBeginTooltip();tag_look_preview(pixels,look,300,34);igEndTooltip();}
      igPopID();
    }
  }
}
// The tag on its string, the icon of Snake Tags, drawn in the box from min to max.
void ui_social_tag_icon(ImDrawList* icon,ImVec2 min,ImVec2 max,ImU32 ink){
  float w=max.x-min.x,h=max.y-min.y;
  ImVec2 a={min.x+w*.2f,min.y+h*.5f},b={min.x+w*.45f,min.y+h*.26f},c={min.x+w*.82f,min.y+h*.26f},e={min.x+w*.82f,min.y+h*.74f},f={min.x+w*.45f,min.y+h*.74f};
  ImDrawList_PathLineTo(icon,a);ImDrawList_PathLineTo(icon,b);ImDrawList_PathLineTo(icon,c);ImDrawList_PathLineTo(icon,e);ImDrawList_PathLineTo(icon,f);ImDrawList_PathStroke(icon,ink,ImDrawFlags_Closed,1.6f);
  ImDrawList_AddCircleFilled(icon,(ImVec2){min.x+w*.42f,min.y+h*.5f},w*.06f,ink,0);
}
