#ifndef VLITHER_SEASONAL_THEME_H
#define VLITHER_SEASONAL_THEME_H
#include <math.h>
#include <stddef.h>
#include <stdint.h>
// Procedural decorations only: no external assets, downloads, hit boxes or account data.
enum {SPECIAL_CUSTOM,SPECIAL_WINTER,SPECIAL_AUTUMN,SPECIAL_SUMMER,SPECIAL_SPRING,SPECIAL_NEW_YEAR,SPECIAL_HALLOWEEN,SPECIAL_EASTER,SPECIAL_THEMES};
// Spider eggs (Halloween) and surfers (Summer) were added 2026-10-31; the first twelve keep their order so saved themes migrate.
enum {ENTITY_SNOW,ENTITY_LEAVES,ENTITY_FIREFLIES,ENTITY_PETALS,ENTITY_FIREWORKS,ENTITY_WEBS,ENTITY_PUMPKINS,ENTITY_SPIDERS,ENTITY_EGGS,ENTITY_BUNNIES,ENTITY_BUTTERFLIES,ENTITY_CONFETTI,ENTITY_SPIDEREGGS,ENTITY_SURFERS,SPECIAL_ENTITIES};
#define SPECIAL_ENTITIES_LEGACY 12
typedef struct {int theme,motion,decorations;float speed;int count[SPECIAL_ENTITIES_LEGACY];} seasonal_theme_v1;
typedef struct {int theme,motion,decorations;float speed;int count[SPECIAL_ENTITIES_LEGACY];int automatic,hemisphere;} seasonal_theme_v9;
// holiday: celebrate holidays for the week automatically; holiday_* persist the non-destructive restore (see seasonal_apply_holiday).
typedef struct {int theme,motion,decorations;float speed;int count[SPECIAL_ENTITIES];int automatic,hemisphere;int holiday,holiday_seen,holiday_active,holiday_return;} seasonal_theme;
static const char* seasonal_names[]={"TEXT_SPECIAL_CUSTOM","TEXT_SPECIAL_WINTER","TEXT_SPECIAL_AUTUMN","TEXT_SPECIAL_SUMMER","TEXT_SPECIAL_SPRING","TEXT_SPECIAL_NEW_YEAR","TEXT_SPECIAL_HALLOWEEN","TEXT_SPECIAL_EASTER"};
static const char* seasonal_entities[]={"TEXT_SPECIAL_SNOW","TEXT_SPECIAL_LEAVES","TEXT_SPECIAL_FIREFLIES","TEXT_SPECIAL_PETALS","TEXT_SPECIAL_FIREWORKS","TEXT_SPECIAL_WEBS","TEXT_SPECIAL_PUMPKINS","TEXT_SPECIAL_SPIDERS","TEXT_SPECIAL_EGGS","TEXT_SPECIAL_BUNNIES","TEXT_SPECIAL_BUTTERFLIES","TEXT_SPECIAL_CONFETTI","TEXT_SPECIAL_SPIDEREGGS","TEXT_SPECIAL_SURFERS"};
static const int seasonal_limits[]={96,64,64,64,8,4,10,6,12,6,12,80,8,4};
static const unsigned seasonal_masks[]={0,1<<ENTITY_SNOW,1<<ENTITY_LEAVES,(1<<ENTITY_FIREFLIES)|(1<<ENTITY_SURFERS),(1<<ENTITY_PETALS)|(1<<ENTITY_BUTTERFLIES),(1<<ENTITY_FIREWORKS)|(1<<ENTITY_CONFETTI),(1<<ENTITY_WEBS)|(1<<ENTITY_PUMPKINS)|(1<<ENTITY_SPIDERS)|(1<<ENTITY_SPIDEREGGS),(1<<ENTITY_EGGS)|(1<<ENTITY_BUNNIES)|(1<<ENTITY_PETALS)};
static inline seasonal_theme seasonal_default(void){return (seasonal_theme){.motion=1,.decorations=1,.speed=1,.count={40,22,26,28,4,2,4,3,7,2,5,30,3,1},.holiday=1};}
static inline int seasonal_valid(const seasonal_theme* s){if(s->automatic<0||s->automatic>1||s->holiday<0||s->holiday>1||s->hemisphere<0||s->hemisphere>2||s->theme<0||s->theme>=SPECIAL_THEMES||s->holiday_seen<0||s->holiday_seen>=SPECIAL_THEMES||s->holiday_active<0||s->holiday_active>=SPECIAL_THEMES||s->holiday_return<0||s->holiday_return>=SPECIAL_THEMES||s->motion<0||s->motion>1||s->decorations<0||s->decorations>1||!isfinite(s->speed)||s->speed<.25f||s->speed>2)return 0;for(int i=0;i<SPECIAL_ENTITIES;i++)if(s->count[i]<0||s->count[i]>seasonal_limits[i])return 0;return 1;}
// Local-calendar windows. Holidays take priority for seven dates starting on the holiday.
static inline int seasonal_day_of_year(int year,int month,int day){const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};int n=day;for(int m=1;m<month;m++)n+=days[m-1]+(m==2&&(year%4==0&&(year%100!=0||year%400==0)));return n;}
static inline void seasonal_easter(int y,int* month,int* day){int a=y%19,b=y/100,c=y%100,d=b/4,e=b%4,f=(b+8)/25,g=(b-f+1)/3,h=(19*a+b-d-g+15)%30,i=c/4,k=c%4,l=(32+2*e+2*i-h-k)%7,m=(a+11*h+22*l)/451,n=h+l-7*m+114;*month=n/31;*day=n%31+1;}
// 0 when the date is not inside a seven-day holiday window; otherwise the holiday theme id.
static inline int seasonal_holiday_for_date(int year,int month,int day){
 if(month==1&&day<=7)return SPECIAL_NEW_YEAR;
 int n=seasonal_day_of_year(year,month,day),h=seasonal_day_of_year(year,10,31);if(n>=h&&n<h+7)return SPECIAL_HALLOWEEN;
 int em,ed;seasonal_easter(year,&em,&ed);h=seasonal_day_of_year(year,em,ed);if(n>=h&&n<h+7)return SPECIAL_EASTER;
 return 0;
}
static inline int seasonal_for_date(int year,int month,int day,int southern){
 int holiday=seasonal_holiday_for_date(year,month,day);if(holiday)return holiday;
 int result=month==12||month<=2?SPECIAL_WINTER:month<=5?SPECIAL_SPRING:month<=8?SPECIAL_SUMMER:SPECIAL_AUTUMN;
 if(southern)result=result==SPECIAL_WINTER?SPECIAL_SUMMER:result==SPECIAL_SUMMER?SPECIAL_WINTER:result==SPECIAL_SPRING?SPECIAL_AUTUMN:SPECIAL_SPRING;
 return result;
}
// Non-destructive holiday weeks for users who are not on the automatic calendar. Mutates s so the caller can persist it.
static inline void seasonal_apply_holiday(seasonal_theme* s,int year,int month,int day){
 if(s->automatic||!s->holiday)return;int h=seasonal_holiday_for_date(year,month,day);
 if(h!=s->holiday_seen){s->holiday_seen=h;if(h){s->holiday_return=s->theme;s->holiday_active=h;s->theme=h;}else if(s->holiday_active){s->theme=s->holiday_return;s->holiday_active=0;}}
}
// The user picked a theme themselves; a holiday week in progress keeps their choice once it ends.
static inline void seasonal_note_manual(seasonal_theme* s,int theme){s->theme=theme;if(s->holiday_active){s->holiday_active=0;s->holiday_return=theme;}}
static inline int seasonal_southern_country(const char* country){const char* codes[]={"AR","AU","BO","BR","BW","CL","FJ","LS","MG","MU","MZ","NA","NZ","PE","PF","PG","PY","SB","SZ","TO","UY","VU","ZA","ZM","ZW"};for(unsigned i=0;i<sizeof(codes)/sizeof(codes[0]);i++)if(country&&country[0]==codes[i][0]&&country[1]==codes[i][1])return 1;return 0;}
// Background, gradient end, button, highlight, text. Inputs follow the button grade.
static const unsigned seasonal_palettes[][5]={{0},{0x101f35,0x244968,0x263f56,0x3989bf,0xf3fbff},{0x281b18,0x573023,0x503026,0xaf6634,0xffedda},{0x092b35,0x19576a,0x205060,0xd69532,0xfff8e9},{0x142c2a,0x325b49,0x305247,0xb55b8d,0xfff7fc},{0x11162d,0x35274d,0x34304a,0xb68a38,0xfff5d5},{0x191326,0x38203d,0x39273e,0xb96023,0xfff0d9},{0x23243c,0x4d3859,0x48425e,0xa46b9f,0xfff7fc}};
static inline float seasonal_hash(int i){unsigned x=(unsigned)i*747796405u+2891336453u;x=((x>>((x>>28)+4))^x)*277803737u;return ((x>>22)^x)/(float)UINT32_MAX;}
static inline ImU32 seasonal_color(unsigned rgb,float a){return ((ImU32)(fmaxf(0,fminf(1,a))*255)<<24)|((rgb&255)<<16)|(rgb&0xff00)|((rgb>>16)&255);}
static inline void seasonal_web(ImDrawList* d,ImVec2 p,float size,int right,int bottom){
 ImU32 col=seasonal_color(0xdad1e8,.38f);float dx=right?-1:1,dy=bottom?-1:1;
 for(int i=0;i<5;i++){float a=i*1.5707963f/4;ImDrawList_AddLine(d,p,(ImVec2){p.x+cosf(a)*size*dx,p.y+sinf(a)*size*dy},col,1);}
 for(int r=1;r<=3;r++)for(int i=0;i<4;i++){float a=i*1.5707963f/4,b=(i+1)*1.5707963f/4,rad=size*r/3;ImDrawList_AddLine(d,(ImVec2){p.x+cosf(a)*rad*dx,p.y+sinf(a)*rad*dy},(ImVec2){p.x+cosf(b)*rad*dx,p.y+sinf(b)*rad*dy},col,1);}
}
static inline void seasonal_leaf(ImDrawList* d,ImVec2 p,float size,float angle,ImU32 col){float x=cosf(angle)*size,y=sinf(angle)*size;ImDrawList_AddQuadFilled(d,(ImVec2){p.x-x,p.y-y},(ImVec2){p.x-y*.45f,p.y+x*.45f},(ImVec2){p.x+x,p.y+y},(ImVec2){p.x+y*.45f,p.y-x*.45f},col);ImDrawList_AddLine(d,(ImVec2){p.x-x*1.25f,p.y-y*1.25f},(ImVec2){p.x+x*.7f,p.y+y*.7f},seasonal_color(0x714b2a,.6f),1);}
// A point of a shape drawn around c, turned by angle (clockwise on screen).
static inline ImVec2 seasonal_turn(ImVec2 c,float x,float y,float angle){float co=cosf(angle),si=sinf(angle);return (ImVec2){c.x+x*co-y*si,c.y+x*si+y*co};}
static inline void seasonal_egg(ImDrawList* d,ImVec2 p,float r,int i,float scale,float alpha,float angle){r*=scale;ImU32 col=seasonal_color(i%2?0xe7b7da:0xa8d9ce,.9f*alpha);ImDrawList_AddEllipseFilled(d,p,(ImVec2){r*.7f,r},col,angle,20);ImDrawList_AddLine(d,seasonal_turn(p,-r*.5f,0,angle),seasonal_turn(p,r*.5f,0,angle),seasonal_color(0xfff2b2,.9f*alpha),2);for(int j=-1;j<=1;j++)ImDrawList_AddCircleFilled(d,seasonal_turn(p,j*r*.3f,-r*.35f,angle),1.5f,seasonal_color(0xffffff,.8f*alpha),6);}
static inline void seasonal_bunny(ImDrawList* d,ImVec2 p,float r,float scale,float alpha,int scared){r*=scale;ImU32 col=seasonal_color(0xf2e7e5,.9f*alpha);ImDrawList_AddEllipseFilled(d,(ImVec2){p.x-r*.38f,p.y-r*1.1f},(ImVec2){r*.25f,r*.8f},col,-.15f,16);ImDrawList_AddEllipseFilled(d,(ImVec2){p.x+r*.38f,p.y-r*1.1f},(ImVec2){r*.25f,r*.8f},col,.15f,16);ImDrawList_AddCircleFilled(d,p,r,col,20);float eye=scared?1.7f:1.3f;for(int i=-1;i<=1;i+=2)ImDrawList_AddCircleFilled(d,(ImVec2){p.x+i*r*.35f,p.y-r*.1f},eye,seasonal_color(0x45302d,alpha),8);ImDrawList_AddCircleFilled(d,(ImVec2){p.x,p.y+r*.2f},2,seasonal_color(0xdd8eaa,alpha),8);}
static inline void seasonal_pumpkin(ImDrawList* d,ImVec2 p,float r,float scale,float alpha){r*=scale;for(int i=-1;i<=1;i++)ImDrawList_AddEllipseFilled(d,(ImVec2){p.x+i*r*.4f,p.y},(ImVec2){r*.6f,r*.75f},seasonal_color(i?0xc56820:0xe58b29,.95f*alpha),0,18);ImDrawList_AddLine(d,(ImVec2){p.x,p.y-r*.6f},(ImVec2){p.x+3,p.y-r},seasonal_color(0x779c55,alpha),3);for(int i=-1;i<=1;i+=2)ImDrawList_AddTriangleFilled(d,(ImVec2){p.x+i*r*.35f,p.y-r*.25f},(ImVec2){p.x+i*r*.35f-3,p.y+1},(ImVec2){p.x+i*r*.35f+3,p.y+1},seasonal_color(0x382035,alpha));ImDrawList_AddLine(d,(ImVec2){p.x-r*.3f,p.y+r*.3f},(ImVec2){p.x+r*.3f,p.y+r*.3f},seasonal_color(0x382035,alpha),2);}
// A speckled egg sac; crack 0..1 opens a jagged split for the spider to leave through.
static inline void seasonal_spider_egg(ImDrawList* d,ImVec2 p,float r,float scale,float alpha,float crack,float angle){r*=scale;ImDrawList_AddEllipseFilled(d,p,(ImVec2){r*.85f,r},seasonal_color(0xd7cfe0,.88f*alpha),angle,18);for(int j=0;j<5;j++)ImDrawList_AddCircleFilled(d,seasonal_turn(p,(seasonal_hash(j*7+1)-.5f)*r,(seasonal_hash(j*7+3)-.5f)*r*1.2f,angle),1,seasonal_color(0xb7a9c6,.8f*alpha),6);if(crack>0){float yy=-r;ImVec2 prev=seasonal_turn(p,0,-r,angle);for(int k=0;k<4;k++){yy+=r*2/4;ImVec2 next=seasonal_turn(p,(k%2?1:-1)*crack*r*.5f,yy,angle);ImDrawList_AddLine(d,prev,next,seasonal_color(0x2a2033,.8f*alpha),1.4f);prev=next;}}}
// Eggs stand in little groups of two to four that lean on each other (three or four: one rests on top); spider sacs
// hang the same way from a window's top edge. Fills n slots: centre, tilt, size, drawn behind, where it rests or hangs.
typedef struct {ImVec2 pos,anchor;float angle,scale;int behind;} seasonal_egg_slot;
static inline void seasonal_egg_clusters(int n,float left,float width,float edge,float r,int hang,int seed,seasonal_egg_slot* out){
 int sizes[32],groups=0,remaining=n;while(remaining>0&&groups<32){int m=2+(int)(seasonal_hash(seed*13+groups)*3);if(m>4)m=4;if(m>remaining)m=remaining;if(remaining-m==1)m+=m<4?1:-1;sizes[groups++]=m;remaining-=m;}
 float margin=r*2.5f,span=fmaxf(0,width-margin*2);int slot=0;
 for(int k=0;k<groups;k++){int m=sizes[k],b=m==4?3:m==3?2:m;float cx=left+margin+span*(k+.5f)/groups+(seasonal_hash(seed*7+k)-.5f)*span/groups*.3f;
  for(int i=0;i<m&&slot<n;i++){float x,base,tilt,scale=1;int behind=0;
   if(i<b){float o=i-(b-1)*.5f;x=cx+o*r*1.3f;base=edge;tilt=-o*.32f;}else{x=cx+(b==3?(seasonal_hash(seed+k*5)>.5f?.65f:-.65f)*r:0);base=hang?edge+r*1.6f:edge-r*1.25f;tilt=(seasonal_hash(seed*3+k)-.5f)*.3f;scale=.9f;behind=!hang;}
   float ax=hang?-sinf(tilt):sinf(tilt),ay=hang?cosf(tilt):-cosf(tilt);out[slot++]=(seasonal_egg_slot){{x+ax*r*scale,base+ay*r*scale},{x,base},tilt,scale,behind};}}
}
static inline void seasonal_chick(ImDrawList* d,ImVec2 p,float r,float scale,float alpha,int dead){r*=scale;ImDrawList_AddEllipseFilled(d,p,(ImVec2){r,r*.9f},seasonal_color(0xffd968,.93f*alpha),0,18);ImDrawList_AddCircleFilled(d,(ImVec2){p.x,p.y-r*.9f},r*.6f,seasonal_color(0xffe27f,.93f*alpha),16);ImDrawList_AddTriangleFilled(d,(ImVec2){p.x+r*.5f,p.y-r*.9f},(ImVec2){p.x+r,p.y-r*.8f},(ImVec2){p.x+r*.5f,p.y-r*.65f},seasonal_color(0xf0923a,alpha));if(dead){ImDrawList_AddLine(d,(ImVec2){p.x-r*.3f,p.y-r*1.05f},(ImVec2){p.x+r*.05f,p.y-r*.75f},seasonal_color(0x5a4020,alpha),1.3f);ImDrawList_AddLine(d,(ImVec2){p.x-r*.3f,p.y-r*.75f},(ImVec2){p.x+r*.05f,p.y-r*1.05f},seasonal_color(0x5a4020,alpha),1.3f);}else ImDrawList_AddCircleFilled(d,(ImVec2){p.x-r*.2f,p.y-r},1.4f,seasonal_color(0x3a2a12,alpha),6);}
// Rising water with a wavy surface for Summer panels and large buttons.
static inline void seasonal_water(ImDrawList* d,ImVec2 a,ImVec2 b,float t,float fill){float surf=b.y-(b.y-a.y)*fill;for(float x=a.x;x<b.x;x+=6){float nx=fminf(x+6,b.x),top=surf+sinf(t*1.6f+x*.07f)*2.2f;ImDrawList_AddRectFilled(d,(ImVec2){x,top},(ImVec2){nx,b.y},seasonal_color(0x3f9fc0,.28f),0,0);}for(float x=a.x;x<b.x;x+=6){float nx=fminf(x+6,b.x),top=surf+sinf(t*1.6f+x*.07f)*2.2f,ntop=surf+sinf(t*1.6f+nx*.07f)*2.2f;ImDrawList_AddLine(d,(ImVec2){x,top},(ImVec2){nx,ntop},seasonal_color(0xbdeef7,.67f),1.5f);}}
// A surfer standing on his board at p on the water: tilt follows the wave, crouch 0..1 bends his knees, arm -1..1 swings
// his arms for balance. sink 0..1 drops and turns him under as he drowns, with bubbles instead of spray.
static inline void seasonal_surfer(ImDrawList* d,ImVec2 p,float scale,float alpha,float sink,float tilt,float crouch,float arm,float t){
 ImVec2 o={p.x,p.y+sink*18};float a=tilt+sink*1.2f,s=scale,k=crouch*3,hip=-11+k,knee=-6+k*.5f,shoulder=hip-6.5f;
 #define SURF(x,y) seasonal_turn(o,(x)*s,(y)*s,a)
 ImU32 board=seasonal_color(0xe9d9b5,alpha),legs=seasonal_color(0x28506a,alpha),skin=seasonal_color(0xf0c08a,alpha);
 ImDrawList_AddLine(d,SURF(-11,0),SURF(10,0),board,3);ImDrawList_AddLine(d,SURF(10,0),SURF(12.5f,-2),board,3);ImDrawList_AddLine(d,SURF(-11,1.4f),SURF(10,1.4f),seasonal_color(0xc7684a,.67f*alpha),1);
 for(int side=-1;side<=1;side+=2){ImDrawList_AddLine(d,SURF(side*4,-1),SURF(side*(3+crouch),knee),legs,2.2f);ImDrawList_AddLine(d,SURF(side*(3+crouch),knee),SURF(0,hip),legs,2.2f);}
 ImDrawList_AddLine(d,SURF(0,hip),SURF(1.2f,shoulder),seasonal_color(0x2f6d8c,alpha),3);ImDrawList_AddLine(d,SURF(1,shoulder),SURF(-7,shoulder+1+arm*3),skin,1.8f);ImDrawList_AddLine(d,SURF(1.2f,shoulder),SURF(8.5f,shoulder+.5f-arm*3),skin,1.8f);
 ImDrawList_AddCircleFilled(d,SURF(1.8f,shoulder-3.2f),2.5f*s,skin,10);ImDrawList_AddEllipseFilled(d,SURF(1.2f,shoulder-4.6f),(ImVec2){2.6f*s,1.3f*s},seasonal_color(0x5a3a20,alpha),a,10);
 #undef SURF
 if(sink<=0)for(int n=0;n<4;n++){float ph=fmodf(t*1.7f+n*.25f,1);ImDrawList_AddCircleFilled(d,(ImVec2){p.x-12*s-ph*10,p.y-2-ph*5+sinf((float)n)*1.5f},1.6f*(1-ph)+.4f,seasonal_color(0xe6f8ff,.7f*alpha*(1-ph)),6);}
 else for(int n=0;n<3;n++){float ph=fmodf(sink+n*.3f,1);ImDrawList_AddCircleFilled(d,(ImVec2){p.x+(n-1)*4,p.y-ph*10},1.5f*(1-ph)+.5f,seasonal_color(0xffffff,.5f*(1-ph)),6);}
}
// Flying debris for an exploding pumpkin, driven by the death timer death (0..1).
static inline void seasonal_pumpkin_burst(ImDrawList* d,ImVec2 p,float death,int seed){for(int k=0;k<8;k++){float a=k*0.7853982f+seasonal_hash(seed*31+k),reach=death*(14+seasonal_hash(seed*7+k)*10);ImVec2 q={p.x+cosf(a)*reach,p.y+sinf(a)*reach-death*death*8+death*18};ImDrawList_AddCircleFilled(d,q,3*(1-death)+1,seasonal_color(0xc56820-k*0x040000,1-death),8);}}
static inline void seasonal_button_paint(ImDrawList* d,ImVec2 a,ImVec2 b,const seasonal_theme* s){
 if(!s->decorations||b.x-a.x<20||b.y-a.y<15)return;
 if(s->theme==SPECIAL_WINTER){ImU32 frost=seasonal_color(0xd9f4ff,.75f);float grow=fminf(2.2f,(b.x-a.x)/90+.7f),ice=b.y-a.y>36?3:0;ImDrawList_AddLine(d,(ImVec2){a.x+4,a.y+1},(ImVec2){b.x-4,a.y+1},frost,1.5f*grow);for(int j=0;j<3;j++){float x=a.x+(b.x-a.x)*(j+1)/4;ImDrawList_AddTriangleFilled(d,(ImVec2){x-2*grow,a.y+1},(ImVec2){x+2*grow,a.y+1},(ImVec2){x,a.y+(4+j%2*3+ice)*grow},frost);}}
 if(s->theme==SPECIAL_SUMMER&&b.x-a.x>60&&b.y-a.y>44)seasonal_water(d,a,b,(float)0,.28f);
 if(s->theme==SPECIAL_HALLOWEEN&&s->count[ENTITY_WEBS])seasonal_web(d,(ImVec2){b.x-2,a.y+2},fminf(15,(b.y-a.y)*.55f),1,0);
}
// Ambient, non-interactive layers. Pumpkins, eggs, spider eggs and the live creatures are drawn separately
// (see social_modern.inc) so they can be clicked; this keeps the flowing particles and fixed trims.
static inline void seasonal_panel_paint(ImDrawList* d,ImVec2 a,ImVec2 b,const seasonal_theme* s,double time){
 if(!s->theme)return;float w=b.x-a.x,h=b.y-a.y,t=s->motion?(float)fmod(time*s->speed,10000):0;
 int particle=s->theme==SPECIAL_WINTER?ENTITY_SNOW:s->theme==SPECIAL_AUTUMN?ENTITY_LEAVES:s->theme==SPECIAL_SUMMER?ENTITY_FIREFLIES:s->theme==SPECIAL_NEW_YEAR?ENTITY_CONFETTI:ENTITY_PETALS;
 if(s->theme!=SPECIAL_HALLOWEEN)for(int i=0;i<s->count[particle];i++){
  float seed=seasonal_hash(i+13),u=seasonal_hash(i+31),v=fmodf(seasonal_hash(i+71)+t*(.025f+seed*.025f),1),sway=sinf(t*.7f+i)*10;
  ImVec2 p={a.x+u*w+sway,a.y+v*h};float r=2+seed*3;
  if(particle==ENTITY_SNOW){ImU32 c=seasonal_color(0xe5f6ff,.3f+seed*.4f);for(int k=0;k<3;k++){float an=k*1.0472f;ImDrawList_AddLine(d,(ImVec2){p.x-cosf(an)*r,p.y-sinf(an)*r},(ImVec2){p.x+cosf(an)*r,p.y+sinf(an)*r},c,1);}}
  else if(particle==ENTITY_LEAVES)seasonal_leaf(d,p,r*1.6f,t*.5f+i,seasonal_color(i%2?0xc68a3e:0xa95834,.65f));
  else if(particle==ENTITY_FIREFLIES){float glow=.25f+.25f*sinf(t*2+i);ImDrawList_AddCircleFilled(d,p,r*2,seasonal_color(0xffd986,glow*.16f),12);ImDrawList_AddCircleFilled(d,p,1.5f,seasonal_color(0xffe4a6,glow+.2f),8);}
  else if(particle==ENTITY_CONFETTI)ImDrawList_AddLine(d,p,(ImVec2){p.x+3,p.y+5},seasonal_color(i%2?0xffcf71:0xd6a7f7,.6f),2);
  else seasonal_leaf(d,p,r,t+i,seasonal_color(i%2?0xf3bfd3:0xf8dce7,.6f));
 }
 if(s->theme==SPECIAL_SPRING)for(int i=0;i<s->count[ENTITY_BUTTERFLIES];i++){ImVec2 p={a.x+w*seasonal_hash(i+191)+sinf(t*.4f+i)*20,a.y+h*(.2f+.6f*seasonal_hash(i+271))+cosf(t*.7f+i)*12};float wing=2+3*fabsf(sinf(t*5+i));for(int side=-1;side<=1;side+=2)ImDrawList_AddEllipseFilled(d,(ImVec2){p.x+side*wing,p.y},(ImVec2){wing,5},seasonal_color(i%2?0xd49ae1:0xeec984,.65f),side*.4f,12);}
 if(s->theme==SPECIAL_NEW_YEAR)for(int i=0;i<s->count[ENTITY_FIREWORKS];i++){
  float phase=fmodf(t*.32f+seasonal_hash(i+303),1),alpha=(1-phase)*.65f,reach=phase*fminf(w,h)*.2f;ImVec2 p={a.x+w*(.15f+.7f*seasonal_hash(i+401)),a.y+h*(.12f+.5f*seasonal_hash(i+501))};for(int k=0;k<14;k++){float angle=k*6.2831853f/14;ImDrawList_AddLine(d,(ImVec2){p.x+cosf(angle)*reach*.8f,p.y+sinf(angle)*reach*.8f},(ImVec2){p.x+cosf(angle)*reach,p.y+sinf(angle)*reach},seasonal_color(i%2?0xdab0fc:0xffdb86,alpha),1.5f);}}
 if(!s->decorations)return;
 if(s->theme==SPECIAL_SUMMER)seasonal_water(d,a,b,t,.18f);
 if(s->theme==SPECIAL_WINTER){ImDrawList_AddRectFilledMultiColor(d,(ImVec2){a.x,b.y-fminf(30,16+w*.012f)},b,seasonal_color(0xd4efff,0),seasonal_color(0xd4efff,0),seasonal_color(0xd4efff,.28f),seasonal_color(0xd4efff,.28f));int bumps=(int)fmaxf(4,w/90);for(int i=0;i<bumps;i++){float x=a.x+w*(i+.5f)/bumps;ImDrawList_AddCircleFilled(d,(ImVec2){x,b.y+4},10+seasonal_hash(i)*8,seasonal_color(0xd4efff,.22f),16);}}
 if(s->theme==SPECIAL_HALLOWEEN)for(int i=0;i<s->count[ENTITY_WEBS];i++)seasonal_web(d,(ImVec2){i%2?b.x-4:a.x+4,i/2?b.y-4:a.y+4},36+seasonal_hash(i+5)*15,i%2,i/2);
 if(s->theme==SPECIAL_SPRING)for(int i=0;i<9;i++){ImVec2 p={a.x+w*(i+.5f)/9,b.y-7};ImDrawList_AddLine(d,p,(ImVec2){p.x,b.y},seasonal_color(0x93bda2,.6f),1);for(int j=0;j<5;j++){float an=j*6.2831853f/5;ImDrawList_AddCircleFilled(d,(ImVec2){p.x+cosf(an)*3,p.y+sinf(an)*3},2,seasonal_color(0xeab5d2,.6f),8);}}
 if(s->theme==SPECIAL_SUMMER){ImVec2 sun={b.x-34,a.y+32};ImDrawList_AddCircleFilled(d,sun,12,seasonal_color(0xffd38a,.25f),24);for(int i=0;i<10;i++){float an=i*6.2831853f/10+t*.03f;ImDrawList_AddLine(d,(ImVec2){sun.x+cosf(an)*17,sun.y+sinf(an)*17},(ImVec2){sun.x+cosf(an)*24,sun.y+sinf(an)*24},seasonal_color(0xffd38a,.2f),2);}}
}
typedef struct {ImVec2 pos,velocity;float hide,angle;} seasonal_spider;
typedef struct {ImVec2 a,b;} seasonal_rect;
static inline void seasonal_spider_step(seasonal_spider* s,ImVec2 mouse,ImVec2 screen,const seasonal_rect* buttons,int count,float dt,int i,float time){
 if(s->pos.x<=0||s->pos.y<=0||s->pos.x>screen.x||s->pos.y>screen.y){s->pos=(ImVec2){screen.x*(.1f+.8f*seasonal_hash(i+61)),screen.y*(.15f+.7f*seasonal_hash(i+91))};}
 float dx=s->pos.x-mouse.x,dy=s->pos.y-mouse.y,d=hypotf(dx,dy),vx=cosf(time*.23f+i)*28,vy=sinf(time*.31f+i*2)*22;
 if(d<150&&d>.01f){vx=dx/d*180;vy=dy/d*180;s->hide=0;float nearest=320;ImVec2 target={0};bool found=false;for(int j=0;j<count;j++){ImVec2 p={(buttons[j].a.x+buttons[j].b.x)*.5f,(buttons[j].a.y+buttons[j].b.y)*.5f};float tx=p.x-s->pos.x,ty=p.y-s->pos.y,dist=hypotf(tx,ty);if(dist<nearest&&tx*dx+ty*dy>0&&hypotf(p.x-mouse.x,p.y-mouse.y)>110){nearest=dist;target=p;found=true;}}if(found&&nearest>1){vx=(target.x-s->pos.x)/nearest*180;vy=(target.y-s->pos.y)/nearest*180;}}
 for(int j=0;j<count;j++)if(s->pos.x>buttons[j].a.x-5&&s->pos.x<buttons[j].b.x+5&&s->pos.y>buttons[j].a.y-5&&s->pos.y<buttons[j].b.y+5){s->hide=fminf(1,s->hide+dt*6);break;}
 s->pos.x=fmaxf(3,fminf(screen.x-3,s->pos.x+vx*dt));s->pos.y=fmaxf(3,fminf(screen.y-3,s->pos.y+vy*dt));float target=atan2f(vy,vx)+1.5707963f;if(hypotf(s->velocity.x,s->velocity.y)<.01f)s->angle=target;else s->angle+=remainderf(target-s->angle,6.2831853f)*fminf(1,dt*12);s->velocity=(ImVec2){vx,vy};
 if(d>=150)s->hide=fmaxf(0,s->hide-dt*.5f);
}
// scale/alpha let a spider grow in and fade; squash 0..1 flattens it when stepped on.
static inline void seasonal_spider_paint_ex(ImDrawList* d,const seasonal_spider* s,float t,float scale,float alpha,float squash){if(alpha<.02f)return;int first=d->VtxBuffer.Size;ImU32 c=seasonal_color(0x251a30,alpha),edge=seasonal_color(0xbc98cc,.6f*alpha);ImVec2 p=s->pos;for(int side=-1;side<=1;side+=2)for(int i=0;i<4;i++){float y=(i-1.5f)*3,move=sinf(t*16+i*2)*2;ImVec2 knee={p.x+side*(9+move),p.y+y*1.7f};ImDrawList_AddLine(d,(ImVec2){p.x+side*3,p.y+y*.5f},knee,edge,1.2f);ImDrawList_AddLine(d,knee,(ImVec2){p.x+side*(13+move),p.y+y*2.7f+2},c,1.5f);}ImDrawList_AddEllipseFilled(d,p,(ImVec2){4.5f,6},c,0,16);ImDrawList_AddCircleFilled(d,(ImVec2){p.x,p.y-5},3,c,12);for(int side=-1;side<=1;side+=2)ImDrawList_AddCircleFilled(d,(ImVec2){p.x+side,p.y-6},.8f,seasonal_color(0xf0b882,alpha),6);float co=cosf(s->angle),si=sinf(s->angle),sx=scale*(1+squash*.5f),sy=scale*(1-squash*.8f);for(int i=first;i<d->VtxBuffer.Size;i++){ImVec2* q=&d->VtxBuffer.Data[i].pos;float x=(q->x-p.x)*sx,y=(q->y-p.y)*sy;q->x=p.x+x*co-y*si;q->y=p.y+x*si+y*co;}}
static inline void seasonal_spider_paint(ImDrawList* d,const seasonal_spider* s,float t){seasonal_spider_paint_ex(d,s,t,1,1-s->hide,0);}
// Clickable-decoration lifecycle, shared by the native renderer (see social_modern.inc).
enum {SEASON_PHASE_ALIVE,SEASON_PHASE_GROW,SEASON_PHASE_DYING,SEASON_PHASE_GONE};
enum {SEASON_KIND_PUMPKIN,SEASON_KIND_SPIDER,SEASON_KIND_SPIDEREGG,SEASON_KIND_EGG,SEASON_KIND_CHICK,SEASON_KIND_BUNNY,SEASON_KIND_SURFER};
typedef struct {int phase,kind,spawned;float scale,t,timer;} seasonal_life;
static inline float seasonal_death_time(int kind){const float table[]={.6f,1.2f,.5f,.5f,1,.9f,1.3f};return (kind>=0&&kind<7)?table[kind]:.8f;}
static inline seasonal_life seasonal_life_new(float delay){seasonal_life l={0};if(delay>0){l.phase=SEASON_PHASE_GONE;l.timer=delay;}else{l.phase=SEASON_PHASE_ALIVE;l.scale=1;}return l;}
static inline void seasonal_life_kill(seasonal_life* l){if(l->phase==SEASON_PHASE_ALIVE||l->phase==SEASON_PHASE_GROW){l->phase=SEASON_PHASE_DYING;l->t=0;}}
// Advance a lifecycle. Returns 1 while visible and fills scale/alpha/death; death<0 means "no death frame".
static inline int seasonal_life_step(seasonal_life* l,float dt,float respawn,float* scale,float* alpha,float* death){
 *death=-1;*scale=1;*alpha=1;
 if(l->phase==SEASON_PHASE_GROW){l->scale=fminf(1,l->scale+dt/.5f);*scale=l->scale;*alpha=l->scale;if(l->scale>=1)l->phase=SEASON_PHASE_ALIVE;return 1;}
 if(l->phase==SEASON_PHASE_ALIVE)return 1;
 if(l->phase==SEASON_PHASE_DYING){l->t+=dt/seasonal_death_time(l->kind);if(l->t>=1){l->phase=SEASON_PHASE_GONE;l->timer=respawn;return 0;}*death=l->t;return 1;}
 if(l->phase==SEASON_PHASE_GONE){l->timer-=dt;if(l->timer<=0){l->phase=SEASON_PHASE_GROW;l->scale=0;*scale=0;*alpha=0;return 1;}return 0;}
 return 1;
}
typedef struct {ImVec2 pos,velocity;float hide,angle,speed;int type,lane,has_hide_btn;seasonal_rect hide_btn;seasonal_life life;} seasonal_creature;
// Roaming behaviour: friendly animals approach the cursor; once scared (a friendly was killed) they flee like spiders,
// hide under buttons, and stay hidden there until the cursor leaves the button's neighbourhood.
static inline void seasonal_creature_step(seasonal_creature* s,ImVec2 mouse,ImVec2 screen,const seasonal_rect* buttons,int count,float dt,float time,int friendly,int scared){
 if(s->has_hide_btn){int visible=0;for(int j=0;j<count;j++)if(fabsf(buttons[j].a.x-s->hide_btn.a.x)<1&&fabsf(buttons[j].a.y-s->hide_btn.a.y)<1&&fabsf(buttons[j].b.x-s->hide_btn.b.x)<1&&fabsf(buttons[j].b.y-s->hide_btn.b.y)<1)visible=1;if(!visible){s->has_hide_btn=0;s->hide=0;}}

 if(s->type==SEASON_KIND_SURFER){s->pos.x+=s->speed*dt;if(s->pos.x>screen.x+30){s->pos.x=-30;s->pos.y=screen.y*(.55f+.3f*seasonal_hash((int)(time*3)+s->lane+9));}return;}
 if(s->pos.x<=0||s->pos.y<=0||s->pos.x>screen.x||s->pos.y>screen.y){s->pos=(ImVec2){screen.x*(.1f+.8f*seasonal_hash(s->lane+61)),screen.y*(.15f+.7f*seasonal_hash(s->lane+91))};}
 float dx=s->pos.x-mouse.x,dy=s->pos.y-mouse.y,d=hypotf(dx,dy),vx=cosf(time*.23f+s->lane)*26,vy=sinf(time*.31f+s->lane*2)*20;int flee=!friendly||scared;
 if(d<160&&d>.01f){if(flee){vx=dx/d*170;vy=dy/d*170;}else{vx=-dx/d*120;vy=-dy/d*120;}}
 int under=0;for(int j=0;j<count;j++)if(s->pos.x>buttons[j].a.x-5&&s->pos.x<buttons[j].b.x+5&&s->pos.y>buttons[j].a.y-5&&s->pos.y<buttons[j].b.y+5){under=1;if(flee){s->hide_btn=buttons[j];s->has_hide_btn=1;}break;}
 if(under&&flee)s->hide=fminf(1,s->hide+dt*6);
 int stick=s->has_hide_btn&&hypotf((s->hide_btn.a.x+s->hide_btn.b.x)*.5f-mouse.x,(s->hide_btn.a.y+s->hide_btn.b.y)*.5f-mouse.y)<150;
 if(s->hide>0&&!under&&!stick)s->hide=fmaxf(0,s->hide-dt*.7f);
 if(!stick&&!under)s->has_hide_btn=0;
 if(stick){vx*=.1f;vy*=.1f;}
 s->pos.x=fmaxf(3,fminf(screen.x-3,s->pos.x+vx*dt));s->pos.y=fmaxf(3,fminf(screen.y-3,s->pos.y+vy*dt));
 float target=atan2f(vy,vx)+1.5707963f;if(hypotf(s->velocity.x,s->velocity.y)<.01f)s->angle=target;else s->angle+=remainderf(target-s->angle,6.2831853f)*fminf(1,dt*10);s->velocity=(ImVec2){vx,vy};
}
_Static_assert(sizeof(seasonal_theme_v1)==offsetof(seasonal_theme,count)+SPECIAL_ENTITIES_LEGACY*sizeof(int),"version 8 special must map onto the first legacy entity counts");
_Static_assert(offsetof(seasonal_theme_v9,automatic)==offsetof(seasonal_theme,count)+SPECIAL_ENTITIES_LEGACY*sizeof(int),"version 9 automatic/hemisphere follow the legacy counts");
#endif
