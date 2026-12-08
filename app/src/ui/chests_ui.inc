/*
 * File:   app/src/ui/chests_ui.inc
 * Author: Vinc1047
 * Added:  2026-11-29
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - Chests (backend chests.go): six kinds in four tiers, bought in the store, held in the inventory, opened here.
 *  - Included by store_ui.inc (after reward_fx.inc): uses rfx_* helpers and gift_item_picture_on.
 *  - The opening plays every chest in turn; a click skips to the summary. The real rewards come with the snapshot
 *    (wallet.chest_open.seq goes up); until then the first chest keeps shaking.
 *  - Ultra rare (rarity 4) is one more snake tag slot. VIP chests give level passes instead (2026-12-06): Legendary a
 *    VIP 2 Pass, Ultra rare a VIP 3 Pass, Mythic (rarity 5, VIP chests only) an SVIP Pass. Older backends send no
 *    vip_legendary/vip_mythic: Legendary stays folded into Epic there.
 *    Scale chests also have an 800 Scales jackpot as a second Ultra rare (chest_jackpot, per 100000 hits).
 *  - The store shows all kinds on one page (chest_store_page), a section per kind with compact tier cards.
 *    The cards carry no buttons (2026-12-08): a click opens chest_store_details in the store's right column.
 *  - Bought chests fly into the inventory (reward_fx.inc), no popup.
 *  - chest_default_info mirrors the backend tables for the Chest Lab, which rolls locally and gives nothing.
 *  - A shared opening (chat card) replays through the same chest_fx with replay set: nothing is asked or given.
 *  - Shared chest artwork is centered vertically beside the chat card's details and actions.
 *  - Daily buy limits per tier and the free Bronze draw come from the wallet; older backends send no limits (all 0).
 *  - Locked tiers replace Buy with Reset Limit, which asks first (chest_reset_popup). The popup reads the price and
 *    the day end from the newest snapshot every frame, so a quote from before midnight UTC is never sent.
 *  - The "just for fun" notice shows once (seen key CHESTS_NOTICE, no New bubble) on the first store or inventory visit.
 *  - NEXT_FEATURE_SET_4 section 3 (2026-12-06): Buy shows the price, x5/x10 toggles, Open for Free on Bronze, the
 *    emblem on the body, the guaranteed counter, the near-miss tile (chest_fx.tease, display only), Recent Winners
 *    and Choice crates (chest_choice_body, backend chest_extras.go).
 *  - The VIP daily reward (backend vip_daily.go) plays here too: chest_fx_begin_daily, a VIP chest with up to 5
 *    squares that all hit, Scales and decorations on the strip. Not shareable (chat cards have no square count).
 */

#define CHEST_PICK(kind,tier) (30000+(kind)*10+(tier))
#define CHEST_RESET_KEY "STORE_CHEST_LIMIT_RESET"
// Choice crates (SOCIAL_CHEST_CHOICE) pick as kind 7, next to the six shop kinds.
static bool chest_pick(int id){return id>30010&&id<30000+SOCIAL_CHEST_CHOICE*10+5;}
static int chest_pick_kind(int id){return (id-30000)/10;}
static int chest_pick_tier(int id){return (id-30000)%10;}

static const social_chest_info chest_default_info={.known=true,.rolls={1,2,3,3},
  .odds={{700,240,50,10},{550,320,110,20},{400,380,180,40},{250,400,270,80}},
  .pack_odds={{760,200,35,5},{620,290,75,15},{480,360,135,25},{330,420,200,50}},
  .floor={0,0,0,0},.hit={450,580,680,820},.ultra={5,10,20,40},.vip_ultra={2,4,8,15},.vip_legendary={2,4,8,15},.vip_mythic={5,10,20,40},.coin_jackpot={5,10,20,40},.coin_hit={340,440,515,640},.jackpot_scales=800,.coins={{5,12},{15,30},{40,80},{150,300}},.vip_points=10};
static const social_chest_info* chest_info(const social_snapshot* d){return d->wallet.chest_info.known?&d->wallet.chest_info:&chest_default_info;}
static const int* chest_odds(const social_chest_info* c,int kind,int tier){
  if(kind==SOCIAL_CHEST_PACK)return c->pack_odds[tier-1];
  if(kind!=SOCIAL_CHEST_VIP)return c->odds[tier-1];
  // VIP chests: a small Legendary (a VIP 2 Pass), the rest of it Epic (backend chestTierOdds).
  static int v[4][4];const int* o=c->odds[tier-1];int leg=c->vip_legendary[tier-1];if(leg>o[2]+o[3])leg=o[2]+o[3];
  v[tier-1][0]=o[0];v[tier-1][1]=o[1];v[tier-1][2]=o[2]+o[3]-leg;v[tier-1][3]=leg;return v[tier-1];
}
// Per 10000 squares that hit: the Ultra rare, a tag slot (a VIP 3 Pass in VIP chests).
static int chest_ultra(const social_chest_info* c,int kind,int tier){
  if(kind!=SOCIAL_CHEST_VIP)return c->ultra[tier-1];
  return c->vip_ultra[tier-1]?c->vip_ultra[tier-1]:chest_default_info.vip_ultra[tier-1];
}
// Per mille a square lands on an item: Scale chests have their own, lower (backend chestCoinHit).
static int chest_hit(const social_chest_info* c,int kind,int tier){int h=kind==SOCIAL_CHEST_COIN&&c->coin_hit[tier-1]?c->coin_hit[tier-1]:c->hit[tier-1];return h?h:1000;}
// Scale chests' jackpot, per 100000 squares that hit (0 elsewhere and on older backends), checked before the tag slot.
static int chest_jackpot(const social_chest_info* c,int kind,int tier){return kind==SOCIAL_CHEST_COIN&&c->jackpot_scales>0?c->coin_jackpot[tier-1]:0;}
static int chest_ultra_item(int kind){return kind==SOCIAL_CHEST_VIP?SOCIAL_ITEM_VIP_PASS+3:SOCIAL_ITEM_TAG_SLOT;}
// VIP chests' Mythic, an SVIP Pass, per 100000 squares that hit (0 elsewhere and on older backends), checked first.
#define CHEST_MYTHIC 5
#define CHEST_MYTHIC_ITEM (SOCIAL_ITEM_VIP_PASS+4)
static int chest_mythic(const social_chest_info* c,int kind,int tier){return kind==SOCIAL_CHEST_VIP?c->vip_mythic[tier-1]:0;}

static const char* chest_tier_name(int tier){static const char* const n[4]={"Bronze","Silver","Gold","Diamond"};return LocalizeLegacyText(n[(tier-1)&3]);}
static const char* chest_kind_name(int kind){if(kind==SOCIAL_CHEST_CHOICE)return LocalizeText("TEXT_CHOICE_CRATE");static const char* const n[SOCIAL_CHEST_KINDS]={"VIP Chest","Scale Chest","Avatar Chest","Card Chest","Profile Chest","Pack Chest"};return LocalizeLegacyText(n[kind>=1&&kind<=SOCIAL_CHEST_KINDS?kind-1:0]);}
static void chest_title(int kind,int tier,char* out,size_t size){snprintf(out,size,"%s %s",chest_tier_name(tier),chest_kind_name(kind));}
// Rarity 4, Ultra rare: one more snake tag slot, from any chest (backend chestUltra).
#define CHEST_RARITIES 6
static const char* chest_rarity_name(int r){static const char* const n[CHEST_RARITIES]={"Common","Rare","Epic","Legendary","Ultra rare","Mythic"};return LocalizeLegacyText(n[r>=0&&r<CHEST_RARITIES?r:0]);}
static ImVec4 chest_rarity_color(int r){static const ImVec4 c[CHEST_RARITIES]={{.72f,.76f,.8f,1},{.31f,.64f,1,1},{.72f,.42f,1,1},{1,.69f,.18f,1},{1,.3f,.45f,1},{.3f,.95f,1,1}};return c[r>=0&&r<CHEST_RARITIES?r:0];}
// Tooltips with room around their text.
static void chest_tooltip_begin(void){igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){12,10});igBeginTooltip();}
static void chest_tooltip_end(void){igEndTooltip();igPopStyleVar(1);}
static void chest_tip(const char* fmt,...){va_list args;va_start(args,fmt);chest_tooltip_begin();igTextV(fmt,args);chest_tooltip_end();va_end(args);}
// Metal, its light and dark, and the body, per tier.
typedef struct {ImVec4 metal,light,dark,body,body_dark;} chest_look;
static chest_look chest_tier_look(int tier){
  static const chest_look looks[4]={
    {{.80f,.50f,.20f,1},{.96f,.70f,.42f,1},{.48f,.27f,.10f,1},{.48f,.29f,.14f,1},{.30f,.17f,.08f,1}},
    {{.79f,.83f,.87f,1},{.97f,.98f,1,1},{.45f,.50f,.56f,1},{.36f,.24f,.15f,1},{.22f,.14f,.08f,1}},
    {{1,.81f,.25f,1},{1,.95f,.62f,1},{.66f,.45f,.06f,1},{.45f,.11f,.15f,1},{.27f,.05f,.08f,1}},
    {{.56f,.94f,1,1},{.9f,1,1,1},{.22f,.56f,.78f,1},{.10f,.16f,.32f,1},{.05f,.08f,.18f,1}}};
  return looks[(tier-1)&3];
}
static ImVec4 chest_mix(ImVec4 a,ImVec4 b,float t){return (ImVec4){a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t};}
static ImVec2 chest_rot(ImVec2 p,ImVec2 pivot,float angle){float c=cosf(angle),s=sinf(angle);ImVec2 d={p.x-pivot.x,p.y-pivot.y};return (ImVec2){pivot.x+d.x*c-d.y*s,pivot.y+d.x*s+d.y*c};}

// The kind's emblem, a small picture centred on at.
static ImVec4 chest_kind_color(int kind){static const ImVec4 c[SOCIAL_CHEST_CHOICE]={{.62f,.36f,1,1},{1,.78f,.25f,1},{.35f,.7f,1,1},{.36f,.86f,.6f,1},{1,.45f,.7f,1},{1,.55f,.25f,1},{.3f,.95f,.8f,1}};return c[kind>=1&&kind<=SOCIAL_CHEST_CHOICE?kind-1:0];}
static void chest_emblem(ImDrawList* draw,ImVec2 at,float r,int kind,ImU32 ink,float a){
  ImVec4 kc=chest_kind_color(kind);
  ImDrawList_AddCircleFilled(draw,at,r,rfx_u32((ImVec4){kc.x*.35f,kc.y*.35f,kc.z*.35f,1},.9f*a),24);ImDrawList_AddCircle(draw,at,r,ink,24,1.5f);
  ImDrawList_AddCircle(draw,at,r*.86f,rfx_u32(kc,.8f*a),24,1.2f);
  float s=r*.62f;
  switch(kind){
    case SOCIAL_CHEST_VIP:{int first=draw->VtxBuffer.Size;draw_vip_badge_on(draw,(ImVec2){at.x-s,at.y-s},s*2);rfx_fade(draw,first,a);break;}
    case SOCIAL_CHEST_COIN:ImDrawList_AddCircleFilled(draw,at,s,rfx_u32((ImVec4){1,.82f,.3f,1},a),20);ImDrawList_AddCircle(draw,at,s*.68f,rfx_u32((ImVec4){.7f,.5f,.1f,1},a),20,1.5f);break;
    case SOCIAL_CHEST_AVATAR:ink=rfx_u32(chest_mix(kc,(ImVec4){1,1,1,1},.5f),a);ImDrawList_AddCircleFilled(draw,(ImVec2){at.x,at.y-s*.3f},s*.42f,ink,16);ImDrawList_PathArcTo(draw,(ImVec2){at.x,at.y+s*.75f},s*.75f,3.14159f,6.28318f,16);ImDrawList_PathFillConvex(draw,ink);break;
    case SOCIAL_CHEST_CARD:ink=rfx_u32(chest_mix(kc,(ImVec4){1,1,1,1},.5f),a);ImDrawList_AddRect(draw,(ImVec2){at.x-s,at.y-s*.6f},(ImVec2){at.x+s,at.y+s*.6f},ink,2,0,1.5f);ImDrawList_AddCircleFilled(draw,(ImVec2){at.x-s*.5f,at.y},s*.25f,ink,10);ImDrawList_AddLine(draw,(ImVec2){at.x-s*.1f,at.y-s*.15f},(ImVec2){at.x+s*.7f,at.y-s*.15f},ink,1.5f);ImDrawList_AddLine(draw,(ImVec2){at.x-s*.1f,at.y+s*.2f},(ImVec2){at.x+s*.45f,at.y+s*.2f},ink,1.5f);break;
    case SOCIAL_CHEST_CHOICE:{ink=rfx_u32(chest_mix(kc,(ImVec4){1,1,1,1},.5f),a);ImVec2 tick[3]={{at.x-s*.6f,at.y},{at.x-s*.15f,at.y+s*.5f},{at.x+s*.65f,at.y-s*.5f}};ImDrawList_AddPolyline(draw,tick,3,ink,0,s*.3f);break;}
    case SOCIAL_CHEST_PROFILE:ink=rfx_u32(chest_mix(kc,(ImVec4){1,1,1,1},.5f),a);ImDrawList_AddRect(draw,(ImVec2){at.x-s*.75f,at.y-s},(ImVec2){at.x+s*.75f,at.y+s},ink,2,0,1.5f);ImDrawList_AddCircleFilled(draw,(ImVec2){at.x,at.y-s*.3f},s*.3f,ink,10);ImDrawList_AddLine(draw,(ImVec2){at.x-s*.4f,at.y+s*.35f},(ImVec2){at.x+s*.4f,at.y+s*.35f},ink,1.5f);break;
    default:ink=rfx_u32(chest_mix(kc,(ImVec4){1,1,1,1},.4f),a);for(int i=0;i<4;i++){float x=at.x+(i%2?.08f:-.86f)*s,y=at.y+(i/2?.08f:-.86f)*s;ImDrawList_AddRectFilled(draw,(ImVec2){x,y},(ImVec2){x+s*.78f,y+s*.78f},ink,2,0);}
  }
}

