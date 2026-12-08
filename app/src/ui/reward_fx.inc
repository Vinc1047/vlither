// Reward animations (NEXT_FEATURE_SET_3.md C1). Included by social_ui.c after gifts_ui.inc.
// - A confirmed purchase or mail claim flies its rewards from the Buy or Claim button into the backpack in the bottom-right corner
//   (into the Inventory tab button instead while the Rewards Center shows its tabs):
//   scale 1 at the button, 0.1 at the backpack, a quick fade over the last fifth, sparks trailing behind it.
// - The backpack stays 5 s after the last item lands (as long as it is hovered); clicking it opens the inventory.
// - Using VIP shows the full-screen "VIP Active!" screen in the VIP blue: light rays, glow, the diamond popping in
//   with a shine across it, rising sparkles and the time left. It closes after a few seconds or on a click.
//   With VIP levels (2026-12-05) a VIP item donates points instead: the screen says how many, and takes the diamond
//   and colour of the level they lead to ("SVIP 2 reached!" when it is a new one).
// - Claiming a daily quest flies its Scales from Claim to the tip of the daily points bar's fill instead (bar_to:
//   the points the fill reaches), and the fill grows once it lands.
// The player can turn both off (Reward animations, My Profile -> Region & Language).
// Start effects only after a successful response. Mail claims also match the announcement ID.

#define RFX_WAITING 8
#define RFX_FLIGHTS 48
#define RFX_BATCH_ITEMS 12
#define RFX_SPARKS 600
#define RFX_FLIGHT_TIME .9
#define RFX_BAG_STAY 5.0
#define RFX_VIP_TIME 3.4
typedef struct {int kind;ImWchar glyph;int medal;ImU32 color;int chest;} rfx_item; // chest: kind*8+tier of a bought chest, 0 otherwise
typedef struct {rfx_item items[RFX_BATCH_ITEMS];int count;} rfx_batch;
typedef struct {int action;social_id announcement_id;rfx_batch batch;ImVec2 from;double asked;bool vip_use;int bar_from,bar_to;} rfx_wait;
typedef struct {rfx_item item;ImVec2 from,mid;double start;float spawn;bool launched;int bar_to;} rfx_flight;
typedef struct {ImVec2 p,v;float age,life,size,drag,lift;ImVec4 c;} rfx_spark;
static rfx_wait rfx_waiting[RFX_WAITING];static int rfx_waiting_count;
static rfx_flight rfx_flights[RFX_FLIGHTS];static int rfx_flight_count;
static rfx_spark rfx_sparks[RFX_SPARKS];static int rfx_spark_count;
static struct {ImVec2 at;float r;double start;ImVec4 c;} rfx_rings[8];
static double rfx_last_time;
// The backpack: shown since a flight started, last_land the latest arrival, count the items of this round.
static struct {bool shown;double since,last_land,bounce;int count;float alpha;bool hovered;} rfx_bag;
static struct {bool on;double start,closing;int kind;time_t until;bool permanent;float spawn;int level,points,donated;bool up;} rfx_vip;
static rfx_spark rfx_vip_sparks[160];static int rfx_vip_spark_count;