// A chest, its middle at c and size wide. open 0 shut .. 1 lid thrown back; glow lights it from inside.
// Better tiers carry more on them: rivets from Silver, a gem lock and an aura from Gold, crystals and sparkles on Diamond.
static void chest_draw(ImDrawList* draw,ImVec2 c,float size,int kind,int tier,float open,float glow,float alpha,float t){
  if(size<4||alpha<=0)return;
  chest_look L=chest_tier_look(tier);
  float w=size,h=size*.42f,lid_h=size*.3f,x0=c.x-w*.5f,x1=c.x+w*.5f,seam=c.y-h*.15f,bottom=seam+h;
  ImU32 metal=rfx_u32(L.metal,alpha),light=rfx_u32(L.light,alpha),dark=rfx_u32(L.dark,alpha);
  // The aura of the better tiers, and the floor shadow.
  if(tier>=3)rfx_glow(draw,(ImVec2){c.x,c.y},size*(.62f+.04f*sinf(t*2.2f)),L.metal,alpha*(tier==4?.3f:.18f));
  ImDrawList_AddRectFilled(draw,(ImVec2){x0+w*.08f,bottom-size*.02f},(ImVec2){x1-w*.08f,bottom+size*.05f},rfx_u32((ImVec4){0,0,0,1},.35f*alpha),size*.05f,0);
  // The light from inside, before the lid is drawn over it.
  if(open>0||glow>0){float g=fmaxf(glow,open);rfx_glow(draw,(ImVec2){c.x,seam},size*(.4f+.5f*open),chest_mix(L.light,(ImVec4){1,1,1,1},.4f),alpha*g);}
  // The body: wood (or royal cloth, or crystal) with a darker bottom, the metal frame and straps.
  ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){x0,seam},(ImVec2){x1,bottom},rfx_u32(L.body,alpha),rfx_u32(L.body,alpha),rfx_u32(L.body_dark,alpha),rfx_u32(L.body_dark,alpha));
  if(tier<=2)for(int k=1;k<4;k++){float y=seam+h*k/4.f;ImDrawList_AddLine(draw,(ImVec2){x0+2,y},(ImVec2){x1-2,y},rfx_u32(L.body_dark,alpha*.8f),1);}
  if(tier==4)for(int k=0;k<5;k++){float x=x0+w*(.1f+.2f*k);ImDrawList_AddTriangleFilled(draw,(ImVec2){x,seam+2},(ImVec2){x+w*.1f,bottom-2},(ImVec2){x-w*.06f,bottom-2},rfx_u32((ImVec4){.6f,.9f,1,1},alpha*.12f));}
  float band=size*.045f;
  ImDrawList_AddRect(draw,(ImVec2){x0,seam},(ImVec2){x1,bottom},metal,size*.03f,0,band*.8f);
  ImDrawList_AddRectFilled(draw,(ImVec2){x0,bottom-band},(ImVec2){x1,bottom},dark,0,0);
  for(int k=0;k<2;k++){float x=k?x1-w*.2f:x0+w*.14f;ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){x,seam},(ImVec2){x+w*.06f,bottom},light,metal,metal,dark);}
  if(tier>=2)for(int k=0;k<2;k++)for(int r=0;r<3;r++){float x=(k?x1-w*.17f:x0+w*.17f),y=seam+h*(.22f+.28f*r);ImDrawList_AddCircleFilled(draw,(ImVec2){x,y},size*.012f,light,8);}
  // Open: the dark inside along the top of the body, lit from below.
  if(open>0){float m=h*.16f*fminf(1,open*2);ImVec2 a={x0+band,seam-m*.2f},b={x1-band,seam+m};
    ImDrawList_AddRectFilledMultiColor(draw,a,b,rfx_u32(L.body_dark,alpha),rfx_u32(L.body_dark,alpha),rfx_u32(chest_mix(L.light,(ImVec4){1,1,1,1},.3f),alpha*.9f*glow),rfx_u32(chest_mix(L.light,(ImVec4){1,1,1,1},.3f),alpha*.9f*glow));}
  // The lid: a dome turning back about its back-left hinge as it opens.
  ImVec2 pts[20];int n=0;ImVec2 hinge={x0,seam};float angle=-open*1.9f,lift=open*size*.06f;
  for(int i=0;i<=16;i++){float a=3.14159f+3.14159f*i/16.f;pts[n++]=(ImVec2){c.x+cosf(a)*w*.5f,seam+sinf(a)*lid_h};}
  for(int i=0;i<n;i++){pts[i]=chest_rot(pts[i],hinge,angle);pts[i].y-=lift;}
  // Seen from below once it is past upright: darker.
  ImVec4 lid=open>.5f?L.body_dark:L.body;
  ImDrawList_AddConvexPolyFilled(draw,pts,n,rfx_u32(lid,alpha));
  ImDrawList_AddPolyline(draw,pts,n,metal,ImDrawFlags_Closed,band*.8f);
  // Straps over the lid, in line with those on the body.
  for(int k=0;k<2;k++){float x=k?x1-w*.17f:x0+w*.17f,dx=x-c.x;float top=seam-sqrtf(fmaxf(0,1-(dx*dx)/(w*w*.25f)))*lid_h;
    ImVec2 a=chest_rot((ImVec2){x,seam},hinge,angle),b=chest_rot((ImVec2){x,top},hinge,angle);a.y-=lift;b.y-=lift;ImDrawList_AddLine(draw,a,b,metal,w*.06f);}
  ImVec2 rim0=chest_rot((ImVec2){x0,seam},hinge,angle),rim1=chest_rot((ImVec2){x1,seam},hinge,angle);rim0.y-=lift;rim1.y-=lift;
  ImDrawList_AddLine(draw,rim0,rim1,light,band);
  if(tier==4)for(int k=0;k<3;k++){ImVec2 a=chest_rot((ImVec2){c.x+(k-1)*w*.18f,seam-lid_h*.15f},hinge,angle),b=chest_rot((ImVec2){c.x+(k-1)*w*.1f,seam-lid_h*.85f},hinge,angle);a.y-=lift;b.y-=lift;ImDrawList_AddLine(draw,a,b,rfx_u32(L.light,alpha*.5f),1);}
  // The kind's emblem, centred on the lower half of the body (S4, 2026-12-06).
  chest_emblem(draw,(ImVec2){c.x,seam+h*.56f},size*.105f,kind,light,alpha);
  // The lock on the seam: a gem on Gold and Diamond.
  if(open<.2f){float lw=size*.09f;ImVec2 lo={c.x-lw*.5f,seam-lw*.35f},hi={c.x+lw*.5f,seam+lw*.75f};
    ImDrawList_AddRectFilled(draw,lo,hi,metal,lw*.2f,0);ImDrawList_AddRect(draw,lo,hi,dark,lw*.2f,0,1);
    if(tier>=3){ImVec4 gem=tier==4?(ImVec4){.85f,1,1,1}:(ImVec4){1,.2f,.3f,1};ImVec2 g={c.x,seam+lw*.2f};ImVec2 q[4]={{g.x,g.y-lw*.32f},{g.x+lw*.26f,g.y},{g.x,g.y+lw*.32f},{g.x-lw*.26f,g.y}};ImDrawList_AddConvexPolyFilled(draw,q,4,rfx_u32(gem,alpha));}
    else ImDrawList_AddCircleFilled(draw,(ImVec2){c.x,seam+lw*.2f},lw*.12f,dark,8);}
  // Diamond: corner crystals and twinkles going round.
  if(tier==4){for(int k=0;k<2;k++){float x=k?x1:x0;ImVec2 q[4]={{x,bottom-size*.09f},{x+size*.035f,bottom-size*.045f},{x,bottom},{x-size*.035f,bottom-size*.045f}};ImDrawList_AddConvexPolyFilled(draw,q,4,light);}
    for(int k=0;k<5;k++){float a=t*1.3f+k*1.2566f,r=size*(.6f+.06f*sinf(t*3+k));ImVec2 p={c.x+cosf(a)*r,c.y+sinf(a)*r*.45f};float s=size*.018f*(.6f+.4f*sinf(t*5+k*2));
      ImDrawList_AddLine(draw,(ImVec2){p.x-s*2,p.y},(ImVec2){p.x+s*2,p.y},rfx_u32((ImVec4){1,1,1,1},alpha*.8f),1.2f);ImDrawList_AddLine(draw,(ImVec2){p.x,p.y-s*2},(ImVec2){p.x,p.y+s*2},rfx_u32((ImVec4){1,1,1,1},alpha*.8f),1.2f);}}
  // Gold: a sweep of light now and then.
  if(tier==3){float s=fmodf(t*.45f,1.f)*2-0.5f;if(s>0&&s<1){float x=x0+w*s;ImDrawList_AddQuadFilled(draw,(ImVec2){x,seam+2},(ImVec2){x+w*.06f,seam+2},(ImVec2){x-w*.02f,bottom-2},(ImVec2){x-w*.08f,bottom-2},rfx_u32((ImVec4){1,1,.85f,1},alpha*.28f*sinf(3.14159f*s)));}}
}

// One reward's picture in the square at..at+side.
static void chest_reward_icon(const social_snapshot* d,ImDrawList* draw,ImVec2 at,float side,const social_chest_reward* x,float alpha){
  if(side<16||alpha<=0)return; // decoration samples size their text from the box: too small and it is 0
  ImVec4 rc=chest_rarity_color(x->rarity);ImVec2 end={at.x+side,at.y+side};
  ImDrawList_AddRectFilledMultiColor(draw,at,end,rfx_u32((ImVec4){rc.x*.35f,rc.y*.35f,rc.z*.35f,1},alpha),rfx_u32((ImVec4){rc.x*.35f,rc.y*.35f,rc.z*.35f,1},alpha),rfx_u32((ImVec4){.06f,.07f,.09f,1},alpha),rfx_u32((ImVec4){.06f,.07f,.09f,1},alpha));
  ImDrawList_AddRect(draw,at,end,rfx_u32(rc,alpha),6,0,x->rarity>=2?2.f:1.2f);
  float pad=side*.12f;ImVec2 lo={at.x+pad,at.y+pad},hi={end.x-pad,end.y-pad};
  const social_decoration* deco=decoration_item(x->kind)?decoration_find(d,x->kind):NULL;
  const social_decoration_pack* pack=NULL;for(size_t i=0;!deco&&i<d->decoration_pack_count;i++)if(d->decoration_packs[i].id==x->kind)pack=&d->decoration_packs[i];
  int first=draw->VtxBuffer.Size;
  if(deco){float hh=(hi.x-lo.x)*.62f;ImVec2 a={lo.x,lo.y+(hi.y-lo.y-hh)*.5f},b={hi.x,a.y+hh};ImDrawList_AddRectFilled(draw,a,b,0xff281c18,4,0);decoration_sample(draw,a,b,deco->id,deco->category,deco->variant,deco->palette);}
  else if(pack){int shown=0;float g=2,cw=(hi.x-lo.x-g)*.5f;for(int k=0;k<4;k++){const social_decoration* y=pack->items[k]?decoration_find(d,pack->items[k]):NULL;if(!y)continue;ImVec2 a={lo.x+(shown%2)*(cw+g),lo.y+(shown/2)*(cw+g)};ImDrawList_AddRectFilled(draw,a,(ImVec2){a.x+cw,a.y+cw},0xff281c18,3,0);decoration_sample(draw,a,(ImVec2){a.x+cw,a.y+cw},y->id,y->category,y->variant,y->palette);shown++;}}
  else gift_item_picture_on(draw,lo,hi.x-lo.x,x->kind,NULL,false);
  rfx_fade(draw,first,alpha);
  if(x->amount>1||x->kind==SOCIAL_ITEM_QUEST_POINTS){char n[16];snprintf(n,sizeof(n),"%d",x->amount);float fs=fmaxf(10,side*.24f);ImVec2 ts;ImFont_CalcTextSizeA(&ts,igGetFont(),fs,FLT_MAX,0,n,NULL,NULL);
    ImVec2 bmax={end.x-3,end.y-3},bmin={bmax.x-ts.x-6,bmax.y-ts.y-1};ImDrawList_AddRectFilled(draw,bmin,bmax,rfx_u32((ImVec4){0,0,0,1},.7f*alpha),3,0);ImDrawList_AddText_FontPtr(draw,igGetFont(),fs,(ImVec2){bmin.x+3,bmin.y},rfx_u32((ImVec4){1,1,1,1},alpha),n,NULL,0,NULL);}
}
static void chest_reward_name(const social_snapshot* d,const social_chest_reward* x,char* out,size_t size){
  const social_decoration* deco=decoration_item(x->kind)?decoration_find(d,x->kind):NULL;
  if(deco){snprintf(out,size,"%s (%s)",deco->name,decoration_category(deco->category));return;}
  for(size_t i=0;i<d->decoration_pack_count;i++)if(d->decoration_packs[i].id==x->kind){snprintf(out,size,"%s (%s)",d->decoration_packs[i].name,LocalizeLegacyText("Pack"));return;}
  if(x->kind==SOCIAL_ITEM_QUEST_POINTS){char dn[24];snprintf(out,size,"%s %s%s",ui_dotted(x->amount,dn,sizeof(dn)),LocalizeLegacyText("Scales"),x->dup?LocalizeLegacyText(" (duplicate decoration)"):"");return;}
  snprintf(out,size,"%s",gift_item_name(x->kind));
}

// The Chest Lab's offline roll: the same tables and pools as the backend (chests.go chestPools, fillPools).
static int chest_lab_pool(const social_snapshot* d,int kind,int rarity,int* out,int max){
  if(kind==SOCIAL_CHEST_VIP){static const int v[4]={SOCIAL_ITEM_QUEST_POINTS,SOCIAL_ITEM_VIP7,SOCIAL_ITEM_VIP30,SOCIAL_ITEM_VIP_PASS+2};out[0]=v[rarity];return 1;}
  if(kind==SOCIAL_CHEST_COIN){out[0]=SOCIAL_ITEM_QUEST_POINTS;return 1;}
  int category=kind==SOCIAL_CHEST_AVATAR?1:kind==SOCIAL_CHEST_CARD?2:kind==SOCIAL_CHEST_PROFILE?4:0;
  // Decorations (or packs for Epic and Legendary pack rolls), cheapest first, cut in quarters (halves for packs).
  static int ids[1024],prices[1024],tiers[1024];int n=0;bool packs=kind==SOCIAL_CHEST_PACK&&rarity>=2,tiered=!packs;
  if(packs)for(size_t i=0;i<d->decoration_pack_count&&n<1024;i++){if(d->decoration_packs[i].price>0){ids[n]=d->decoration_packs[i].id;prices[n++]=d->decoration_packs[i].price;}}
  else for(size_t i=0;i<d->decoration_count&&n<1024;i++){const social_decoration* x=&d->decorations[i];if(!x->available||x->price<=0||x->requirement||(category&&x->category!=category))continue;ids[n]=x->id;tiers[n]=x->tier;tiered&=x->tier>=1&&x->tier<=4;prices[n++]=x->price;}
  for(int i=1;i<n;i++)for(int j=i;j>0&&prices[j-1]>prices[j];j--){int t=prices[j];prices[j]=prices[j-1];prices[j-1]=t;t=ids[j];ids[j]=ids[j-1];ids[j-1]=t;t=tiers[j];tiers[j]=tiers[j-1];tiers[j-1]=t;}
  if(!n)return 0;
  int parts=kind==SOCIAL_CHEST_PACK?2:4,part=kind==SOCIAL_CHEST_PACK?rarity%2:rarity;
  // A tiered catalog: each tier is its rarity (Pack chests: Common, then the rest), the nearest one when empty.
  if(tiered){for(int k=0;k<parts;k++)for(int side=0;side<2;side++){int p=side?part+k:part-k;if(p<0||p>=parts||(side&&!k))continue;int m=0;
      for(int i=0;i<n&&m<max;i++){int g=parts==2?(tiers[i]>1):tiers[i]-1;if(g==p)out[m++]=ids[i];}
      if(m)return m;}}
  // Too few for every rarity: the nearest one that has some, as the backend does.
  for(int k=0;k<parts;k++){int p=part-k>=0?part-k:part+k;if(p>=parts)continue;int a=p*n/parts,b=(p+1)*n/parts;if(b>a){int m=0;for(int i=a;i<b&&m<max;i++)out[m++]=ids[i];return m;}
    p=part+k;if(p<parts){a=p*n/parts;b=(p+1)*n/parts;if(b>a){int m=0;for(int i=a;i<b&&m<max;i++)out[m++]=ids[i];return m;}}}
  int m=0;for(int i=0;i<n&&m<max;i++)out[m++]=ids[i];return m;
}
static void chest_lab_roll(const social_snapshot* d,int kind,int tier,int count,social_chest_open* o){
  const social_chest_info* info=chest_info(d);const int* odds=chest_odds(info,kind,tier);int hit=chest_hit(info,kind,tier);
  memset(o,0,sizeof(*o));o->kind=kind;o->tier=tier;o->count=count;
  static int pool[1024];
  for(int c=0;c<count;c++)for(int roll=0;roll<info->rolls[tier-1]&&o->item_count<SOCIAL_CHEST_ITEMS;roll++){
    social_chest_reward* x=&o->items[o->item_count++];
    if(rand()%1000>=hit){*x=(social_chest_reward){.chest=c,.miss=true};continue;}
    if(((unsigned)rand()<<15^(unsigned)rand())%100000<(unsigned)chest_mythic(info,kind,tier)){*x=(social_chest_reward){.kind=CHEST_MYTHIC_ITEM,.amount=1,.rarity=CHEST_MYTHIC,.chest=c};continue;}
    if(((unsigned)rand()<<15^(unsigned)rand())%100000<(unsigned)chest_jackpot(info,kind,tier)){*x=(social_chest_reward){.kind=SOCIAL_ITEM_QUEST_POINTS,.amount=info->jackpot_scales,.rarity=4,.chest=c};continue;}
    if(rand()%10000<chest_ultra(info,kind,tier)){*x=(social_chest_reward){.kind=chest_ultra_item(kind),.amount=1,.rarity=4,.chest=c};continue;}
    int floor=roll==info->rolls[tier-1]-1?info->floor[tier-1]:0,total=0;for(int r=floor;r<4;r++)total+=odds[r];
    int pick=total>0?rand()%total:0,rarity=3;for(int r=floor;r<4;r++){if(pick<odds[r]){rarity=r;break;}pick-=odds[r];}
    int n=chest_lab_pool(d,kind,rarity,pool,1024);if(!n){pool[0]=SOCIAL_ITEM_QUEST_POINTS;n=1;}
    *x=(social_chest_reward){.kind=pool[rand()%n],.amount=1,.rarity=rarity,.chest=c};
    if(kind==SOCIAL_CHEST_VIP&&x->kind==SOCIAL_ITEM_QUEST_POINTS)x->amount=info->vip_points;
    if(kind==SOCIAL_CHEST_COIN){int lo=info->coins[rarity][0],hi=info->coins[rarity][1];x->amount=lo+(hi>lo?(rand()%((hi-lo)/5+1))*5:0);if(x->amount>hi)x->amount=hi;}
  }
}