static void chest_draw(ImDrawList* draw,ImVec2 c,float size,int kind,int tier,float open,float glow,float alpha,float t);
static bool reward_fx_enabled(void){return social_env&&social_env->usr->usrs.reward_fx;}
static ImVec4 rfx_color(rfx_item item){
  if(item.chest){static const ImVec4 tiers[4]={{.9f,.58f,.3f,1},{.86f,.9f,.95f,1},{1,.8f,.25f,1},{.45f,.85f,1,1}};return tiers[(item.chest%8-1)&3];}
  if(gift_vip(item.kind)||item.medal<0)return (ImVec4){.35f,.78f,1,1};
  if(item.kind)return gift_item_color(item.kind);
  ImVec4 color;igColorConvertU32ToFloat4(&color,item.color);
  return color;
}
static float rfx_rand(void){return (float)rand()/(float)RAND_MAX;}
static ImU32 rfx_u32(ImVec4 c,float a){c.w*=a<0?0:a>1?1:a;return igColorConvertFloat4ToU32(c);}
// The vertices drawn since first, faded to a of their alpha: the flying item fades as one piece.
static void rfx_fade(ImDrawList* draw,int first,float a){
  if(a>=1)return;if(a<0)a=0;
  for(int i=first;i<draw->VtxBuffer.Size;i++){ImU32 col=draw->VtxBuffer.Data[i].col;unsigned alpha=(unsigned)((col>>24&0xff)*a);draw->VtxBuffer.Data[i].col=(col&0x00ffffffu)|(alpha<<24);}
}
static ImVec2 rfx_bag_center(void){ImGuiViewport* v=igGetMainViewport();return (ImVec2){v->WorkPos.x+v->WorkSize.x-14-26,v->WorkPos.y+v->WorkSize.y-14-26};}
// The Inventory tab button drawn this frame or the last one: items fly there and no backpack is needed.
static bool rfx_to_tab(void){return rewards_inventory_tab_rect.frame>0&&igGetFrameCount()-rewards_inventory_tab_rect.frame<=1;}
static ImVec2 rfx_target(void){
  if(!rfx_to_tab())return rfx_bag_center();
  return (ImVec2){(rewards_inventory_tab_rect.lo.x+rewards_inventory_tab_rect.hi.x)*.5f,(rewards_inventory_tab_rect.lo.y+rewards_inventory_tab_rect.hi.y)*.5f};
}
static void rfx_spark_add(rfx_spark* list,int* count,int max,ImVec2 at,float speed,float life,float size,ImVec4 c){
  if(*count>=max)return;float angle=rfx_rand()*6.2831853f,v=rfx_rand()*speed;
  list[(*count)++]=(rfx_spark){at,{cosf(angle)*v,sinf(angle)*v},0,life*(.8f+rfx_rand()*.5f),size*(.6f+rfx_rand()*.6f),.96f,0,c};
}
static void rfx_ring(ImVec2 at,float r,ImVec4 c){for(int i=0;i<8;i++)if(rfx_rings[i].r<=0){rfx_rings[i].at=at;rfx_rings[i].r=r;rfx_rings[i].start=igGetTime();rfx_rings[i].c=c;return;}}