// The opening (2026-11-29): the chest drops in and opens, a strip of 17 items slides right fast and slows down, and
// what stops in the outlined squares in the middle (one per roll, up to three) is won, or nothing. It plays once
// for the first chest, however many are opened; the summary then lists everything. A click skips to the summary.
#define CHEST_STRIP 17
#define CHEST_SPIN_SPEED 32.f // items a second at full speed
static struct {
  bool on,lab,waiting,summary,stopping,landed;int kind,tier,count,from_seq;double asked,summary_at,last,start,ts,landed_at;
  bool replay;char who[64]; // a shared opening played again, and whose it was
  float ps,pend,ease; // where the strip was when it began to slow, where it stops, and how far the slow-down is (0-1)
  social_chest_open result;
  int pool[4][64],pool_n[4]; // what the strip shows besides the results
  rfx_spark sparks[400];int spark_count;
  int daily,daily_squares; // the VIP daily chest: its level and squares, 0 for any other chest
  bool tease; // S8: a Legendary drawn just past the squares; display only
} chest_fx;
// Squares on the strip: the tier's (up to 3), or the daily chest's (up to 5).
static int chest_fx_squares(const social_snapshot* d){
  int n=chest_fx.daily?(chest_fx.result.squares>0?chest_fx.result.squares:chest_fx.daily_squares):chest_info(d)->rolls[chest_fx.tier-1];
  int most=chest_fx.daily?5:3;return n<1?1:n>most?most:n;
}
static void chest_fx_begin(const social_snapshot* d,int kind,int tier,int count,bool lab){
  memset(&chest_fx.result,0,sizeof(chest_fx.result));chest_fx.daily=chest_fx.daily_squares=0;
  chest_fx.on=true;chest_fx.lab=lab;chest_fx.replay=false;chest_fx.kind=kind;chest_fx.tier=tier;chest_fx.count=count;chest_fx.asked=chest_fx.start=igGetTime();chest_fx.summary=false;chest_fx.spark_count=0;
  chest_fx.stopping=chest_fx.landed=false;chest_fx.from_seq=d->wallet.chest_open.seq;chest_fx.waiting=!lab;
  // About 1 in 8 Bronze to Gold openings [Claude default]. The result is the server's; only the neighbour tile changes.
  chest_fx.tease=tier<=3&&rand()%8==0;
  for(int r=0;r<4;r++)chest_fx.pool_n[r]=chest_lab_pool(d,kind,r,chest_fx.pool[r],64);
  if(lab)chest_lab_roll(d,kind,tier,count,&chest_fx.result);
  // Reward animations turned off: straight to the rewards.
  if(!reward_fx_enabled()&&!chest_fx.waiting){chest_fx.summary=true;chest_fx.summary_at=igGetTime();}
}
static void chest_fx_title(char* out,size_t size){
  if(chest_fx.daily)snprintf(out,size,LocalizeText("TEXT_VIP_DAILY_CHEST"),ui_social_vip_level_name(chest_fx.daily));
  else chest_title(chest_fx.kind,chest_fx.tier,out,size);
}
// The VIP daily chest of a level, claimed now: the strip shows Scales and decorations while the server rolls it.
static int chest_daily_tier(int squares){return squares>=5?4:squares>=3?3:squares<1?1:squares;}
static void chest_fx_begin_daily(const social_snapshot* d,int level,int squares){
  chest_fx_begin(d,SOCIAL_CHEST_VIP,chest_daily_tier(squares),1,false);
  chest_fx.daily=level;chest_fx.daily_squares=squares;chest_fx.tease=false;
  chest_fx.pool[0][0]=chest_fx.pool[1][0]=SOCIAL_ITEM_QUEST_POINTS;chest_fx.pool_n[0]=chest_fx.pool_n[1]=1;
  chest_fx.pool_n[2]=chest_lab_pool(d,SOCIAL_CHEST_AVATAR,1,chest_fx.pool[2],64);chest_fx.pool_n[3]=chest_lab_pool(d,SOCIAL_CHEST_AVATAR,3,chest_fx.pool[3],64);
  for(int r=2;r<4;r++)if(!chest_fx.pool_n[r]){chest_fx.pool[r][0]=SOCIAL_ITEM_QUEST_POINTS;chest_fx.pool_n[r]=1;}
}
// Plays a shared opening again: the same strip stop and the same list.
static void chest_fx_replay(const social_snapshot* d,const social_chest_open* o,const char* who){
  chest_fx_begin(d,o->kind,o->tier,o->count,true);
  chest_fx.result=*o;chest_fx.lab=false;chest_fx.replay=true;snprintf(chest_fx.who,sizeof(chest_fx.who),"%s",who?who:"");
}
static void chest_open_request(const social_snapshot* d,int kind,int tier,int count){
  if(count<1)return;if(count>50)count=50;
  if(run((social_command){.action=SOCIAL_OPEN_CHEST,.item_id=(social_id)kind,.value=tier,.duration_seconds=count}))chest_fx_begin(d,kind,tier,count,false);
}
// Errors from the backend end the waiting opening.
static void chest_feedback(void){
  if((service.feedback_action==SOCIAL_OPEN_CHEST||service.feedback_action==SOCIAL_FREE_CHEST||service.feedback_action==SOCIAL_VIP_DAILY)&&service.feedback_error&&chest_fx.on&&chest_fx.waiting)chest_fx.on=false;
}
static void chest_spark_burst(ImVec2 at,float u,ImVec4 c,int n){
  for(int i=0;i<n&&chest_fx.spark_count<400;i++){float a=rfx_rand()*6.28318f,s=(120+rfx_rand()*380)*u;
    chest_fx.sparks[chest_fx.spark_count++]=(rfx_spark){at,{cosf(a)*s,sinf(a)*s-140*u},0,.6f+rfx_rand()*.9f,1.2f+rfx_rand()*2.4f*u,.93f,220*u,rfx_rand()<.35f?(ImVec4){1,1,1,1}:c};}
}
// The first chest's result in square k (NULL before the rewards are here).
static const social_chest_reward* chest_fx_result(int k){int n=0;for(int i=0;i<chest_fx.result.item_count;i++)if(chest_fx.result.items[i].chest==0){if(n==k)return &chest_fx.result.items[i];n++;}return NULL;}
// What the strip shows at position i: an item of the chest's kind, or nothing.
static unsigned chest_hash(int a,int b,int c){unsigned h=(unsigned)a*73856093u^(unsigned)b*19349663u^(unsigned)c*83492791u;h^=h>>13;h*=0x5bd1e995u;h^=h>>15;return h;}
static social_chest_reward chest_filler(int i){
  unsigned h=chest_hash(chest_fx.kind*7+1,chest_fx.tier+3,i);social_chest_reward x={0};
  if(h%100<34&&!chest_fx.daily){x.miss=true;return x;}
  if((h>>24)%70==0&&!chest_fx.daily){x.kind=chest_ultra_item(chest_fx.kind);x.amount=1;x.rarity=4;
    // Scale chests tease their jackpot now and then too.
    if(chest_fx.kind==SOCIAL_CHEST_COIN&&(h>>4)&1){x.kind=SOCIAL_ITEM_QUEST_POINTS;x.amount=chest_info(social_service_get(&service))->jackpot_scales;if(x.amount<=0)x.amount=800;}
    // and VIP chests their SVIP Pass.
    if(chest_fx.kind==SOCIAL_CHEST_VIP&&(h>>4)%3==0){x.kind=CHEST_MYTHIC_ITEM;x.rarity=CHEST_MYTHIC;}
    return x;}
  unsigned w=(h>>8)%100;int rarity=w<50?0:w<78?1:w<93?2:3;
  while(rarity>0&&!chest_fx.pool_n[rarity])rarity--;
  if(!chest_fx.pool_n[rarity]){x.miss=true;return x;}
  x.rarity=rarity;x.kind=chest_fx.pool[rarity][(h>>16)%chest_fx.pool_n[rarity]];x.amount=1;
  const social_chest_info* info=chest_info(social_service_get(&service));
  if(chest_fx.kind==SOCIAL_CHEST_COIN)x.amount=info->coins[rarity][(h>>20)&1];
  if(chest_fx.kind==SOCIAL_CHEST_VIP&&x.kind==SOCIAL_ITEM_QUEST_POINTS)x.amount=info->vip_points;
  if(chest_fx.daily&&x.kind==SOCIAL_ITEM_QUEST_POINTS){const social_vip_level* v=&social_service_get(&service)->wallet.vip_level;int k=chest_fx.daily-1;
    x.amount=v->daily_scales[k][rarity>0]>0?v->daily_scales[k][rarity>0]:1+rarity*2;}
  return x;
}
// The near-miss tile, unless the first chest already won a Legendary or better.
static bool chest_tease_item(const social_snapshot* d,int squares,social_chest_reward* out){
  for(int k=0;k<squares;k++){const social_chest_reward* r=chest_fx_result(k);if(r&&!r->miss&&r->rarity>=3)return false;}
  social_chest_reward x={.amount=1,.rarity=3};
  if(!chest_fx.pool_n[3]){x.kind=chest_ultra_item(chest_fx.kind);x.rarity=4;}
  else x.kind=chest_fx.pool[3][chest_hash(chest_fx.kind,chest_fx.tier,chest_fx.from_seq)%chest_fx.pool_n[3]];
  if(chest_fx.kind==SOCIAL_CHEST_COIN&&x.rarity==3)x.amount=chest_info(d)->coins[3][1];
  *out=x;return true;
}
// An empty slot: a dim dash.
static void chest_blank(ImDrawList* draw,ImVec2 c,float side,float a){
  ImDrawList_AddRectFilled(draw,(ImVec2){c.x-side*.5f,c.y-side*.5f},(ImVec2){c.x+side*.5f,c.y+side*.5f},rfx_u32((ImVec4){.1f,.1f,.12f,1},a),6,0);
  ImDrawList_AddLine(draw,(ImVec2){c.x-side*.2f,c.y},(ImVec2){c.x+side*.2f,c.y},rfx_u32((ImVec4){.45f,.48f,.52f,1},a),side*.06f);
}

static void chest_share_open_result(int kind,int tier,int count);
static void chest_fx_summary(const social_snapshot* d,ImDrawList* draw,ImVec2 vp,ImVec2 vs,float u){
  float t=(float)(igGetTime()-chest_fx.summary_at),in=fminf(1,t/.3f);
  // Only what was won; the misses are counted in the line under the title.
  static int won[SOCIAL_CHEST_ITEMS];int n=0;for(int i=0;i<chest_fx.result.item_count;i++)if(!chest_fx.result.items[i].miss)won[n++]=i;
  const int per_row=10;
  float side=fminf(64,fmaxf(40,(vs.x-120)/per_row-8)),gap=8;int columns=n<per_row?(n?n:1):per_row,rows=n?(n+per_row-1)/per_row:1;
  float grid_w=columns*side+(columns-1)*gap,grid_h=rows*(side+gap);
  float head=110,foot=104,max_grid=vs.y-head-foot-80;float shown_h=fminf(grid_h,max_grid);
  float pw=fmaxf(grid_w+64,460),ph=head+shown_h+foot;ImVec2 lo={vp.x+(vs.x-pw)*.5f,vp.y+(vs.y-ph)*.5f},hi={lo.x+pw,lo.y+ph};
  chest_look L=chest_tier_look(chest_fx.tier);
  rfx_glow(draw,(ImVec2){(lo.x+hi.x)*.5f,lo.y+40},220*u,L.metal,.16f*in);
  ImDrawList_AddRectFilled(draw,lo,hi,rfx_u32((ImVec4){.05f,.06f,.08f,1},.94f*in),14,0);ImDrawList_AddRect(draw,lo,hi,rfx_u32(L.metal,.7f*in),14,0,2);
  chest_draw(draw,(ImVec2){lo.x+50,lo.y+62},56,chest_fx.kind,chest_fx.tier,.35f,.5f,in,(float)igGetTime());
  char title[128],line[200];chest_fx_title(title,sizeof(title));
  snprintf(line,sizeof(line),LocalizeLegacyText("%d x %s: %d of %d squares hit"),chest_fx.count,title,n,chest_fx.result.item_count);
  ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
  char heading[128];if(chest_fx.replay&&chest_fx.who[0])snprintf(heading,sizeof(heading),LocalizeLegacyText(n?"%s's rewards":"No luck for %s"),chest_fx.who);
  else snprintf(heading,sizeof(heading),"%s",LocalizeLegacyText(n?"Your rewards":"No luck this time"));
  ImDrawList_AddText_FontPtr(draw,bold?bold:igGetFont(),igGetFontSize()*1.6f,(ImVec2){lo.x+96,lo.y+22},rfx_u32((ImVec4){1,.9f,.5f,1},in),heading,NULL,0,NULL);
  ImDrawList_AddText_Vec2(draw,(ImVec2){lo.x+96,lo.y+28+igGetFontSize()*1.6f},rfx_u32((ImVec4){.75f,.8f,.88f,1},in),line,NULL);
  if(chest_fx.lab)ImDrawList_AddText_Vec2(draw,(ImVec2){lo.x+96,lo.y+34+igGetFontSize()*2.6f},rfx_u32((ImVec4){1,.55f,.3f,1},in),LocalizeLegacyText("Chest Lab: a test roll, nothing was given."),NULL);
  // The items, ten to a row; a scrolled list when there are more rows than fit.
  igSetCursorScreenPos((ImVec2){lo.x+(pw-grid_w)*.5f,lo.y+head});
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});
  if(igBeginChild_Str("##chest_rewards_grid",(ImVec2){grid_w+(grid_h>max_grid?14:0),shown_h},0,grid_h>max_grid?0:ImGuiWindowFlags_NoScrollbar)){
    ImDrawList* gd=igGetWindowDrawList();ImVec2 at;igGetCursorScreenPos(&at);
    if(!n){chest_blank(gd,(ImVec2){at.x+side*.5f,at.y+side*.5f},side,in);}
    for(int k=0;k<n;k++){const social_chest_reward* x=&chest_fx.result.items[won[k]];float pop=fminf(1,fmaxf(0,(t-fminf(.02f*k,1.2f*k/n))/.25f));
      ImVec2 p={at.x+(k%per_row)*(side+gap),at.y+(k/per_row)*(side+gap)};float s=side*(pop>0?rfx_back_out(pop):0);
      // Only the rows in view: 200 pack icons at once are far too many vertices.
      if(p.y+side<gd->_ClipRectStack.Data[gd->_ClipRectStack.Size-1].y||p.y>gd->_ClipRectStack.Data[gd->_ClipRectStack.Size-1].w)continue;
      if(x->rarity>=2)rfx_glow(gd,(ImVec2){p.x+side*.5f,p.y+side*.5f},side*.75f,chest_rarity_color(x->rarity),.45f*pop);
      chest_reward_icon(d,gd,(ImVec2){p.x+(side-s)*.5f,p.y+(side-s)*.5f},s,x,pop);
      if(igIsMouseHoveringRect(p,(ImVec2){p.x+side,p.y+side},true)&&igIsWindowHovered(0)){char name[192];chest_reward_name(d,x,name,sizeof(name));chest_tooltip_begin();igTextColored(chest_rarity_color(x->rarity),"%s",chest_rarity_name(x->rarity));igTextUnformatted(name,NULL);chest_tooltip_end();}}
    igDummy((ImVec2){grid_w,grid_h-gap});
  }
  igEndChild();igPopStyleColor(1);
  // How many of each rarity and the misses, then Share/Collect centred on their own row below (side by side they overlapped).
  float tally_y=hi.y-foot+22,buttons_y=hi.y-34;
  {char tally[160]="";int k[CHEST_RARITIES+1]={0};for(int i=0;i<chest_fx.result.item_count;i++){const social_chest_reward* x=&chest_fx.result.items[i];k[x->miss?CHEST_RARITIES:(x->rarity>=0&&x->rarity<CHEST_RARITIES?x->rarity:0)]++;}float x=lo.x+24;
    for(int j=CHEST_RARITIES-1;j>=0;j--){if(!k[j])continue;snprintf(tally,sizeof(tally),"%d %s",k[j],chest_rarity_name(j));ImDrawList_AddCircleFilled(draw,(ImVec2){x+5,tally_y},5,rfx_u32(chest_rarity_color(j),in),10);
      ImDrawList_AddText_Vec2(draw,(ImVec2){x+14,tally_y-igGetFontSize()*.5f},rfx_u32(chest_rarity_color(j),in),tally,NULL);ImVec2 ts;igCalcTextSize(&ts,tally,NULL,false,-1);x+=ts.x+30;}
    if(k[CHEST_RARITIES]){snprintf(tally,sizeof(tally),LocalizeLegacyText("%d missed"),k[CHEST_RARITIES]);ImDrawList_AddText_Vec2(draw,(ImVec2){x,tally_y-igGetFontSize()*.5f},rfx_u32((ImVec4){.5f,.53f,.58f,1},in),tally,NULL);}}
  // A real opening can be shared (it closes this and asks where); a replay or a Lab roll only closes.
  const char* collect=LocalizeLegacyText(n&&!chest_fx.replay?"Collect":"Close"),*share=LocalizeLegacyText("Share in chat");bool can_share=!chest_fx.lab&&!chest_fx.replay&&!chest_fx.daily;
  float bw=action_width(collect)+(can_share?action_width(share)+igGetStyle()->ItemSpacing.x:0);
  igSetCursorScreenPos((ImVec2){lo.x+(pw-bw)*.5f,buttons_y-igGetFrameHeight()*.5f});
  if(can_share){if(ui_social_theme_button(share,(ImVec2){0,0})&&t>.3f){chest_fx.on=false;chest_share_open_result(chest_fx.kind,chest_fx.tier,chest_fx.count);}igSameLine(0,-1);}
  if((colored_action(collect,true)||igIsKeyPressed_Bool(ImGuiKey_Escape,false)||igIsKeyPressed_Bool(ImGuiKey_Enter,false))&&t>.3f)chest_fx.on=false;
}

// The strip: 17 cells in a row, the squares outlined in the middle, faded at both ends.
static void chest_fx_strip(const social_snapshot* d,ImDrawList* draw,ImVec2 c,float u,float local,float spin_from,float appear,ImVec2 vs){
  int squares=chest_fx_squares(d);
  chest_look L=chest_tier_look(chest_fx.tier);double now=igGetTime();float a=appear;
  float cell=fminf(84*u,(vs.x-40)/CHEST_STRIP),inner=cell*.84f,w=cell*CHEST_STRIP;
  ImVec2 lo={c.x-w*.5f,c.y-cell*.62f},hi={c.x+w*.5f,c.y+cell*.62f};
  // The strip's position, in cells: full speed, then (once the result is here) an ease-out that starts at that speed
  // and stops with the results under the squares. Two squares sit half a cell apart from the middle, so the stop does too.
  // B10: the slow-down starts where the strip is now (a late result used to snap it back and stop it almost at
  // once) and runs on clamped frame time, so a stall or a lost focus never skips it either.
  if(!chest_fx.waiting&&!chest_fx.stopping&&local>=spin_from+.5f){chest_fx.stopping=true;chest_fx.ts=now;chest_fx.ease=0;
    chest_fx.ps=CHEST_SPIN_SPEED*(local-spin_from);chest_fx.pend=ceilf(chest_fx.ps+26)+(squares%2?0:.5f);}
  float p=0;
  if(local<spin_from)p=0;
  else if(!chest_fx.stopping)p=CHEST_SPIN_SPEED*(local-spin_from);
  else{float dist=chest_fx.pend-chest_fx.ps,dur=4*dist/CHEST_SPIN_SPEED;chest_fx.ease=fminf(1,chest_fx.ease+fminf(.05f,igGetIO_Nil()->DeltaTime)/dur);float x=chest_fx.ease;p=chest_fx.ps+dist*(1-powf(1-x,4));
    if(x>=1&&!chest_fx.landed){chest_fx.landed=true;chest_fx.landed_at=now;
      for(int k=0;k<squares;k++){const social_chest_reward* r=chest_fx_result(k);if(!r||r->miss)continue;float sx=c.x+(k-(squares-1)*.5f)*cell;
        ImVec4 rc=chest_rarity_color(r->rarity);chest_spark_burst((ImVec2){sx,c.y},u*.8f,rc,22+r->rarity*26);rfx_ring((ImVec2){sx,c.y},inner*.7f,rc);}}}
  ImDrawList_AddRectFilled(draw,(ImVec2){lo.x-6*u,lo.y-6*u},(ImVec2){hi.x+6*u,hi.y+6*u},rfx_u32((ImVec4){.03f,.03f,.05f,1},a*.95f),10*u,0);
  ImDrawList_AddRect(draw,(ImVec2){lo.x-6*u,lo.y-6*u},(ImVec2){hi.x+6*u,hi.y+6*u},rfx_u32(L.metal,a*.5f),10*u,0,1.5f);
  // Item i sits at c.x + (p - i) * cell: the strip moves right as p grows. The result of square k is item pend - offset.
  bool moving=!chest_fx.landed&&local>=spin_from;
  ImDrawList_PushClipRect(draw,lo,hi,true);
  int first=(int)floorf(p-CHEST_STRIP*.5f)-1,last=(int)ceilf(p+CHEST_STRIP*.5f)+1;
  for(int i=first;i<=last;i++){float x=c.x+(p-i)*cell;if(x<lo.x-cell||x>hi.x+cell)continue;
    social_chest_reward sym=chest_filler(i<0?-i+1000:i);
    if(chest_fx.stopping)for(int k=0;k<squares;k++){float off=k-(squares-1)*.5f;if(fabsf(chest_fx.pend-off-i)<.01f){const social_chest_reward* r=chest_fx_result(k);if(r)sym=*r;}}
    // The next item in, just left of the squares, when the strip stops.
    if(chest_fx.tease&&chest_fx.stopping&&fabsf(chest_fx.pend+(squares-1)*.5f+1-i)<.01f){social_chest_reward t;if(chest_tease_item(d,squares,&t))sym=t;}
    // Fading out towards both ends.
    float edge=fminf(1,fminf(x-lo.x,hi.x-x)/(cell*3));float sa=a*fmaxf(0,edge)*(moving?.85f:1);ImVec2 sc={x,c.y};
    if(sym.miss)chest_blank(draw,sc,inner,sa);else chest_reward_icon(d,draw,(ImVec2){sc.x-inner*.5f,sc.y-inner*.5f},inner,&sym,sa);}
  ImDrawList_PopClipRect(draw);
  // The squares: outlined, pulsing in the rarity colour once something good stopped in them.
  for(int k=0;k<squares;k++){float sx=c.x+(k-(squares-1)*.5f)*cell;ImVec2 a0={sx-cell*.5f+1,c.y-cell*.5f},a1={sx+cell*.5f-1,c.y+cell*.5f};
    const social_chest_reward* r=chest_fx.landed?chest_fx_result(k):NULL;ImVec4 col=L.light;float th=3*u;
    if(r&&!r->miss){col=chest_rarity_color(r->rarity);float pulse=.6f+.4f*sinf((float)now*6);rfx_glow(draw,(ImVec2){sx,c.y},cell*(.8f+.12f*r->rarity),col,.45f*pulse*a);th=4*u;}
    ImDrawList_AddRect(draw,a0,a1,rfx_u32(col,a),6*u,0,th);
    ImDrawList_AddTriangleFilled(draw,(ImVec2){sx-7*u,a0.y-10*u},(ImVec2){sx+7*u,a0.y-10*u},(ImVec2){sx,a0.y-2*u},rfx_u32(col,a));
    ImDrawList_AddTriangleFilled(draw,(ImVec2){sx-7*u,a1.y+10*u},(ImVec2){sx+7*u,a1.y+10*u},(ImVec2){sx,a1.y+2*u},rfx_u32(col,a));
    // Under it once stopped: its rarity, or Nothing.
    if(r)rfx_text(draw,igGetFontSize()*.78f,(ImVec2){sx,a1.y+24*u},rfx_u32(r->miss?(ImVec4){.55f,.58f,.62f,1}:chest_rarity_color(r->rarity),a),r->miss?LocalizeLegacyText("Nothing"):chest_rarity_name(r->rarity),0);}
  // And what they are, on one line under the strip.
  if(chest_fx.landed){char line[400]="";for(int k=0;k<squares;k++){const social_chest_reward* r=chest_fx_result(k);if(!r||r->miss)continue;char name[192];chest_reward_name(d,r,name,sizeof(name));
      size_t n=strlen(line);snprintf(line+n,sizeof(line)-n,"%s%s",n?"   \xc2\xb7   ":"",name);}
    if(line[0])rfx_text(draw,igGetFontSize()*.95f,(ImVec2){c.x,hi.y+52*u},rfx_u32((ImVec4){.92f,.94f,.98f,1},a),line,0);}
}