static void reward_fx_queue(int action,social_id announcement_id,const rfx_batch* batch,bool vip_use,ImVec2 from){
  if(!reward_fx_enabled()||!batch->count)return;
  if(rfx_waiting_count==RFX_WAITING){memmove(rfx_waiting,rfx_waiting+1,(RFX_WAITING-1)*sizeof(rfx_wait));rfx_waiting_count--;}
  rfx_waiting[rfx_waiting_count++]=(rfx_wait){action,announcement_id,*batch,from,igGetTime(),vip_use,0,0};
}
// The daily points bar drawn this frame or the last one, and where its fill ends at points.
static bool rfx_bar_shown(void){return quest_bar_fx.frame>0&&igGetFrameCount()-quest_bar_fx.frame<=1&&quest_bar_fx.top>0;}
static ImVec2 rfx_bar_tip(int points){return (ImVec2){quest_bar_fx.x0+(quest_bar_fx.x1-quest_bar_fx.x0)*fminf(1,(float)points/(float)quest_bar_fx.top),quest_bar_fx.y};}
static ImVec2 reward_fx_button_center(void){
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  return (ImVec2){(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f};
}
static void reward_fx_sent_at(int action,int kind,bool vip_use,ImVec2 from){
  rfx_batch batch={.items={{.kind=kind}},.count=1};
  reward_fx_queue(action,0,&batch,vip_use,from);
}
static void reward_fx_sent(int action,int kind,bool vip_use){
  reward_fx_sent_at(action,kind,vip_use,reward_fx_button_center());
}
static void reward_fx_quest_sent(int from_points,int add){
  rfx_batch batch={.items={{.kind=SOCIAL_ITEM_QUEST_POINTS}},.count=1};
  if(!reward_fx_enabled())return;
  reward_fx_queue(SOCIAL_CLAIM_QUEST,0,&batch,false,reward_fx_button_center());
  rfx_wait* w=&rfx_waiting[rfx_waiting_count-1];w->bar_from=from_points;w->bar_to=from_points+(add>0?add:0);
  // The new total may come before the answer: the fill waits for the flight (rfx_fly moves this to its landing).
  quest_bar_fx.hold_points=from_points;quest_bar_fx.hold_until=igGetTime()+3;
}
static void reward_fx_mail_sent(social_id announcement_id,const rfx_batch* batch){
  reward_fx_queue(SOCIAL_CLAIM_ANNOUNCEMENT,announcement_id,batch,false,reward_fx_button_center());
}
// The kind of a Partner Program reward (partner_terms items) as an inventory item.
static int reward_fx_partner_kind(const char* kind){return !strcmp(kind,"vip7")?SOCIAL_ITEM_VIP7:!strcmp(kind,"vip30")?SOCIAL_ITEM_VIP30:!strcmp(kind,"vipperm")?SOCIAL_ITEM_VIP_PERMANENT:SOCIAL_ITEM_QUEST_POINTS;}

static void rfx_fly(const rfx_wait* w){
  bool bar=w->bar_to>0&&rfx_bar_shown();
  ImVec2 to=bar?rfx_bar_tip(w->bar_to):rfx_target();
  ImVec2 mid={(w->from.x+to.x)*.5f+40,fminf(w->from.y,to.y)-70};
  double now=igGetTime();
  for(int i=0;i<w->batch.count&&rfx_flight_count<RFX_FLIGHTS;i++){
    double start=now+i*.085;
    rfx_flights[rfx_flight_count++]=(rfx_flight){.item=w->batch.items[i],.from=w->from,.mid=mid,.start=start,.bar_to=bar?w->bar_to:0};
    if(bar){quest_bar_fx.hold_points=w->bar_from;quest_bar_fx.hold_until=start+RFX_FLIGHT_TIME;continue;}
    rfx_bag.last_land=fmax(rfx_bag.last_land,start+RFX_FLIGHT_TIME);
  }
  if(!bar&&!rfx_bag.shown&&!rfx_to_tab()){rfx_bag.shown=true;rfx_bag.since=now;rfx_bag.count=0;}
}
static void rfx_vip_start(const social_snapshot* d,int kind){
  const social_profile* me=social_get_profile(d,d->self_id);time_t now=time(NULL);
  int days=kind==SOCIAL_ITEM_VIP7?7:kind==SOCIAL_ITEM_VIP30?30:0;
  // The snapshot is still the one from before: a running VIP is extended by the item.
  time_t base=me&&me->vip&&d->wallet.vip_until>now?d->wallet.vip_until:now;
  rfx_vip.on=true;rfx_vip.start=igGetTime();rfx_vip.closing=0;rfx_vip.kind=kind;rfx_vip.permanent=kind==SOCIAL_ITEM_VIP_PERMANENT;rfx_vip.until=base+(time_t)days*86400;rfx_vip_spark_count=0;
  rfx_vip.level=0;rfx_vip.donated=0;rfx_vip.up=false;
  // VIP levels: the item donated its points. Worked out from the snapshot before it, like the time above.
  const social_vip_level* v=&d->wallet.vip_level;
  if(v->known&&kind>=SOCIAL_ITEM_VIP7&&kind<=SOCIAL_ITEM_VIP_PERMANENT){
    static const int old[3]={60,200,1500};int k=kind-SOCIAL_ITEM_VIP7;
    rfx_vip.donated=v->pack_points[k]>0?v->pack_points[k]:old[k];rfx_vip.points=v->points+rfx_vip.donated;
    if(rfx_vip.points>v->ladder[6])rfx_vip.points=v->ladder[6];
    for(int l=1;l<=7;l++)if(rfx_vip.points>=v->ladder[l-1])rfx_vip.level=l;
    rfx_vip.up=rfx_vip.level>v->level;
    rfx_vip.permanent=rfx_vip.level>=4;rfx_vip.until=base+(time_t)v->point_time*rfx_vip.donated;
  }
}
// Match the response before starting a waiting effect.
static void reward_fx_feedback(void){
  double now=igGetTime();int keep=0;
  for(int i=0;i<rfx_waiting_count;i++)if(now-rfx_waiting[i].asked<20)rfx_waiting[keep++]=rfx_waiting[i];
  rfx_waiting_count=keep;
  for(int i=0;i<rfx_waiting_count;i++){
    if(rfx_waiting[i].action!=service.feedback_action||rfx_waiting[i].announcement_id!=service.feedback_announcement_id)continue;
    rfx_wait w=rfx_waiting[i];memmove(rfx_waiting+i,rfx_waiting+i+1,(rfx_waiting_count-i-1)*sizeof(rfx_wait));rfx_waiting_count--;
    if(service.feedback_error||!reward_fx_enabled())return;
    if(w.vip_use)rfx_vip_start(social_service_get(&service),w.batch.items[0].kind);else rfx_fly(&w);
    return;}
}

static void rfx_sparks_draw(ImDrawList* draw,rfx_spark* list,int* count,float dt){
  int keep=0;
  for(int i=0;i<*count;i++){rfx_spark* s=&list[i];s->age+=dt;if(s->age>=s->life)continue;
    s->p.x+=s->v.x*dt;s->p.y+=(s->v.y+s->lift)*dt;float drag=powf(s->drag,dt*60);s->v.x*=drag;s->v.y*=drag;
    float k=1-s->age/s->life;
    ImDrawList_AddCircleFilled(draw,s->p,s->size*k+.3f,rfx_u32(s->c,k),10);
    ImDrawList_AddCircleFilled(draw,s->p,s->size*k*.4f,rfx_u32((ImVec4){1,1,1,1},k*.8f),8);
    list[keep++]=*s;}
  *count=keep;
}
static ImVec2 rfx_bezier(ImVec2 a,ImVec2 b,ImVec2 c,float t){float u=1-t;return (ImVec2){u*u*a.x+2*u*t*b.x+t*t*c.x,u*u*a.y+2*u*t*b.y+t*t*c.y};}
// A soft round glow: rings growing fainter outwards.
static void rfx_glow(ImDrawList* draw,ImVec2 at,float r,ImVec4 c,float a){for(int k=6;k>=1;k--)ImDrawList_AddCircleFilled(draw,at,r*k/6.f,rfx_u32(c,a*.12f),32);}
static void rfx_flights_draw(ImDrawList* draw,float dt){
  ImVec2 to_default=rfx_target();bool tab=rfx_to_tab();double now=igGetTime();int keep=0;
  for(int i=0;i<rfx_flight_count;i++){
    rfx_flight* f=&rfx_flights[i];
    if(now<f->start){rfx_flights[keep++]=*f;continue;}
    // Bound for the bar: its tip as drawn now (the window may scroll); the bar gone, the flight goes too.
    bool bar=f->bar_to>0;ImVec2 to=bar?rfx_bar_tip(f->bar_to):to_default;
    if(bar&&!rfx_bar_shown())continue;
    float t=fminf(1,(float)((now-f->start)/RFX_FLIGHT_TIME));
    ImVec4 c=rfx_color(f->item);
    if(!f->launched){
      f->launched=true;
      for(int j=0;j<18;j++)rfx_spark_add(rfx_sparks,&rfx_spark_count,RFX_SPARKS,f->from,180,.5f,3.2f,c);
      rfx_ring(f->from,34,c);
    }
    // Slow at the button, fast at the backpack.
    float e=t*t*(3-2*t)*.35f+t*t*.65f;ImVec2 at=rfx_bezier(f->from,f->mid,to,e);float scale=1+(.1f-1)*e,alpha=t<.8f?1:1-(t-.8f)/.2f;
    for(f->spawn+=dt*180;f->spawn>=1;f->spawn-=1)if(alpha>.05f){ImVec2 p={at.x+(rfx_rand()-.5f)*10*scale,at.y+(rfx_rand()-.5f)*10*scale};rfx_spark_add(rfx_sparks,&rfx_spark_count,RFX_SPARKS,p,30,.5f,2.6f*fmaxf(.4f,scale),c);}
    float side=40*scale;rfx_glow(draw,at,side,c,alpha*.9f);
    int first=draw->VtxBuffer.Size;
    ImVec2 corner={at.x-side*.5f,at.y-side*.5f};
    if(f->item.chest)chest_draw(draw,at,side*1.3f,f->item.chest/8,f->item.chest%8,0,.2f,1,(float)now);
    else if(gift_vip(f->item.kind)||f->item.medal<0)draw_vip_badge_on(draw,corner,side);
    else if(f->item.kind)gift_item_picture_on(draw,corner,side,f->item.kind,NULL,false);
    else if(f->item.glyph){
      char glyph[5];emoji_utf8(f->item.glyph,glyph);float size=side*.65f;ImVec2 extent;
      ImFont_CalcTextSizeA(&extent,igGetFont(),size,FLT_MAX,0,glyph,NULL,NULL);
      ImDrawList_AddText_FontPtr(draw,igGetFont(),size,(ImVec2){at.x-extent.x*.5f,at.y-extent.y*.5f},f->item.color,glyph,NULL,0,NULL);
    }else achievement_medal_on(draw,corner,side,f->item.medal,false);
    rfx_fade(draw,first,alpha);
    if(t>=1&&bar){rfx_ring(to,22,c);for(int n=0;n<14;n++)rfx_spark_add(rfx_sparks,&rfx_spark_count,RFX_SPARKS,to,110,.4f,2.4f,c);continue;}
    if(t>=1&&tab){rfx_ring(to,30,c);for(int n=0;n<10;n++)rfx_spark_add(rfx_sparks,&rfx_spark_count,RFX_SPARKS,to,90,.38f,2.4f,c);continue;}
    if(t>=1){if(!rfx_bag.shown){rfx_bag.shown=true;rfx_bag.since=now;rfx_bag.count=0;}rfx_bag.count++;rfx_bag.bounce=now;rfx_bag.last_land=fmax(rfx_bag.last_land,now);rfx_ring(to,40,c);for(int n=0;n<10;n++)rfx_spark_add(rfx_sparks,&rfx_spark_count,RFX_SPARKS,to,90,.38f,2.4f,c);continue;}
    rfx_flights[keep++]=*f;}
  rfx_flight_count=keep;
}
static void rfx_rings_draw(ImDrawList* draw){
  double now=igGetTime();
  for(int i=0;i<8;i++){if(rfx_rings[i].r<=0)continue;float k=(float)((now-rfx_rings[i].start)/.38);if(k>=1){rfx_rings[i].r=0;continue;}
    ImDrawList_AddCircle(draw,rfx_rings[i].at,rfx_rings[i].r*(.3f+k),rfx_u32(rfx_rings[i].c,1-k),32,3*(1-k)+.5f);}
}
// The backpack's look, shared with the title screen's Inventory button: a dark blue tile, its outline lit on hover,
// and the Inventory tab's own icon.
static void rfx_bag_tile(ImDrawList* draw,ImVec2 center,float half,bool lit,float a){
  float round=half*10/21;
  ImDrawList_AddRectFilled(draw,(ImVec2){center.x-half,center.y-half},(ImVec2){center.x+half,center.y+half},rfx_u32((ImVec4){.075f,.16f,.29f,.94f},a),round,0);
  ImDrawList_AddRect(draw,(ImVec2){center.x-half,center.y-half},(ImVec2){center.x+half,center.y+half},rfx_u32(lit?(ImVec4){.56f,.84f,1,1}:(ImVec4){.17f,.35f,.55f,1},a),round,0,1.5f);
  char glyph[5];emoji_utf8(0xe95c,glyph);float size=half*24/21;ImVec2 text;ImFont_CalcTextSizeA(&text,igGetFont(),size,FLT_MAX,0,glyph,NULL,NULL);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),size,(ImVec2){center.x-text.x*.5f,center.y-text.y*.5f},rfx_u32((ImVec4){.56f,.84f,1,1},a),glyph,NULL,0,NULL);
}
// The backpack: a window of its own so it can be hovered and clicked, above the other windows.
static void rfx_bag_draw(float dt){
  if(!rfx_bag.shown)return;
  double now=igGetTime();
  bool flying=rfx_flight_count>0,stay=flying||rfx_bag.hovered||now-rfx_bag.last_land<RFX_BAG_STAY;
  float target=stay?1:0;rfx_bag.alpha+=(target-rfx_bag.alpha)*fminf(1,dt*(stay?12:5));
  if(!stay&&rfx_bag.alpha<.02f){rfx_bag.shown=false;rfx_bag.alpha=0;rfx_bag.hovered=false;return;}
  ImVec2 center=rfx_bag_center();const float side=52;
  igSetNextWindowPos((ImVec2){center.x-side*.5f,center.y-side*.5f},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){side,side},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){0,0});igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize,0);
  if(igBegin("##reward_fx_backpack",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoMove)){
    igBringWindowToDisplayFront(igGetCurrentWindow());
    bool clicked=igInvisibleButton("##backpack",(ImVec2){side,side},0);rfx_bag.hovered=igIsItemHovered(0);
    // Drawn over everything: the window is only for the hover and the click, and would clip the count bubble.
    ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(igGetMainViewport());float a=rfx_bag.alpha;
    float b=(float)((now-rfx_bag.bounce)/.26),scale=b>=0&&b<1?1+.22f*sinf(b*3.14159f):1;float half=21*scale;
    bool lit=rfx_bag.hovered||(b>=0&&b<1);
    rfx_bag_tile(draw,center,half,lit,a);
    if(rfx_bag.count>0){char n[12];snprintf(n,sizeof(n),"%d",rfx_bag.count);float fs=igGetFontSize()*.75f;ImVec2 ts;ImFont_CalcTextSizeA(&ts,igGetFont(),fs,FLT_MAX,0,n,NULL,NULL);
      ImVec2 c={center.x+half-3,center.y-half+3};float r=fmaxf(ts.x*.5f+4,fs*.62f);
      ImDrawList_AddCircleFilled(draw,c,r,rfx_u32((ImVec4){.9f,.28f,.3f,1},a),20);ImDrawList_AddText_FontPtr(draw,igGetFont(),fs,(ImVec2){c.x-ts.x*.5f,c.y-ts.y*.5f},rfx_u32((ImVec4){1,1,1,1},a),n,NULL,0,NULL);}
    if(rfx_bag.hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_REWARD_FX_BAG_TIP"));}
    if(clicked){social_open=true;rewards_open(REWARDS_TAB_INVENTORY);rfx_bag.shown=false;rfx_bag.alpha=0;rfx_bag.hovered=false;}
  }
  igEnd();igPopStyleVar(2);
}
// The part of a convex polygon on the side of the line a->b where the cross product is positive.
static int rfx_clip(const ImVec2* in,int n,ImVec2 a,ImVec2 b,ImVec2* out){
  int m=0;
  for(int i=0;i<n;i++){ImVec2 p=in[i],q=in[(i+1)%n];float dp=(b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x),dq=(b.x-a.x)*(q.y-a.y)-(b.y-a.y)*(q.x-a.x);
    if(dp>=0)out[m++]=p;
    if((dp>=0)!=(dq>=0)){float t=dp/(dp-dq);out[m++]=(ImVec2){p.x+(q.x-p.x)*t,p.y+(q.y-p.y)*t};}}
  return m;
}
static float rfx_back_out(float t){const float s=1.9f;t-=1;return t*t*((s+1)*t+s)+1;}
static void rfx_text(ImDrawList* draw,float size,ImVec2 center,ImU32 color,const char* text,float glow){
  ImVec2 extent;ImFont_CalcTextSizeA(&extent,igGetFont(),size,FLT_MAX,0,text,NULL,NULL);ImVec2 at={roundf(center.x-extent.x*.5f),roundf(center.y-extent.y*.5f)};
  if(glow>0)for(int k=0;k<12;k++){float angle=k*.5235988f,r=size*.08f;ImDrawList_AddText_FontPtr(draw,igGetFont(),size,(ImVec2){at.x+cosf(angle)*r,at.y+sinf(angle)*r},rfx_u32((ImVec4){.35f,.78f,1,1},glow*.16f),text,NULL,0,NULL);}
  ImDrawList_AddText_FontPtr(draw,igGetFont(),size,at,color,text,NULL,0,NULL);
}
// "VIP Active!": a full-screen window, so a click anywhere closes it and nothing under it takes the click.
static void rfx_vip_draw(float dt){
  if(!rfx_vip.on)return;
  double now=igGetTime();float t=(float)(now-rfx_vip.start);
  if(!rfx_vip.closing&&t>RFX_VIP_TIME)rfx_vip.closing=now;
  float out=rfx_vip.closing?(float)((now-rfx_vip.closing)/.35):0;if(out>=1){rfx_vip.on=false;return;}
  ImGuiViewport* v=igGetMainViewport();
  igSetNextWindowPos(v->Pos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(v->Size,ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){0,0});igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize,0);
  if(igBegin("##reward_fx_vip",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoMove)){
    igBringWindowToDisplayFront(igGetCurrentWindow());
    if(igInvisibleButton("##vip_close",v->Size,0)&&t>.4f&&!rfx_vip.closing)rfx_vip.closing=now;
    ImDrawList* draw=igGetWindowDrawList();ImVec4 blue={.35f,.78f,1,1};
    // The colour of the level reached; "blue" stays the name for whatever the screen is tinted in.
    ImVec4 light={.55f,.86f,1,1},spark={.63f,.88f,1,1},title_color={.9f,.97f,1,1},sub={.56f,.84f,1,1};
    if(rfx_vip.level){igColorConvertU32ToFloat4(&blue,ui_social_vip_level_color(rfx_vip.level));
      light=(ImVec4){blue.x*.6f+.4f,blue.y*.6f+.4f,blue.z*.6f+.4f,1};spark=light;title_color=(ImVec4){blue.x*.3f+.7f,blue.y*.3f+.7f,blue.z*.3f+.7f,1};sub=light;}
    float fade=fminf(1,t/.25f)*(1-out),W=v->Size.x,H=v->Size.y;ImVec2 c={v->Pos.x+W*.5f,v->Pos.y+H*.5f-6};float u=fminf(1,fminf(W,H)/520);
    ImDrawList_AddRectFilled(draw,v->Pos,(ImVec2){v->Pos.x+W,v->Pos.y+H},rfx_u32((ImVec4){.01f,.03f,.09f,1},.78f*fade),0,0);
    // The band behind the "used" line, fading out to both sides.
    float band=fminf(1,fmaxf(0,(t-.15f)/.25f))*(1-out),by=c.y-128*u;
    ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){v->Pos.x,by},(ImVec2){c.x,by+38*u},rfx_u32(blue,0),rfx_u32(blue,.35f*band),rfx_u32(blue,.35f*band),rfx_u32(blue,0));
    ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){c.x,by},(ImVec2){v->Pos.x+W,by+38*u},rfx_u32(blue,.35f*band),rfx_u32(blue,0),rfx_u32(blue,0),rfx_u32(blue,.35f*band));
    // Light rays turning slowly around the diamond, fading towards their ends.
    float rays=fminf(1,t/.5f)*(1-out);ImVec2 gc={c.x,c.y-10*u},uv;igGetFontTexUvWhitePixel(&uv);
    for(int i=0;i<14;i++){float angle=t/2.6f+i*.448799f,length=260*u,w=20*u;ImVec2 dir={sinf(angle),-cosf(angle)},side={-dir.y,dir.x};
      ImDrawList_PrimReserve(draw,3,3);unsigned first=draw->_VtxCurrentIdx;
      ImDrawList_PrimWriteVtx(draw,gc,uv,rfx_u32(blue,.32f*rays));
      ImDrawList_PrimWriteVtx(draw,(ImVec2){gc.x+dir.x*length-side.x*w,gc.y+dir.y*length-side.y*w},uv,rfx_u32(blue,0));
      ImDrawList_PrimWriteVtx(draw,(ImVec2){gc.x+dir.x*length+side.x*w,gc.y+dir.y*length+side.y*w},uv,rfx_u32(blue,0));
      ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)first);ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)(first+1));ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)(first+2));}
    float pulse=.85f+.15f*sinf(t/.18f);rfx_glow(draw,gc,150*u*pulse,light,rays*.9f);
    // Sparkles rising around it.
    for(rfx_vip.spawn+=dt*36;rfx_vip.spawn>=1;rfx_vip.spawn-=1)if(!rfx_vip.closing&&rfx_vip_spark_count<160){rfx_spark s={{c.x+(rfx_rand()-.5f)*300*u,c.y+90*u},{0,-(30+rfx_rand()*60)*u},0,1.4f+rfx_rand()*.9f,1+rfx_rand()*2.2f,1,0,spark};rfx_vip_sparks[rfx_vip_spark_count++]=s;}
    {int keep=0;for(int i=0;i<rfx_vip_spark_count;i++){rfx_spark* s=&rfx_vip_sparks[i];s->age+=dt;if(s->age>=s->life)continue;s->p.y+=s->v.y*dt;float k=sinf(3.14159f*s->age/s->life)*(1-out);ImDrawList_AddCircleFilled(draw,s->p,s->size,rfx_u32(s->c,k),8);rfx_vip_sparks[keep++]=*s;}rfx_vip_spark_count=keep;}
    // The diamond pops in (overshooting a little) and floats; a shine sweeps across it.
    float pop=t<.45f?fmaxf(0,rfx_back_out(fminf(1,t/.45f))):1,side=92*u*pop,gy=gc.y-4*u+sinf(t/.4f)*3*u;
    {int first=draw->VtxBuffer.Size;if(rfx_vip.level)ui_social_vip_gem(draw,c.x-side*.5f,gy-side*.5f,side,rfx_vip.level);else draw_vip_badge_on(draw,(ImVec2){c.x-side*.5f,gy-side*.5f},side);rfx_fade(draw,first,fade);}
    float sweep=(t-.7f)/.65f;
    if(sweep>0&&sweep<1&&side>0){
      #define GEM(gx,gy_) (ImVec2){c.x-side*.5f+side*(gx),gy-side*.5f+side*(gy_)}
      ImVec2 gem[5]={GEM(.27f,.14f),GEM(.73f,.14f),GEM(.97f,.42f),GEM(.5f,.94f),GEM(.03f,.42f)};
      #undef GEM
      float x=c.x-side*.75f+sweep*side*1.5f,w=side*.18f,lean=side*.35f;
      ImVec2 one[12],two[12];int n=rfx_clip(gem,5,(ImVec2){x-w+lean,gy-side},(ImVec2){x-w-lean,gy+side},one);
      n=rfx_clip(one,n,(ImVec2){x+w-lean,gy+side},(ImVec2){x+w+lean,gy-side},two);
      if(n>=3)ImDrawList_AddConvexPolyFilled(draw,two,n,rfx_u32((ImVec4){1,1,1,1},.7f*fade*sinf(3.14159f*sweep)));
    }
    // The texts: "30 days VIP used!" on the band, the title popping in, the time left under it.
    char line[96],head[96];
    if(rfx_vip.level)snprintf(line,sizeof(line),LocalizeText("TEXT_REWARD_FX_VIP_DONATED"),rfx_vip.donated);
    else if(rfx_vip.permanent)snprintf(line,sizeof(line),"%s",LocalizeText("TEXT_REWARD_FX_VIP_USED_PERMANENT"));
    else snprintf(line,sizeof(line),LocalizeText("TEXT_REWARD_FX_VIP_USED"),rfx_vip.kind==SOCIAL_ITEM_VIP7?7:30);
    rfx_text(draw,17*fmaxf(u,.8f),(ImVec2){c.x,by+19*u},rfx_u32((ImVec4){1,1,1,1},band),line,0);
    float title=fminf(1,fmaxf(0,(t-.3f)/.35f)),grow=1+.6f*(1-rfx_back_out(title));
    if(!rfx_vip.level)snprintf(head,sizeof(head),"%s",LocalizeText("TEXT_REWARD_FX_VIP_ACTIVE"));
    else if(rfx_vip.up)snprintf(head,sizeof(head),LocalizeText("TEXT_REWARD_FX_VIP_REACHED"),ui_social_vip_level_name(rfx_vip.level));
    else snprintf(head,sizeof(head),"%s",ui_social_vip_level_name(rfx_vip.level));
    rfx_text(draw,40*fmaxf(u,.8f)*grow,(ImVec2){c.x,c.y+78*u},rfx_u32(title_color,title*(1-out)),head,title*(1-out));
    char left[96];
    if(rfx_vip.level&&rfx_vip.level<7&&rfx_vip.permanent){const social_vip_level* v=&social_service_get(&service)->wallet.vip_level;{char a[16],b[16];snprintf(left,sizeof(left),LocalizeText("TEXT_REWARD_FX_VIP_POINTS"),ui_dotted(rfx_vip.points,a,sizeof(a)),ui_dotted(v->ladder[rfx_vip.level],b,sizeof(b)));}}
    else if(rfx_vip.permanent)snprintf(left,sizeof(left),"%s",LocalizeText("TEXT_REWARD_FX_VIP_FOREVER"));
    else{long long s=(long long)(rfx_vip.until-time(NULL));if(s<0)s=0;char clock[40];snprintf(clock,sizeof(clock),"%lldd %02lld:%02lld:%02lld",s/86400,s%86400/3600,s%3600/60,s%60);snprintf(left,sizeof(left),LocalizeText("TEXT_REWARD_FX_VIP_LEFT"),clock);}
    rfx_text(draw,15*fmaxf(u,.8f),(ImVec2){c.x,c.y+112*u},rfx_u32(sub,title*(1-out)),left,0);
    rfx_text(draw,igGetFontSize()*.85f,(ImVec2){c.x,v->Pos.y+H-18},rfx_u32((ImVec4){.78f,.84f,.92f,1},.7f*title*(1-out)),LocalizeText("TEXT_REWARD_FX_CLOSE"),0);
  }
  igEnd();igPopStyleVar(2);
}
// Every frame, over everything else (social_ui.c render_toasts_body).
static void reward_fx_draw(void){
  double now=igGetTime();float dt=rfx_last_time>0?(float)(now-rfx_last_time):0;rfx_last_time=now;if(dt>.05f)dt=.05f;
  if(!reward_fx_enabled()){rfx_flight_count=rfx_spark_count=0;rfx_bag.shown=false;rfx_vip.on=false;return;}
  rfx_bag_draw(dt);
  if(rfx_flight_count||rfx_spark_count||rfx_bag.shown){ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(igGetMainViewport());rfx_flights_draw(draw,dt);rfx_sparks_draw(draw,rfx_sparks,&rfx_spark_count,dt);rfx_rings_draw(draw);}
  rfx_vip_draw(dt);
}