static void chest_fx_draw(void){
  if(!chest_fx.on)return;
  const social_snapshot* d=social_service_get(&service);
  double now=igGetTime();float dt=chest_fx.last>0?(float)(now-chest_fx.last):0;chest_fx.last=now;if(dt>.05f)dt=.05f;
  // The real rewards arrive with the snapshot; the strip runs at full speed until then.
  if(chest_fx.waiting){const social_chest_open* o=&d->wallet.chest_open;
    if(o->seq>chest_fx.from_seq&&o->kind==chest_fx.kind&&o->tier==chest_fx.tier&&(o->daily>0)==(chest_fx.daily>0)){chest_fx.result=*o;chest_fx.count=o->count;chest_fx.waiting=false;
      if(!reward_fx_enabled()){chest_fx.summary=true;chest_fx.summary_at=now;}}
    else if(now-chest_fx.asked>15){chest_fx.on=false;show_toast(LocalizeLegacyText("The chest could not be opened. Try again."),true);return;}}
  ImGuiViewport* v=igGetMainViewport();ImVec2 vp=v->Pos,vs=v->Size;float u=fminf(1.2f,fminf(vs.x,vs.y)/620);
  igSetNextWindowPos(vp,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(vs,ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){0,0});igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize,0);
  if(igBegin("##chest_opening",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoMove)){
    igBringWindowToDisplayFront(igGetCurrentWindow());
    ImDrawList* draw=igGetWindowDrawList();float t=(float)(now-chest_fx.asked);
    ImDrawList_AddRectFilled(draw,vp,(ImVec2){vp.x+vs.x,vp.y+vs.y},rfx_u32((ImVec4){.01f,.01f,.03f,1},.84f*fminf(1,t/.25f)),0,0);
    if(chest_fx.summary){chest_fx_summary(d,draw,vp,vs,u);igEnd();igPopStyleVar(2);return;}
    // A click anywhere skips to the rewards (once they are here); after the stop, a short look and then the list.
    bool skip=igInvisibleButton("##chest_skip",vs,0)||igIsKeyPressed_Bool(ImGuiKey_Escape,false)||igIsKeyPressed_Bool(ImGuiKey_Space,false);
    if((skip&&!chest_fx.waiting&&t>.2f)||(chest_fx.landed&&now-chest_fx.landed_at>1.8)){chest_fx.summary=true;chest_fx.summary_at=now;igEnd();igPopStyleVar(2);return;}
    float local=(float)(now-chest_fx.start);chest_look L=chest_tier_look(chest_fx.tier);
    // The chest drops in under the strip and throws its lid open; the strip rises out of it.
    float drop=.35f,open_t=.25f,dy=0;ImVec2 chest_c={vp.x+vs.x*.5f,vp.y+vs.y*.84f};float size=130*u;
    if(local<drop){float k=local/drop;dy=-(1-rfx_back_out(k))*vs.y*.4f;}
    float open=fminf(1,fmaxf(0,(local-drop)/open_t)),appear=fminf(1,fmaxf(0,(local-drop)/(open_t*1.4f)));
    ImVec2 mc={vp.x+vs.x*.5f,vp.y+vs.y*.44f+(1-rfx_back_out(appear))*vs.y*.2f};
    // The best item that stopped in a square lights the room: rays in its rarity colour.
    int squares=chest_fx_squares(d);
    int best=-1;for(int k=0;chest_fx.landed&&k<squares;k++){const social_chest_reward* x=chest_fx_result(k);if(x&&!x->miss&&x->rarity>best)best=x->rarity;}
    if(best>=1){ImVec4 rc=chest_rarity_color(best);ImVec2 uv;igGetFontTexUvWhitePixel(&uv);
      for(int r=0;r<10+best*3;r++){float an=(float)now*.5f+r*6.28318f/(10+best*3),len=(320+best*70)*u,wd=(16+best*4)*u;ImVec2 dir={sinf(an),-cosf(an)},sd={-dir.y,dir.x};
        ImDrawList_PrimReserve(draw,3,3);unsigned first=draw->_VtxCurrentIdx;
        ImDrawList_PrimWriteVtx(draw,mc,uv,rfx_u32(rc,.22f));
        ImDrawList_PrimWriteVtx(draw,(ImVec2){mc.x+dir.x*len-sd.x*wd,mc.y+dir.y*len-sd.y*wd},uv,rfx_u32(rc,0));
        ImDrawList_PrimWriteVtx(draw,(ImVec2){mc.x+dir.x*len+sd.x*wd,mc.y+dir.y*len+sd.y*wd},uv,rfx_u32(rc,0));
        ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)first);ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)(first+1));ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)(first+2));}}
    chest_draw(draw,(ImVec2){chest_c.x,chest_c.y+dy},size,chest_fx.kind,chest_fx.tier,open,open*.6f,1,(float)now);
    if(appear>0)chest_fx_strip(d,draw,mc,u,local,drop+open_t,appear,vs);
    // Legendary: a flash as it stops.
    if(best>=3&&now-chest_fx.landed_at<.3)ImDrawList_AddRectFilled(draw,vp,(ImVec2){vp.x+vs.x,vp.y+vs.y},rfx_u32((ImVec4){1,.85f,.5f,1},.3f*(1-(float)(now-chest_fx.landed_at)/.3f)),0,0);
    // Sparks.
    {int keep=0;for(int s=0;s<chest_fx.spark_count;s++){rfx_spark* p=&chest_fx.sparks[s];p->age+=dt;if(p->age>=p->life)continue;p->p.x+=p->v.x*dt;p->p.y+=p->v.y*dt;p->v.y+=p->lift*dt;float dr=powf(p->drag,dt*60);p->v.x*=dr;p->v.y*=dr;
      ImDrawList_AddCircleFilled(draw,p->p,p->size,rfx_u32(p->c,1-p->age/p->life),8);chest_fx.sparks[keep++]=*p;}chest_fx.spark_count=keep;}
    rfx_rings_draw(draw);
    // The chest's name (and how many), and the hint.
    char head[128],title[96];chest_fx_title(title,sizeof(title));
    if(chest_fx.count>1)snprintf(head,sizeof(head),"%d x %s",chest_fx.count,title);else snprintf(head,sizeof(head),"%s",title);
    rfx_text(draw,22*fmaxf(u,.8f),(ImVec2){vp.x+vs.x*.5f,vp.y+40*u},rfx_u32(L.light,1),head,0);
    if(chest_fx.lab)rfx_text(draw,igGetFontSize(),(ImVec2){vp.x+vs.x*.5f,vp.y+40*u+28},rfx_u32((ImVec4){1,.55f,.3f,1},1),LocalizeLegacyText("CHEST LAB (test)"),0);
    if(chest_fx.replay&&chest_fx.who[0]){char whose[128];snprintf(whose,sizeof(whose),LocalizeLegacyText("Opened by %s"),chest_fx.who);rfx_text(draw,igGetFontSize(),(ImVec2){vp.x+vs.x*.5f,vp.y+40*u+28},rfx_u32((ImVec4){.78f,.84f,.92f,1},.9f),whose,0);}
    rfx_text(draw,igGetFontSize()*.9f,(ImVec2){vp.x+vs.x*.5f,vp.y+vs.y-24},rfx_u32((ImVec4){.78f,.84f,.92f,1},.7f),LocalizeLegacyText(chest_fx.waiting?"Spinning...":chest_fx.replay?"Click anywhere to skip to the rewards":"Click anywhere to skip to your rewards"),0);
  }
  igEnd();igPopStyleVar(2);
}

// Share a chest in a chat: Global, Regional (with a region), the active clan's chat.
// opened: the last opening (what it gave), not the chest itself.
static struct {int kind,tier,count;bool request,opened;} chest_share;
static void chest_share_open(int kind,int tier,int count){chest_share.kind=kind;chest_share.tier=tier;chest_share.count=count;chest_share.request=true;chest_share.opened=false;}
static void chest_share_open_result(int kind,int tier,int count){chest_share_open(kind,tier,count);chest_share.opened=true;}
static void chest_share_popup(const social_snapshot* d){
  if(chest_share.request){igOpenPopup_Str("##chest_share",0);chest_share.request=false;}
  igSetNextWindowSize((ImVec2){380,0},ImGuiCond_Appearing);
  if(!igBeginPopupModal("##chest_share",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar))return;
  char title[96];chest_title(chest_share.kind,chest_share.tier,title,sizeof(title));
  ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);igDummy((ImVec2){room.x,96});
  chest_draw(igGetWindowDrawList(),(ImVec2){at.x+room.x*.5f,at.y+52},110,chest_share.kind,chest_share.tier,chest_share.opened?.8f:0,chest_share.opened?.4f:0,1,(float)igGetTime());
  centered_heading(LocalizeLegacyText(chest_share.opened?"Share what you got":"Share in chat"),(ImVec4){1,.88f,.5f,1});centered_heading(title,(ImVec4){.8f,.85f,.92f,1});
  if(chest_share.opened){igPushTextWrapPos(0);igTextDisabled("%s",LocalizeLegacyText("Others can click it to watch your opening and see every item you got."));igPopTextWrapPos();}
  igSpacing();
  const social_profile* me=social_get_profile(d,d->self_id);bool region=me&&me->region>0,clan=me&&me->active_team_id;
  const char* labels[3]={LocalizeLegacyText("Global"),LocalizeLegacyText("Regional"),LocalizeLegacyText("Clan")};bool shown[3]={true,region,clan};
  float w=0;for(int k=0;k<3;k++)if(shown[k])w+=action_width(labels[k])+igGetStyle()->ItemSpacing.x;center_row(w);bool first=true;
  for(int k=0;k<3;k++){if(!shown[k])continue;if(!first)igSameLine(0,-1);first=false;
    if(ui_social_theme_button(labels[k],(ImVec2){0,0})){social_channel ch=k==0?SOCIAL_GLOBAL:k==1?SOCIAL_REGIONAL:SOCIAL_TEAM;
      if(run((social_command){.action=SOCIAL_SHARE_CHEST,.item_id=(social_id)chest_share.kind,.value=chest_share.tier,.duration_seconds=chest_share.count,.channel=ch,.team_id=k==2?me->active_team_id:0,.code=chest_share.opened?"opened":NULL}))igCloseCurrentPopup();}}
  igSpacing();center_row(action_width(LocalizeText("TEXT_CANCEL_19766ED6")));if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
  igEndPopup();
}
// How many more chests of a tier may be bought today, -1 for no limit.
static int chest_buy_left(const social_snapshot* d,int kind,int tier);
static bool chest_buy_day_ended(const social_snapshot* d);
// Reset Limit asks first, with what it costs right now.
static struct {int kind,tier;bool request;} chest_reset;
static void chest_reset_open(int kind,int tier){chest_reset.kind=kind;chest_reset.tier=tier;chest_reset.request=true;}
static void chest_reset_popup(const social_snapshot* d){
  if(chest_reset.request){igOpenPopup_Str("##chest_reset",0);chest_reset.request=false;}
  igSetNextWindowSize((ImVec2){380,0},ImGuiCond_Appearing);
  if(!igBeginPopupModal("##chest_reset",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar))return;
  int kind=chest_reset.kind,tier=chest_reset.tier;
  // Past midnight UTC (or bought elsewhere) the limit may be open again: nothing to pay for then.
  bool locked=!chest_buy_day_ended(d)&&d->wallet.chest_cost[kind-1][tier-1]>0&&chest_buy_left(d,kind,tier)==0;
  int cost=locked?d->wallet.chest_reset_cost[tier-1]:0;
  char title[96];chest_title(kind,tier,title,sizeof(title));
  ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);igDummy((ImVec2){room.x,96});
  chest_draw(igGetWindowDrawList(),(ImVec2){at.x+room.x*.5f,at.y+52},110,kind,tier,0,0,1,(float)igGetTime());
  centered_heading(LocalizeText("TEXT_CHEST_RESET_LIMIT"),(ImVec4){1,.88f,.5f,1});centered_heading(title,(ImVec4){.8f,.85f,.92f,1});igSpacing();
  igPushTextWrapPos(igGetCursorPosX()+room.x);
  if(!locked||cost<=0){
    igTextUnformatted(LocalizeText(locked?"TEXT_CHEST_RESET_UNAVAILABLE":"TEXT_CHEST_RESET_NEW_DAY"),NULL);igPopTextWrapPos();igSpacing();
    const char* ok=LocalizeLegacyText("OK");center_row(action_width(ok));if(colored_action(ok,true))igCloseCurrentPopup();
    igEndPopup();return;
  }
  char text[256];snprintf(text,sizeof(text),LocalizeText("TEXT_CHEST_RESET_CONFIRM"),cost);igTextUnformatted(text,NULL);igPopTextWrapPos();
  {char glyph[5],price[48];emoji_utf8(0xe93b,glyph);{char dn[24];snprintf(price,sizeof(price),"%s %s",glyph,ui_dotted(cost,dn,sizeof(dn)));}igSpacing();centered_heading(price,(ImVec4){1,.82f,.4f,1});}
  igSpacing();
  const char* yes=LocalizeText("TEXT_CHEST_RESET_LIMIT");const char* no=LocalizeText("TEXT_CANCEL_19766ED6");
  center_row(action_width(yes)+action_width(no)+igGetStyle()->ItemSpacing.x);
  bool afford=d->self_points>=cost;
  igBeginDisabled(!afford||!d->available);
  if(colored_action(yes,true)&&run((social_command){.action=SOCIAL_RESET_CHEST_LIMIT,.item_id=(social_id)kind,.value=tier,.team_id=(social_id)cost,.duration_seconds=d->wallet.chest_day_end}))igCloseCurrentPopup();
  igEndDisabled();
  if(!afford&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))chest_tip(LocalizeText("TEXT_REWARD_NEEDS"),(int)ceil(cost-d->self_points));
  igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
  igEndPopup();
}
static int chest_buy_left(const social_snapshot* d,int kind,int tier){
  int limit=d->wallet.chest_limit[tier-1],left=limit>0?(limit>d->wallet.chest_bought[tier-1]?limit-d->wallet.chest_bought[tier-1]:0):-1;
  // The kind's own limit on top. Since 2026-12-06 every limit is per kind and the shared one is 0.
  int own=d->wallet.chest_kind_limit[kind-1][tier-1];if(own>0){int l=own>d->wallet.chest_kind_bought[kind-1][tier-1]?own-d->wallet.chest_kind_bought[kind-1][tier-1]:0;if(left<0||l<left)left=l;}
  return left;
}
static bool chest_buy_day_ended(const social_snapshot* d){return d->wallet.chest_day_end>0&&time(NULL)>=d->wallet.chest_day_end;}
static int chest_reset_tier(const social_snapshot* d,int kind){
  if(chest_buy_day_ended(d))return 0;
  for(int tier=1;tier<=4;tier++)
    if(d->wallet.chest_cost[kind-1][tier-1]>0&&d->wallet.chest_reset_cost[tier-1]>0&&chest_buy_left(d,kind,tier)==0)return tier;
  return 0;
}
static int chest_reset_kind(const social_snapshot* d){
  if(ui_settings_seen(CHEST_RESET_KEY))return 0;
  for(int kind=1;kind<=SOCIAL_CHEST_KINDS;kind++)if(chest_reset_tier(d,kind))return kind;
  return 0;
}
// "5h 12m" until the next UTC day (the limits and the free draw start again then).
static void chest_day_left(const social_snapshot* d,char* out,size_t size){
  long left=d->wallet.chest_day_end>0?(long)(d->wallet.chest_day_end-time(NULL)):0;if(left<60)left=60;
  if(left>=3600)snprintf(out,size,"%ldh %ldm",left/3600,left/60%60);else snprintf(out,size,"%ldm",left/60);
}
static void chest_buy(const social_snapshot* d,int kind,int tier,int count){
  int cost=d->wallet.chest_cost[kind-1][tier-1];
  // No popup: the bought chests fly into the inventory like any other reward (one per chest, five at most).
  ImVec2 from=reward_fx_button_center();
  if(run((social_command){.action=SOCIAL_BUY_CHEST,.item_id=(social_id)kind,.value=tier,.duration_seconds=count,.team_id=(social_id)cost})){
    rfx_batch batch={.count=count<5?count:5};for(int i=0;i<batch.count;i++)batch.items[i].chest=kind*8+tier;
    reward_fx_queue(SOCIAL_BUY_CHEST,0,&batch,false,from);ui_settings_mark_seen("STORE_CHESTS");}
}

// A shown-off chest in a chat, or a shared opening (Watch plays it again).
static const social_chest_open* chest_shared_open(const social_snapshot* d,social_id message){for(size_t i=0;i<d->chest_share_count;i++)if(d->chest_shares[i].message_id==message)return &d->chest_shares[i].open;return NULL;}
static void chest_chat_card(const social_snapshot* d,const social_message* m){
  int kind=m->chest_card.kind,tier=m->chest_card.tier;if(kind<1||kind>SOCIAL_CHEST_KINDS||tier<1||tier>4){igTextWrapped("%s",m->text);return;}
  bool opened=m->chest_card.opened;
  chest_look L=chest_tier_look(tier);char title[96],line[160];chest_title(kind,tier,title,sizeof(title));
  if(opened){if(m->chest_card.count>1)snprintf(line,sizeof(line),LocalizeLegacyText("Opened %d x %s!"),m->chest_card.count,title);else snprintf(line,sizeof(line),LocalizeLegacyText("Opened a %s!"),title);}
  else if(m->chest_card.count>1)snprintf(line,sizeof(line),LocalizeLegacyText("Bought %d x %s!"),m->chest_card.count,title);else snprintf(line,sizeof(line),LocalizeLegacyText("Bought a %s!"),title);
  igPushID_Int((int)m->id);igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){L.body_dark.x*.6f,L.body_dark.y*.6f,L.body_dark.z*.6f,1});igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){L.metal.x,L.metal.y,L.metal.z,.6f});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,8}));
  ImVec2 room;igGetContentRegionAvail(&room);
  // Match the message column like gift cards, without overflowing a narrow chat.
  float width=fmaxf(1,fminf(room.x,fmaxf(220,room.x-60)));
  if(ui_social_begin_child("##chest_card",(ImVec2){width,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar)){
    ImVec2 at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
    float art=fminf(46,room.x*.23f),top=art*(opened?.82f:.68f);
    float art_width=art*1.42f,art_height=top+art*.68f;
    igDummy((ImVec2){art_width,art_height});
    igSameLine(0,fminf(10,room.x*.06f));
    igBeginGroup();
    igPushTextWrapPos(0);
    igTextColored(L.light,"%s",chest_tier_name(tier));
    igTextUnformatted(line,NULL);
    const char* get=LocalizeLegacyText("Get one");
    if(opened){
      char hits[96];snprintf(hits,sizeof(hits),LocalizeLegacyText("%d of %d squares hit"),m->chest_card.hits,m->chest_card.squares);
      igTextDisabled("%s",hits);
      if(m->chest_card.best>=0){
        const char* rarity=chest_rarity_name(m->chest_card.best);
        ImVec2 end,size;igGetItemRectMax(&end);igCalcTextSize(&size,rarity,NULL,false,-1);
        if(end.x+6+size.x<=at.x+room.x)igSameLine(0,6);
        igTextColored(chest_rarity_color(m->chest_card.best),"%s",rarity);
      }
      // The newest SOCIAL_CHEST_SHARES openings are kept; older cards only tell what happened.
      const social_chest_open* o=chest_shared_open(d,m->id);const social_profile* who=social_get_profile(d,m->sender_id);
      igBeginDisabled(!o);if(igSmallButton(LocalizeLegacyText("Watch"))&&o)chest_fx_replay(d,o,who?(who->name[0]?who->name:who->handle):"");igEndDisabled();
      if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))chest_tip("%s",LocalizeLegacyText(o?"Watch this opening again, with every item it gave.":"This opening is too old to watch again."));
      ImVec2 end;igGetItemRectMax(&end);
      if(end.x+igGetStyle()->ItemSpacing.x+action_width(get)<=at.x+room.x)igSameLine(0,-1);
    }
    if(igSmallButton(get)){rewards_open_store();store_page_request=STORE_PAGE_CHESTS+kind;}
    igPopTextWrapPos();
    igEndGroup();

    // The lid extends farther above the draw point when open.
    ImVec2 end;igGetItemRectMax(&end);
    float row_height=fmaxf(art_height,end.y-at.y);
    ImVec2 center={at.x+art_width*.5f,at.y+(row_height-art_height)*.5f+top};
    chest_draw(igGetWindowDrawList(),center,art,kind,tier,opened?.35f:0,opened?.35f:0,1,(float)igGetTime());
  }
  igEndChild();igPopStyleVar(1);igPopStyleColor(2);igPopID();
}

static void chest_locked_art(const social_snapshot* d,ImDrawList* draw,int first,ImVec2 center,float width){
  for(int i=first;i<draw->VtxBuffer.Size;i++){
    ImU32 color=draw->VtxBuffer.Data[i].col;
    unsigned gray=((color&255)*3+(color>>8&255)*6+(color>>16&255))/10;
    draw->VtxBuffer.Data[i].col=(color&0xff000000u)|(gray*0x010101u);
  }
  ImFont* face=igGetFont();
  float font=igGetFontSize(),lock_size=font*1.25f;
  ImFontBaked* baked=ImFont_GetFontBaked(face,lock_size,-1);
  const ImFontGlyph* lock=ImFontBaked_FindGlyph(baked,0xe98f);
  float label_y=center.y+2;
  if(lock&&lock->Visible){
    // Center the visible glyph, including its bearings.
    float half_scale=.5f*lock_size/baked->Size;
    ImVec2 pos={roundf(center.x-(lock->X0+lock->X1)*half_scale),roundf(center.y-(lock->Y0+lock->Y1)*half_scale)};
    ImFont_RenderChar(face,draw,lock_size,pos,0xffeeeeee,0xe98f,NULL);
    label_y=pos.y+lock->Y1*half_scale*2+2;
  }
  long left=(long)difftime(d->wallet.chest_day_end,time(NULL));if(left<0)left=0;
  char clock[32],label[96];snprintf(clock,sizeof(clock),"%02ld:%02ld:%02ld",left/3600,left/60%60,left%60);
  snprintf(label,sizeof(label),LocalizeLegacyText("Resets in %s"),clock);
  ImVec2 size;igCalcTextSize(&size,label,NULL,false,-1);
  float scale=size.x>width?width/size.x:1;
  ImDrawList_AddText_FontPtr(draw,face,font*scale,(ImVec2){center.x-size.x*scale*.5f,label_y},0xff7878ff,label,NULL,0,NULL);
}

static bool chest_free_kind(int kind);
static void chest_winners_button(void);
// The chest shown in the store's details column (CHEST_PICK), 0 for none.
static int chest_store_pick;
// One tier in the store's list: the chest, its tier and price. A click opens its details on the right.
static void chest_store_card(const social_snapshot* d,int kind,int tier,float width,bool reset_new){
  chest_look L=chest_tier_look(tier);
  int cost=d->wallet.chest_cost[kind-1][tier-1],held=d->wallet.chests[kind-1][tier-1];
  bool day_ended=chest_buy_day_ended(d);
  int left=day_ended?-1:chest_buy_left(d,kind,tier);
  bool locked=cost>0&&left==0,picked=chest_store_pick==CHEST_PICK(kind,tier);
  bool free_open=tier==1&&cost>0&&chest_free_kind(kind)&&d->wallet.chest_free&&d->wallet.chest_day_end>0&&!day_ended;
  if(locked){L.body_dark=(ImVec4){.13f,.13f,.13f,1};L.metal=(ImVec4){.55f,.55f,.55f,1};L.light=(ImVec4){.72f,.72f,.72f,1};}
  igPushID_Int(kind*10+tier);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){L.body_dark.x*.45f+.03f,L.body_dark.y*.45f+.03f,L.body_dark.z*.45f+.04f,1});
  igPushStyleColor_Vec4(ImGuiCol_Border,picked?(ImVec4){.3f,.63f,1,1}:(ImVec4){L.metal.x,L.metal.y,L.metal.z,.55f});
  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,10);igPushStyleVar_Float(ImGuiStyleVar_ChildBorderSize,picked?2:1);
  ui_social_begin_child("##chest_tier",(ImVec2){width,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
  ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);float art=fminf(78,room.x*.6f);
  float art_height=art*.85f,art_center=art*.45f;
  if(locked){
    float font=igGetFontSize();
    art_center=fmaxf(art_center,font*.625f);
    art_height=fmaxf(art_height,art_center+font*1.625f+2);
  }
  bool hovered=igIsWindowHovered(0);
  igDummy((ImVec2){room.x,art_height});
  ImVec2 center={at.x+room.x*.5f,at.y+art_center};
  ImDrawList* art_draw=igGetWindowDrawList();int first=art_draw->VtxBuffer.Size;
  bool lit=(hovered||picked)&&!locked;
  chest_draw(art_draw,center,art,kind,tier,lit?.12f:0,lit?.35f:0,locked?.6f:1,(float)igGetTime());
  if(locked)chest_locked_art(d,art_draw,first,center,room.x);
  if(held>0)toolbar_bubble((ImVec2){at.x+room.x-2,at.y+4},held);
  centered_heading(chest_tier_name(tier),L.light);
  // The price, or what stands in for Buy today.
  char glyph[5],price[64];emoji_utf8(0xe93b,glyph);
  if(free_open)centered_heading(LocalizeText("TEXT_CHEST_OPEN_FREE"),(ImVec4){.4f,.9f,.55f,1});
  else if(cost>0&&!locked){char dn[24];snprintf(price,sizeof(price),"%s %s",glyph,ui_dotted(cost,dn,sizeof(dn)));centered_heading(price,(ImVec4){.4f,.9f,.55f,1});}
  else if(cost<=0)centered_heading(LocalizeLegacyText("Not available"),(ImVec4){.6f,.6f,.65f,1});
  igEndChild();
  bool clicked=igIsItemHovered(0)&&igIsMouseClicked_Bool(ImGuiMouseButton_Left,false);
  if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
  // Reset Limit came later: its key shows on the locked card until the button in the details is clicked.
  if(reset_new){ImVec2 lo;igGetItemRectMin(&lo);ui_settings_new_bubble_for(lo.x+6,lo.y+6,igGetFontSize()+2,CHEST_RESET_KEY);}
  if(clicked)chest_store_pick=picked?0:CHEST_PICK(kind,tier);
  igPopStyleVar(2);igPopStyleColor(2);igPopID();
}
// The odds per square, the numbers the old card showed on hover.
static void chest_odds_table(const social_chest_info* info,int kind,int tier){
  const int* odds=chest_odds(info,kind,tier);int hit=chest_hit(info,kind,tier);
  int ultra=chest_ultra(info,kind,tier),jackpot=chest_jackpot(info,kind,tier),mythic=chest_mythic(info,kind,tier);float rest=1-(jackpot+mythic)/100000.f;
  if(!igBeginTable("##chest_odds",3,ImGuiTableFlags_SizingFixedFit,(ImVec2){0,0},0))return;
  igTableSetupColumn("Rarity",ImGuiTableColumnFlags_WidthFixed,0,0);igTableSetupColumn("Chance",ImGuiTableColumnFlags_WidthFixed,0,0);igTableSetupColumn("What",ImGuiTableColumnFlags_WidthStretch,0,0);
  // Nothing, Ultra rare, then Legendary down to Common: each its share of every square.
  // 5: the Scale chest's jackpot, an Ultra rare of its own above the tag slot. 6: the VIP chest's Mythic.
  static const int order[8]={-1,6,5,4,3,2,1,0};
  for(int o=0;o<8;o++){int rarity=order[o];float pct;
    if(rarity==6){if(!mythic)continue;pct=hit/1000.f*mythic/100000.f*100;
      igTableNextRow(0,0);igTableNextColumn();igTextColored(chest_rarity_color(CHEST_MYTHIC),"%s",chest_rarity_name(CHEST_MYTHIC));igTableNextColumn();igText("%.4f%%",pct);igTableNextColumn();igTextDisabled("%s",gift_item_name(CHEST_MYTHIC_ITEM));continue;}
    if(rarity==5){if(!jackpot)continue;pct=hit/1000.f*jackpot/100000.f*100;
      igTableNextRow(0,0);igTableNextColumn();igTextColored(chest_rarity_color(4),"%s",chest_rarity_name(4));igTableNextColumn();igText("%.4f%%",pct);igTableNextColumn();igTextDisabled("%d %s",info->jackpot_scales,LocalizeLegacyText("Scales"));continue;}
    if(rarity<0)pct=(1000-hit)/10.f;else if(rarity==4)pct=hit/1000.f*rest*ultra/10000.f*100;else pct=odds[rarity]/1000.f*hit/1000.f*rest*(10000-ultra)/10000.f*100;
    if(rarity==4&&!ultra)continue;
    if(rarity>=0&&rarity<4&&!odds[rarity])continue;
    igTableNextRow(0,0);igTableNextColumn();igTextColored(rarity<0?(ImVec4){.55f,.58f,.62f,1}:chest_rarity_color(rarity),"%s",rarity<0?LocalizeLegacyText("Nothing"):chest_rarity_name(rarity));
    igTableNextColumn();igText(pct<.1f?"%.3f%%":pct<1?"%.2f%%":"%.1f%%",pct);igTableNextColumn();
    if(rarity<0)continue;
    igPushTextWrapPos(0);
    if(rarity==4)igTextDisabled("%s",kind==SOCIAL_CHEST_VIP?gift_item_name(chest_ultra_item(kind)):LocalizeLegacyText("One more snake tag slot"));
    else if(kind==SOCIAL_CHEST_VIP){static const int v[4]={0,SOCIAL_ITEM_VIP7,SOCIAL_ITEM_VIP30,SOCIAL_ITEM_VIP_PASS+2};if(rarity)igTextDisabled("%s",gift_item_name(v[rarity]));else igTextDisabled("%d %s",info->vip_points,LocalizeLegacyText("Scales"));}
    else if(kind==SOCIAL_CHEST_COIN)igTextDisabled("%d - %d %s",info->coins[rarity][0],info->coins[rarity][1],LocalizeLegacyText("Scales"));
    else if(kind==SOCIAL_CHEST_PACK)igTextDisabled("%s",LocalizeLegacyText(rarity>=2?"A whole decoration pack":"One decoration"));
    else igTextDisabled("%s",LocalizeLegacyText(rarity==0?"The cheapest decorations":rarity==3?"The most expensive decorations":"Decorations"));
    igPopTextWrapPos();}
  igEndTable();
}
// The store's details column for the picked tier: everything the card used to carry, with Buy and Open.
static void chest_store_details(const social_snapshot* d){
  int kind=chest_pick_kind(chest_store_pick),tier=chest_pick_tier(chest_store_pick);
  if(kind<1||kind>SOCIAL_CHEST_KINDS||tier<1||tier>4){chest_store_pick=0;return;}
  const social_chest_info* info=chest_info(d);const int* odds=chest_odds(info,kind,tier);chest_look L=chest_tier_look(tier);
  int cost=d->wallet.chest_cost[kind-1][tier-1],held=d->wallet.chests[kind-1][tier-1];
  bool day_ended=chest_buy_day_ended(d);
  int left=day_ended?-1:chest_buy_left(d,kind,tier);
  bool locked=cost>0&&left==0;
  int reset_cost=locked?d->wallet.chest_reset_cost[tier-1]:0;
  bool reset_new=locked&&!ui_settings_seen(CHEST_RESET_KEY);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ImVec2 room;igGetContentRegionAvail(&room);
  ui_social_begin_child("chest_store_details",(ImVec2){0,fmaxf(320,room.y)},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  igPushID_Int(kind*10+tier);
  // The name, and the close button in the corner.
  {float close=igGetFrameHeight();igGetContentRegionAvail(&room);char title[96];chest_title(kind,tier,title,sizeof(title));
   igPushTextWrapPos(igGetCursorPosX()+room.x-close-6);igTextColored(L.light,"%s",title);igPopTextWrapPos();
   ImVec2 after;igGetCursorPos(&after);igSetCursorPos((ImVec2){igGetCursorPosX()+room.x-close,igGetStyle()->WindowPadding.y});
   if(icon_button("##chest_store_details_close",0xea0f,close))chest_store_pick=0;if(igIsItemHovered(0))chest_tip("%s",LocalizeText("TEXT_CLOSE_7D9EB7AC"));igSetCursorPos(after);}
  ImVec2 at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);float art=fminf(150,room.x*.6f);igDummy((ImVec2){room.x,art*.8f});
  chest_draw(igGetWindowDrawList(),(ImVec2){at.x+room.x*.5f,at.y+art*.42f},art,kind,tier,0,locked?0:.2f+.1f*sinf((float)igGetTime()*2.5f),locked?.6f:1,(float)igGetTime());
  if(held>0){char text[96];snprintf(text,sizeof(text),LocalizeText("TEXT_GIFT_IN_INVENTORY"),held);centered_heading(text,(ImVec4){1,.82f,.48f,1});}
  // Reels, and how often each lands on an item.
  int hit=chest_hit(info,kind,tier);
  char line[96];snprintf(line,sizeof(line),info->rolls[tier-1]>1?LocalizeLegacyText("%d squares"):LocalizeLegacyText("%d square"),info->rolls[tier-1]);centered_heading(line,(ImVec4){.75f,.8f,.86f,1});
  snprintf(line,sizeof(line),LocalizeLegacyText("%d%% hit chance"),(hit+5)/10);centered_heading(line,(ImVec4){.4f,.9f,.55f,1});
  // S10: how many openings until the guaranteed one (0 on older backends: no line).
  int every=d->wallet.chest_guarantee_every[tier-1],want=d->wallet.chest_guarantee_rarity[kind-1];
  if(every>0&&want>0){int n=every-d->wallet.chest_pity[kind-1][tier-1];if(n<1)n=1;
    snprintf(line,sizeof(line),LocalizeText(want>=3?"TEXT_CHEST_GUARANTEE_LEGENDARY":"TEXT_CHEST_GUARANTEE_RARE"),n);centered_heading(line,chest_rarity_color(want));}
  // The odds as one bar split by rarity, then the numbers.
  igSpacing();
  {ImVec2 lo;igGetCursorScreenPos(&lo);igGetContentRegionAvail(&room);float bw=room.x,bh=8,x=lo.x;ImDrawList* draw=igGetWindowDrawList();
    {float w=bw*(1000-hit)/1000.f;if(w>0){ImDrawList_AddRectFilled(draw,(ImVec2){x,lo.y},(ImVec2){x+w,lo.y+bh},0xff4a4540,4,ImDrawFlags_RoundCornersLeft);x+=w;}}
    for(int r=0;r<4;r++){float w=bw*odds[r]*hit/1e6f;if(w<=0)continue;ImDrawList_AddRectFilled(draw,(ImVec2){x,lo.y},(ImVec2){x+w,lo.y+bh},igColorConvertFloat4ToU32(chest_rarity_color(r)),r==3?4:0,r==3?ImDrawFlags_RoundCornersRight:0);x+=w;}
    igDummy((ImVec2){bw,bh+2});}
  igTextDisabled("%s",LocalizeLegacyText("Each square lands on:"));
  chest_odds_table(info,kind,tier);
  if(every>0&&want>0){char g[200];snprintf(g,sizeof(g),LocalizeText(want>=3?"TEXT_CHEST_GUARANTEE_TIP_LEGENDARY":"TEXT_CHEST_GUARANTEE_TIP_RARE"),every);igPushTextWrapPos(0);igTextColored(chest_rarity_color(want),"%s",g);igPopTextWrapPos();}
  igSpacing();igSeparator();igSpacing();
  // The price sits on Buy (S1); a locked tier shows the reset price, an unsold one says so.
  if(locked&&reset_cost>0){char glyph[5],price[48];emoji_utf8(0xe93b,glyph);{char dn[24];snprintf(price,sizeof(price),"%s %s",glyph,ui_dotted(reset_cost,dn,sizeof(dn)));}centered_heading(price,(ImVec4){1,.82f,.4f,1});}
  else if(cost<=0)centered_heading(LocalizeLegacyText("Not available"),(ImVec4){.6f,.6f,.65f,1});
  // Daily limit per tier (all kinds together, older servers), or the kind's own.
  int limit=d->wallet.chest_limit[tier-1],bought=d->wallet.chest_bought[tier-1];
  if(d->wallet.chest_kind_limit[kind-1][tier-1]>0){limit=d->wallet.chest_kind_limit[kind-1][tier-1];bought=d->wallet.chest_kind_bought[kind-1][tier-1];}
  if(day_ended)bought=0;
  if(cost>0){char today[96];if(limit>0)snprintf(today,sizeof(today),LocalizeLegacyText("Today: %d / %d bought"),bought,limit);else if(d->wallet.chest_day_end>0)snprintf(today,sizeof(today),"%s",LocalizeLegacyText("No daily limit"));else today[0]=0;
    if(today[0])centered_heading(today,left==0?(ImVec4){1,.5f,.45f,1}:(ImVec4){.55f,.6f,.66f,1});}
  // S3: today's free draw replaces Buy on the Bronze decoration cards.
  bool free_open=tier==1&&cost>0&&chest_free_kind(kind)&&d->wallet.chest_free&&d->wallet.chest_day_end>0&&!day_ended;
  if(locked){
    const char* reset=LocalizeLegacyText("Reset Limit");
    float badge=reset_new?ui_settings_new_bubble_width()+4:0;
    center_row(action_width(reset)+badge);
    igBeginDisabled(reset_cost<=0||!d->available||d->self_points<reset_cost);
    if(colored_action(reset,true)){chest_reset_open(kind,tier);ui_settings_mark_seen(CHEST_RESET_KEY);}
    igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){
      if(reset_cost<=0)chest_tip("%s",LocalizeText("TEXT_CHEST_RESET_UNAVAILABLE"));
      else if(d->self_points<reset_cost)chest_tip(LocalizeText("TEXT_REWARD_NEEDS"),(int)ceil(reset_cost-d->self_points));
      else chest_tip(LocalizeLegacyText("Reset this daily limit for %d Scales."),reset_cost);
    }
    if(reset_new){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+4,lo.y,hi.y-lo.y,CHEST_RESET_KEY);}
  }else if(free_open){
    const char* open=LocalizeText("TEXT_CHEST_OPEN_FREE");center_row(action_width(open));
    igBeginDisabled(!d->available||chest_fx.on);
    if(colored_action(open,true)&&run((social_command){.action=SOCIAL_FREE_CHEST,.item_id=(social_id)kind}))chest_fx_begin(d,kind,1,1,false);
    igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))chest_tip("%s",LocalizeText("TEXT_CHEST_OPEN_FREE_TIP"));
  }else if(cost>0){
    // S2: x5 and x10 are toggles for how many Buy takes. With fewer left today Buy takes what is left and the
    // toggle stays on, so it is back to full once the limit resets.
    static int chest_mult[SOCIAL_CHEST_KINDS][4];int* mult=&chest_mult[kind-1][tier-1];
    bool show[2]={limit==0||limit>=5,limit==0||limit>=10},fits[2]={show[0]&&left!=0,show[1]&&left!=0};
    if(*mult<1)*mult=1;
    int count=left>0&&left<*mult?left:*mult;
    if(show[0]||show[1]){const char* labels[2]={"x5","x10"};static const int n[2]={5,10};float w=0;
      for(int k=0;k<2;k++)if(show[k])w+=action_width(labels[k])+(w>0?igGetStyle()->ItemSpacing.x:0);
      center_row(w);bool first=true;
      for(int k=0;k<2;k++){if(!show[k])continue;if(!first)igSameLine(0,-1);first=false;bool on=*mult==n[k];
        if(on){igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.85f,.6f,.15f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.95f,.7f,.25f,1});}
        igBeginDisabled(!fits[k]||!d->available);if(igButton(labels[k],(ImVec2){0,0}))*mult=on?1:n[k];igEndDisabled();
        if(on)igPopStyleColor(2);
        if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){bool few=left>=0&&left<n[k];chest_tip(LocalizeText(few?"TEXT_CHEST_TOGGLE_LEFT":"TEXT_CHEST_TOGGLE_TIP"),few?(left>0?left:0):n[k]);}}}
    int total=cost*count;bool afford=d->self_points>=total;
    char glyph[5],buy[96];emoji_utf8(0xe93b,glyph);
    if(count>1)snprintf(buy,sizeof(buy),"%s %d - %s %d###chest_buy",LocalizeText("TEXT_STORE_BUY"),count,glyph,total);else snprintf(buy,sizeof(buy),"%s - %s %d###chest_buy",LocalizeText("TEXT_STORE_BUY"),glyph,total);
    center_row(action_width(buy));
    igBeginDisabled(!afford||!d->available||left==0);if(colored_action(buy,true))chest_buy(d,kind,tier,count);igEndDisabled();
    if(!afford&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))chest_tip(LocalizeText("TEXT_REWARD_NEEDS"),(int)ceil(total-d->self_points));
  }
  if(held>0){char open[64];snprintf(open,sizeof(open),LocalizeLegacyText("Open (%d)"),held);center_row(action_width(open));
    igBeginDisabled(!d->available);if(ui_social_theme_button(open,(ImVec2){0,0}))chest_open_request(d,kind,tier,held);igEndDisabled();}
  igPopID();
  igEndChild();igPopStyleColor(1);
}
// Once, on the first store or inventory visit (and from the link on every chest page): chests are a game, not gambling.
static bool chest_notice_request;
static void chest_notice_open(void){chest_notice_request=true;}
static void chest_notice_check(void){static bool asked;if(!asked&&!ui_settings_seen("CHESTS_NOTICE")){asked=true;chest_notice_request=true;}}
static void chest_notice_popup(void){
  if(chest_notice_request){igOpenPopup_Str("##chest_notice",0);chest_notice_request=false;}
  igSetNextWindowSize((ImVec2){460,0},ImGuiCond_Appearing);
  if(!igBeginPopupModal("##chest_notice",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar))return;
  ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);igDummy((ImVec2){room.x,74});
  for(int t=1;t<=4;t++)chest_draw(igGetWindowDrawList(),(ImVec2){at.x+room.x*.5f+(t-2.5f)*80,at.y+38},64,SOCIAL_CHEST_COIN,t,0,.2f,1,(float)igGetTime());
  centered_heading(LocalizeLegacyText("Chests are just for fun!"),(ImVec4){1,.88f,.5f,1});igSpacing();
  igPushTextWrapPos(igGetCursorPosX()+room.x);
  igTextUnformatted(LocalizeLegacyText("Please don't take chests too seriously. They are not gambling: no real money is involved, ever. Chests can't be bought with money and nothing in them can be sold or cashed out."),NULL);igSpacing();
  igTextUnformatted(LocalizeLegacyText("They are only here to give the Scales you collect a new, fun use, and a little extra reason to keep collecting them."),NULL);igSpacing();
  igTextDisabled("%s",LocalizeLegacyText("Every player also gets one free Bronze Avatar, Card or Profile chest each day."));
  igPopTextWrapPos();igSpacing();
  const char* ok=LocalizeLegacyText("Got it!");center_row(action_width(ok));
  if(colored_action(ok,true)||igIsKeyPressed_Bool(ImGuiKey_Enter,false)){ui_settings_mark_seen("CHESTS_NOTICE");igCloseCurrentPopup();}
  igEndPopup();
}
// "Statement", centred under the page (at its bottom when there is room): opens the just-for-fun notice again.
static void chest_statement_footer(void){
  const char* label=LocalizeLegacyText("Statement");float h=igGetFrameHeight()+igGetStyle()->ItemSpacing.y*2+1;
  ImVec2 room;igGetContentRegionAvail(&room);if(room.y>h)igDummy((ImVec2){0,room.y-h});
  igSeparator();
  ImVec2 size;igCalcTextSize(&size,label,NULL,true,-1);center_row(size.x);
  // A slow pulse so it gets noticed (T6, 2026-12-05).
  float pulse=.5f+.5f*sinf((float)igGetTime()*2.4f),b=.55f+.25f*pulse;
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){b,b+.05f,b+.11f,1});ImVec2 at;igGetCursorScreenPos(&at);
  if(igInvisibleButton("##chest_statement",(ImVec2){size.x,igGetFrameHeight()},0))chest_notice_open();bool hovered=igIsItemHovered(0);
  ImDrawList* draw=igGetWindowDrawList();float y=at.y+(igGetFrameHeight()-size.y)*.5f;
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x,y},igGetColorU32_Col(ImGuiCol_Text,hovered?1.3f:1),label,NULL);
  if(hovered){ImDrawList_AddLine(draw,(ImVec2){at.x,y+size.y},(ImVec2){at.x+size.x,y+size.y},igGetColorU32_Col(ImGuiCol_Text,1),1);igSetMouseCursor(ImGuiMouseCursor_Hand);chest_tip("%s",LocalizeLegacyText("Chests are just for fun: no real money, nothing to cash out."));}
  igPopStyleColor(1);
}
// The free daily draw: one Bronze chest of this kind, opened at once (backend action 249). Hidden on older backends.
// Decoration chests only (backend chestFreeKind): a free VIP or Scale chest a day would outpay the quests.
static bool chest_free_kind(int kind){return kind==SOCIAL_CHEST_AVATAR||kind==SOCIAL_CHEST_CARD||kind==SOCIAL_CHEST_PROFILE;}
static void chest_free_banner(const social_snapshot* d,int kind){
  if(!d->wallet.chest_day_end||!chest_free_kind(kind)||d->wallet.chest_cost[kind-1][0]<=0)return;
  bool free=d->wallet.chest_free;chest_look L=chest_tier_look(1);
  if(free)return; // S3: the Bronze card has Open for Free while it is available
  igPushID_Str("chest_free");igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.12f,.09f,.05f,1});igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){L.metal.x,L.metal.y,L.metal.z,free?.8f:.35f});igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,10);
  ui_social_begin_child("##chest_free_banner",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){64,48});
  chest_draw(igGetWindowDrawList(),(ImVec2){at.x+32,at.y+26},58,kind,1,0,free?.3f+.2f*sinf((float)igGetTime()*3):0,free?1:.6f,(float)igGetTime());
  igSameLine(0,12);igBeginGroup();igTextColored(L.light,"%s",LocalizeLegacyText("Free daily chest"));
  char line[160],wait[32];chest_day_left(d,wait,sizeof(wait));
  if(free){char title[96];chest_title(kind,1,title,sizeof(title));snprintf(line,sizeof(line),LocalizeLegacyText("Open a free %s, once a day."),title);igTextDisabled("%s",line);}
  else{snprintf(line,sizeof(line),LocalizeLegacyText("You opened today's free chest. The next one is ready in %s."),wait);igTextDisabled("%s",line);}
  igEndGroup();
  const char* open=LocalizeLegacyText("Open free");igSameLine(0,12);ImVec2 room;igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,room.x-action_width(open)));igSetCursorPosY(igGetCursorPosY()+12);
  igBeginDisabled(!free||!d->available||chest_fx.on);
  if(colored_action(open,true)&&run((social_command){.action=SOCIAL_FREE_CHEST,.item_id=(social_id)kind}))chest_fx_begin(d,kind,1,1,false);
  igEndDisabled();
  igEndChild();igPopStyleVar(1);igPopStyleColor(2);igPopID();
}
// One kind's section on the Chests page: the four tiers side by side (two by two when narrow), centred.
static void chest_store_section(const social_snapshot* d,int kind,unsigned icon,bool scroll_here){
  static const char* const hints[SOCIAL_CHEST_KINDS]={"VIP time, from 7 days up to permanent VIP.","Scales, a jackpot of up to 300.","Avatar decorations from the store.","Card decorations from the store.","Profile decorations from the store.","Decorations of every kind, with a small chance of a whole pack."};
  if(scroll_here)igSetScrollHereY(0);
  char glyph[5];emoji_utf8(icon,glyph);igTextColored((ImVec4){1,.88f,.5f,1},"%s  %s",glyph,chest_kind_name(kind));
  igSameLine(0,10);igTextDisabled("%s",LocalizeLegacyText(hints[kind-1]));
  if(!d->wallet.chest_cost[kind-1][0])igTextDisabled("%s",LocalizeLegacyText("Chests are not on sale on this server yet. Try them in the Chest Lab."));
  int reset_tier=ui_settings_seen(CHEST_RESET_KEY)?0:chest_reset_tier(d,kind);
  ImVec2 room;igGetContentRegionAvail(&room);float gap=8,min_width=120,max_width=170;
  int columns=room.x>=4*min_width+3*gap?4:room.x>=2*min_width+gap?2:1;float w=fminf(fmaxf(min_width,max_width),floorf((room.x-gap*(columns-1))/columns));
  float row=columns*w+(columns-1)*gap;
  for(int tier=1;tier<=4;tier++){if((tier-1)%columns)igSameLine(0,gap);else igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-row)*.5f));chest_store_card(d,kind,tier,w,tier==reset_tier);}
}
// The Chests page: every kind on one page, split into sections. scroll_kind jumps to one (links from chat cards).
static void chest_store_page(const social_snapshot* d,bool lab,const unsigned* icons,int* scroll_kind){
  igTextColored((ImVec4){1,.88f,.5f,1},"%s",LocalizeLegacyText("Chests"));chest_winners_button();
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeLegacyText("Opening one spins a row of items: whatever stops in the squares in the middle is yours, or nothing. Better tiers have more squares (up to 3), hit more often and land on better items. Click a chest for its odds and to buy it."));igPopTextWrapPos();
  // The free draw is shared by the decoration kinds, so one banner for the page.
  for(int k=1;k<=SOCIAL_CHEST_KINDS;k++)if(chest_free_kind(k)&&d->wallet.chest_cost[k-1][0]>0){igSpacing();chest_free_banner(d,k);break;}
  bool first=true;
  for(int k=1;k<=SOCIAL_CHEST_KINDS;k++){if(!d->wallet.chest_cost[k-1][0]&&!lab)continue;
    igSpacing();if(!first)igSeparator();first=false;igSpacing();
    chest_store_section(d,k,icons[k-1],*scroll_kind==k);if(*scroll_kind==k)*scroll_kind=0;}
  igSpacing();chest_statement_footer();
}

// Recent Winners (S7): the last Legendary and Ultra rare chest squares of everyone, Anonymous by privacy.
#define CHEST_WINNERS_KEY "STORE_CHEST_WINNERS"
static bool chest_winners_request;
static void chest_ago(time_t at,char* out,size_t size){
  long s=(long)(time(NULL)-at);if(s<60)s=60;
  if(s<3600)snprintf(out,size,LocalizeText("TEXT_AGO_MINUTES"),(int)(s/60));
  else if(s<7200)snprintf(out,size,"%s",LocalizeText("TEXT_AGO_HOUR"));
  else if(s<86400)snprintf(out,size,LocalizeText("TEXT_AGO_HOURS"),(int)(s/3600));
  else snprintf(out,size,LocalizeText("TEXT_AGO_DAYS"),(int)(s/86400));
}
static void chest_winners_popup(const social_snapshot* d){
  if(chest_winners_request){igOpenPopup_Str("##chest_winners",0);chest_winners_request=false;}
  igSetNextWindowSize((ImVec2){560,0},ImGuiCond_Appearing);
  if(!igBeginPopupModal("##chest_winners",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar))return;
  centered_heading(LocalizeText("TEXT_CHEST_WINNERS"),(ImVec4){1,.88f,.5f,1});
  centered_heading(LocalizeText("TEXT_CHEST_WINNERS_HINT"),(ImVec4){.7f,.75f,.82f,1});igSpacing();
  const social_chest_winner* w=d->wallet.chest_winners;int n=d->wallet.chest_winner_count;
  if(!n)centered_heading(LocalizeText("TEXT_CHEST_WINNERS_EMPTY"),(ImVec4){.55f,.6f,.66f,1});
  else{float row=40;ImVec2 room;igGetContentRegionAvail(&room);
    ui_social_begin_child("##chest_winners_list",(ImVec2){fmaxf(room.x,520),(n<8?n:8)*(row+igGetStyle()->ItemSpacing.y)+16},ImGuiChildFlags_Borders,0);
    for(int i=0;i<n;i++){igPushID_Int(i);ImVec2 at;igGetCursorScreenPos(&at);
      social_chest_reward x={.kind=w[i].item,.amount=w[i].amount>0?w[i].amount:1,.rarity=w[i].rarity};
      if(x.rarity>=3)rfx_glow(igGetWindowDrawList(),(ImVec2){at.x+row*.5f,at.y+row*.5f},row*.7f,chest_rarity_color(x.rarity),.3f);
      chest_reward_icon(d,igGetWindowDrawList(),at,row,&x,1);
      igDummy((ImVec2){row,row});igSameLine(0,10);igBeginGroup();
      char name[192],title[96],ago[48];chest_reward_name(d,&x,name,sizeof(name));chest_title(w[i].kind,w[i].tier,title,sizeof(title));chest_ago(w[i].at,ago,sizeof(ago));
      igTextColored(chest_rarity_color(x.rarity),"%s  %s",chest_rarity_name(x.rarity),name);
      if(w[i].name[0])igTextUnformatted(w[i].name,NULL);else igTextDisabled("%s",LocalizeText("TEXT_CHEST_WINNER_ANONYMOUS"));
      igSameLine(0,-1);igTextDisabled("\xc2\xb7 %s \xc2\xb7 %s",title,ago);
      igEndGroup();igPopID();}
    igEndChild();}
  igSpacing();igPushTextWrapPos(igGetCursorPosX()+520);igTextDisabled("%s",LocalizeText("TEXT_CHEST_WINNERS_PRIVACY"));igPopTextWrapPos();igSpacing();
  const char* close=LocalizeText("TEXT_CLOSE_7D9EB7AC");center_row(action_width(close));
  if(igButton(close,(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  igEndPopup();
}
// The button on every chest page; its own New bubble until clicked.
static void chest_winners_button(void){
  const char* label=LocalizeText("TEXT_CHEST_WINNERS");bool fresh=!ui_settings_seen(CHEST_WINNERS_KEY);
  float w=action_width(label)+(fresh?ui_settings_new_bubble_width()+4:0);
  igSameLine(0,-1);ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,room.x-w));
  if(igButton(label,(ImVec2){0,0})){chest_winners_request=true;ui_settings_mark_seen(CHEST_WINNERS_KEY);}
  if(igIsItemHovered(0))chest_tip("%s",LocalizeText("TEXT_CHEST_WINNERS_HINT"));
  if(fresh){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+4,lo.y,hi.y-lo.y,CHEST_WINNERS_KEY);}
}

// A Choice crate (S11): its options side by side, no roll; the one picked is what it gives.
static int chest_choice_picked[4]={-1,-1,-1,-1};
static bool chest_choice_chest(int code,int* kind,int* tier){if(code<=30010||code>=30000+SOCIAL_CHEST_KINDS*10+5)return false;*kind=(code-30000)/10;*tier=(code-30000)%10;return *kind>=1&&*tier>=1&&*tier<=4;}
static void chest_choice_name(const social_snapshot* d,const social_chest_reward* x,char* out,size_t size){
  int k,t;if(chest_choice_chest(x->kind,&k,&t)){chest_title(k,t,out,size);return;}
  if(x->kind>=SOCIAL_ITEM_VIP7&&x->kind<=SOCIAL_ITEM_VIP_PERMANENT){snprintf(out,size,"%s",gift_item_name(x->kind));return;}
  chest_reward_name(d,x,out,size);
}
static void chest_choice_body(const social_snapshot* d,int tier){
  if(tier<1||tier>4)return;
  int held=d->wallet.choice_crates[tier-1],n=d->wallet.choice_option_count[tier-1];const social_chest_reward* o=d->wallet.choice_options[tier-1];
  int* picked=&chest_choice_picked[tier-1];if(*picked>=n)*picked=-1;
  ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);float art=fminf(150,room.x*.6f);igDummy((ImVec2){room.x,art*.75f});
  chest_draw(igGetWindowDrawList(),(ImVec2){at.x+room.x*.5f,at.y+art*.4f},art,SOCIAL_CHEST_CHOICE,tier,0,.2f+.1f*sinf((float)igGetTime()*2.5f),1,(float)igGetTime());
  char text[96];snprintf(text,sizeof(text),LocalizeText("TEXT_GIFT_IN_INVENTORY"),held);centered_heading(text,(ImVec4){1,.82f,.48f,1});
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CHOICE_CRATE_HINT"));igPopTextWrapPos();igSpacing();
  if(!n){igTextDisabled("%s",LocalizeText("TEXT_CHOICE_CRATE_EMPTY"));return;}
  igGetContentRegionAvail(&room);float gap=8,side=fminf(72,fmaxf(48,(room.x-3*gap)/4));int columns=(int)((room.x+gap)/(side+gap));if(columns<1)columns=1;
  float grid=columns*side+(columns-1)*gap;
  for(int i=0;i<n;i++){igPushID_Int(i);if(i%columns)igSameLine(0,gap);else igSetCursorPosX(igGetCursorPosX()+(room.x-grid)*.5f);
    igGetCursorScreenPos(&at);bool hit=igInvisibleButton("##choice_option",(ImVec2){side,side},0),hov=igIsItemHovered(0);ImDrawList* draw=igGetWindowDrawList();
    const social_chest_reward* x=&o[i];int k,t;
    if(chest_choice_chest(x->kind,&k,&t)){ImVec4 rc=chest_rarity_color(x->rarity);
      ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+side,at.y+side},rfx_u32((ImVec4){rc.x*.3f,rc.y*.3f,rc.z*.3f,1},1),6,0);ImDrawList_AddRect(draw,at,(ImVec2){at.x+side,at.y+side},rfx_u32(rc,1),6,0,1.2f);
      chest_draw(draw,(ImVec2){at.x+side*.5f,at.y+side*.55f},side*.68f,k,t,hov?.12f:0,hov?.3f:0,1,(float)igGetTime());}
    else chest_reward_icon(d,draw,at,side,x,1);
    if(*picked==i){rfx_glow(draw,(ImVec2){at.x+side*.5f,at.y+side*.5f},side*.8f,(ImVec4){1,.85f,.35f,1},.35f);ImDrawList_AddRect(draw,(ImVec2){at.x-2,at.y-2},(ImVec2){at.x+side+2,at.y+side+2},0xff40d8ff,8,0,3);}
    else if(hov)ImDrawList_AddRect(draw,at,(ImVec2){at.x+side,at.y+side},0x90ffffff,6,0,1.5f);
    if(hov){char name[192];chest_choice_name(d,x,name,sizeof(name));chest_tip("%s",name);igSetMouseCursor(ImGuiMouseCursor_Hand);}
    if(hit)*picked=*picked==i?-1:i;
    igPopID();}
  igSpacing();
  if(*picked>=0){char name[192];chest_choice_name(d,&o[*picked],name,sizeof(name));centered_heading(name,chest_rarity_color(o[*picked].rarity));}
  else centered_heading(LocalizeText("TEXT_CHOICE_CRATE_PICK"),(ImVec4){.6f,.65f,.72f,1});
  // Several crates take the same pick at once, like Open N on other chests (backend caps it at 50).
  static int amount=1;int most=held>50?50:held;if(amount>most)amount=most;if(amount<1)amount=1;
  if(most>1){igGetContentRegionAvail(&room);igSetNextItemWidth(room.x);igSliderInt("##choice_amount",&amount,1,most,LocalizeLegacyText("Open %d"),0);}
  const char* select=LocalizeText("TEXT_CHOICE_CRATE_SELECT");center_row(action_width(select));
  igBeginDisabled(*picked<0||!d->available||held<1);
  if(colored_action(select,true)){const social_chest_reward* x=&o[*picked];
    if(run((social_command){.action=SOCIAL_CHOOSE_CHEST,.item_id=(social_id)tier,.value=x->kind,.team_id=(social_id)x->amount,.duration_seconds=amount})){
      char name[192],many[208],line[256];chest_choice_name(d,x,name,sizeof(name));
      if(amount>1)snprintf(many,sizeof(many),"%dx %s",amount,name);else snprintf(many,sizeof(many),"%s",name);
      snprintf(line,sizeof(line),LocalizeText("TEXT_CHOICE_CRATE_PICKED"),many);show_toast(line,false);
      ui_settings_mark_seen("CHOICE_CRATES");*picked=-1;}}
  igEndDisabled();
}

// The Chest Lab (developers and debug builds): opens any chest, any number, rolled locally with the real tables
// and the real catalog. Nothing is bought or given.
static bool chest_lab_allowed(const social_snapshot* d){
#ifdef TDEBUG
  (void)d;return true;
#else
  const social_profile* me=social_get_profile(d,d->self_id);return me&&me->community_role>=3;
#endif
}
static void chest_lab_page(const social_snapshot* d){
  static int kind=SOCIAL_CHEST_VIP,tier=1,count=1;
  igTextColored((ImVec4){1,.55f,.3f,1},"%s",LocalizeLegacyText("Chest Lab"));
  igTextDisabled("%s",LocalizeLegacyText("Test chests without buying them: pick one, open as many as you like. Nothing is given."));
  igTextDisabled("%s",d->wallet.chest_info.known?LocalizeLegacyText("Using the server's drop tables."):LocalizeLegacyText("The server sends no chest tables yet: using the built-in ones."));
  igSpacing();
  // Every chest, to look at; clicking one picks it.
  ImVec2 room;igGetContentRegionAvail(&room);float cell=fminf(130,(room.x-5*8)/6);
  for(int t=1;t<=4;t++)for(int k=1;k<=SOCIAL_CHEST_KINDS;k++){if(k>1)igSameLine(0,8);igPushID_Int(k*10+t);ImVec2 at;igGetCursorScreenPos(&at);
    bool hit=igInvisibleButton("##lab_chest",(ImVec2){cell,cell*.72f},0),hov=igIsItemHovered(0),sel=k==kind&&t==tier;ImDrawList* draw=igGetWindowDrawList();
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+cell,at.y+cell*.72f},sel?0x40ffa04c:hov?0x20ffffff:0x10ffffff,8,0);if(sel)ImDrawList_AddRect(draw,at,(ImVec2){at.x+cell,at.y+cell*.72f},0xffffa04c,8,0,2);
    chest_draw(draw,(ImVec2){at.x+cell*.5f,at.y+cell*.36f},cell*.62f,k,t,hov?.15f:0,hov?.3f:0,1,(float)igGetTime());
    if(hov){char title[96];chest_title(k,t,title,sizeof(title));chest_tip("%s",title);}
    if(hit){kind=k;tier=t;}igPopID();}
  igSpacing();
  char title[96];chest_title(kind,tier,title,sizeof(title));igTextColored(chest_tier_look(tier).light,"%s",title);
  igSetNextItemWidth(220);igSliderInt(LocalizeLegacyText("How many"),&count,1,50,"%d",0);
  const char* open=LocalizeLegacyText("Open (test)");igSameLine(0,12);if(colored_action(open,true))chest_fx_begin(d,kind,tier,count,true);
  igSameLine(0,8);if(igButton(LocalizeLegacyText("Bought animation"),(ImVec2){0,0})){rfx_batch batch={.count=count<5?count:5};for(int i=0;i<batch.count;i++)batch.items[i].chest=kind*8+tier;rfx_wait w={.batch=batch,.from=reward_fx_button_center()};if(reward_fx_enabled())rfx_fly(&w);}
  if(igIsItemHovered(0))chest_tip("%s",LocalizeLegacyText("Plays the animation a purchase shows (nothing is bought)."));
  // A quick tally of many rolls, to check the odds.
  igSpacing();igSeparatorText(LocalizeLegacyText("Odds check"));
  static int tally[CHEST_RARITIES+1],rolled;static int tally_kind,tally_tier;
  if(igButton(LocalizeLegacyText("Roll 1000 chests"),(ImVec2){0,0})){static social_chest_open o;memset(tally,0,sizeof(tally));rolled=0;tally_kind=kind;tally_tier=tier;
    for(int i=0;i<20;i++){chest_lab_roll(d,kind,tier,50,&o);for(int j=0;j<o.item_count;j++){tally[o.items[j].miss?CHEST_RARITIES:o.items[j].rarity]++;rolled++;}}}
  if(rolled){char t2[96];chest_title(tally_kind,tally_tier,t2,sizeof(t2));igTextDisabled("%s: %d %s",t2,rolled,LocalizeLegacyText("items"));
    if(igBeginTable("##lab_tally",2,ImGuiTableFlags_SizingFixedFit,(ImVec2){0,0},0)){
      for(int r=CHEST_RARITIES;r>=0;r--){igTableNextRow(0,0);igTableNextColumn();bool none=r==CHEST_RARITIES;igTextColored(none?(ImVec4){.55f,.58f,.62f,1}:chest_rarity_color(r),"%s",none?LocalizeLegacyText("Nothing"):chest_rarity_name(r));
        igTableNextColumn();igText("%5.2f%%",100.f*tally[r]/rolled);}
      igEndTable();}}
}
