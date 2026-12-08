// The clan emoji editor (2026-11-21): a picture chosen for a new clan emoji opens here before it is used. The emoji
// is the square shown: the picture is dragged to move it and zoomed (the wheel, or the slider), turned a quarter at a
// time and flipped. Remove background clears what touches the corners and is close in colour to them (the sticker
// creator's rule, by a tolerance); Erase area clears, on a click, the part of the picture around that point that is
// close in colour to it (each click can be undone). A white outline keeps a dark emoji visible on dark chats. Use
// picture makes the 64 x 64 PNG the server keeps; the picture stays here, so Edit picture opens it again.
// Added after the Emojis section shipped: the CLAN_EMOJI_EDITOR New bubble (its own key, a child of CLAN_EMOJIS)
// on Choose picture and on the Emojis entry of the dashboard's list, seen once the editor is shown.
// The same editor serves the minimap marker image (clan_markers.inc, 2026-11-21): a 16 x 16 square (32 x 32 for VIP)
// that starts zoomed to cover the square, as the plain upload cut it, with a minimap preview. Each use keeps its own
// picture and settings: image_edit_states[0] the emoji's, [1] the marker's; emoji_edit names the one in use.
#define CLAN_EMOJI_EDITOR_KEY "CLAN_EMOJI_EDITOR"
#define EMOJI_EDIT_WORK 512
#define EMOJI_EDIT_OUT 64
#define EMOJI_EDIT_VIEW 240
#define EMOJI_EDIT_ERASES 32
typedef struct image_edit_state{
  bool requested,has,mask_dirty,view_dirty,erase_tool,remove,outline,dragging;
  uint32_t* original;int ow,oh;  // the picture as chosen (fitted into 512 px)
  uint32_t* turned;int tw,th;    // turned, flipped, its background and erased areas cleared
  int turns;bool flip;int tolerance;
  float zoom,cx,cy;               // zoom 1: the whole picture inside the square; cx, cy: its middle, in turned pixels
  struct{int x,y,tolerance;} erase[EMOJI_EDIT_ERASES];int erase_count;int erase_tolerance;
  uint32_t view[EMOJI_EDIT_VIEW*EMOJI_EDIT_VIEW],out[EMOJI_EDIT_OUT*EMOJI_EDIT_OUT];
  int side;bool cover;             // the square sent (at most 64); cover: starts zoomed to fill it
} image_edit_state;
static image_edit_state image_edit_states[2]={{.tolerance=40,.erase_tolerance=40,.zoom=1,.side=EMOJI_EDIT_OUT},{.tolerance=40,.erase_tolerance=40,.zoom=1,.side=16,.cover=true}};
static image_edit_state* image_edit_cur=&image_edit_states[0];
#define emoji_edit (*image_edit_cur)
static void emoji_edit_free(void){free(emoji_edit.original);free(emoji_edit.turned);emoji_edit.original=emoji_edit.turned=NULL;emoji_edit.has=false;emoji_edit.ow=emoji_edit.oh=emoji_edit.tw=emoji_edit.th=0;}
static void emoji_edit_defaults(void){
  emoji_edit.turns=0;emoji_edit.flip=false;emoji_edit.remove=false;emoji_edit.tolerance=40;emoji_edit.erase_tolerance=40;emoji_edit.erase_count=0;emoji_edit.erase_tool=false;emoji_edit.outline=false;
  emoji_edit.zoom=emoji_edit.cover&&emoji_edit.ow&&emoji_edit.oh?fminf(8,(float)(emoji_edit.ow>emoji_edit.oh?emoji_edit.ow:emoji_edit.oh)/(emoji_edit.ow<emoji_edit.oh?emoji_edit.ow:emoji_edit.oh)):1;emoji_edit.cx=emoji_edit.ow*.5f;emoji_edit.cy=emoji_edit.oh*.5f;emoji_edit.mask_dirty=emoji_edit.view_dirty=true;
}
// Clears the part of buf (w x h) reached from the start pixel that is close in colour to ref, with a soft edge.
// Clear pixels stop it, so an erase does not run through the background into another part of the same colour.
static void emoji_edit_fill(uint32_t* buf,int w,int h,int start,uint32_t ref,int tol,unsigned char* seen,int* stack){
  int r=ref&255,g=(ref>>8)&255,b=(ref>>16)&255;size_t top=0;stack[top++]=start;seen[start]=1;
  while(top){int k=stack[--top];uint32_t px=buf[k];unsigned alpha=px>>24;if(!alpha)continue;
    int dist=abs((int)(px&255)-r)+abs((int)((px>>8)&255)-g)+abs((int)((px>>16)&255)-b);if(dist>tol*3)continue;
    alpha=dist>tol*2?alpha*(unsigned)(dist-tol*2)/(unsigned)tol:0;buf[k]=(px&0xffffff)|alpha<<24;
    int x=k%w,y=k/w;int next[4]={x>0?k-1:-1,x<w-1?k+1:-1,y>0?k-w:-1,y<h-1?k+w:-1};
    for(int i=0;i<4;i++){int q=next[i];if(q<0||seen[q])continue;seen[q]=1;stack[top++]=q;}}
}
// The turned picture again from the original: quarter turns, the flip, then the background and the erased areas.
static void emoji_edit_mask(void){
  int ow=emoji_edit.ow,oh=emoji_edit.oh,odd=emoji_edit.turns&1,tw=odd?oh:ow,th=odd?ow:oh;size_t n=(size_t)tw*th;
  if(emoji_edit.tw*emoji_edit.th!=tw*th||!emoji_edit.turned){free(emoji_edit.turned);emoji_edit.turned=malloc(n*4);}
  emoji_edit.tw=tw;emoji_edit.th=th;if(!emoji_edit.turned){emoji_edit_free();return;}
  // Each quarter turn clockwise takes (x, y) of a W x H picture to (H-1-y, x) of an H x W one.
  for(int y=0;y<oh;y++)for(int x=0;x<ow;x++){int nx=emoji_edit.flip?ow-1-x:x,ny=y,ch=oh;
    for(int t=0;t<emoji_edit.turns;t++){int rx=ch-1-ny,ry=nx;ch=(t&1)?oh:ow;nx=rx;ny=ry;}
    emoji_edit.turned[(size_t)ny*tw+nx]=emoji_edit.original[(size_t)y*ow+x];}
  unsigned char* seen=malloc(n);int* stack=malloc(n*sizeof(int));
  if(seen&&stack){
    if(emoji_edit.remove){int corners[4]={0,tw-1,(th-1)*tw,(int)n-1};uint32_t refs[4];for(int c=0;c<4;c++)refs[c]=emoji_edit.turned[corners[c]];
      for(int c=0;c<4;c++)if(refs[c]>>24&&emoji_edit.turned[corners[c]]>>24){memset(seen,0,n);emoji_edit_fill(emoji_edit.turned,tw,th,corners[c],refs[c],emoji_edit.tolerance,seen,stack);}}
    for(int i=0;i<emoji_edit.erase_count;i++){int x=emoji_edit.erase[i].x,y=emoji_edit.erase[i].y;if(x<0||y<0||x>=tw||y>=th)continue;int k=y*tw+x;uint32_t ref=emoji_edit.turned[k];if(!(ref>>24))continue;
      memset(seen,0,n);emoji_edit_fill(emoji_edit.turned,tw,th,k,ref,emoji_edit.erase[i].tolerance,seen,stack);}}
  free(seen);free(stack);emoji_edit.mask_dirty=false;emoji_edit.view_dirty=true;
}
// The turned pixels per square pixel (zoom 1: the whole picture inside the square).
static float emoji_edit_step(void){return fmaxf(emoji_edit.tw,emoji_edit.th)/(float)emoji_edit.side/fmaxf(.05f,emoji_edit.zoom);}
// The square drawn at side x side: each pixel the average of k x k samples of the turned picture (alpha weighted).
static void emoji_edit_sample(uint32_t* out,int side){
  float step=emoji_edit_step()*emoji_edit.side/side;int k=(int)fminf(6,fmaxf(1,ceilf(step)));int tw=emoji_edit.tw,th=emoji_edit.th;
  for(int v=0;v<side;v++)for(int u=0;u<side;u++){unsigned r=0,g=0,b=0,a=0;
    for(int j=0;j<k;j++)for(int i=0;i<k;i++){int x=(int)floorf(emoji_edit.cx+(u+(i+.5f)/k-side*.5f)*step),y=(int)floorf(emoji_edit.cy+(v+(j+.5f)/k-side*.5f)*step);
      if(x<0||y<0||x>=tw||y>=th)continue;uint32_t p=emoji_edit.turned[(size_t)y*tw+x];unsigned pa=p>>24;r+=(p&255)*pa;g+=((p>>8)&255)*pa;b+=((p>>16)&255)*pa;a+=pa;}
    out[v*side+u]=a?(r/a)|(g/a)<<8|(b/a)<<16|(a/(unsigned)(k*k))<<24:0;}
}
// A white outline under the picture (2 px at 64 px, 1 px on smaller squares): each pixel over white as opaque as its
// most opaque neighbour (emoji_edit_near, at the sent size; the big view uses it too, so it shows what will be sent).
static unsigned char emoji_edit_near[EMOJI_EDIT_OUT*EMOJI_EDIT_OUT];
static void emoji_edit_near_map(const uint32_t* out){
  int n=emoji_edit.side,reach=n>=64?5:2;
  for(int y=0;y<n;y++)for(int x=0;x<n;x++){unsigned edge=0;
    for(int dy=-2;dy<=2;dy++)for(int dx=-2;dx<=2;dx++){if(dx*dx+dy*dy>reach)continue;int nx=x+dx,ny=y+dy;if(nx<0||ny<0||nx>=n||ny>=n)continue;unsigned a=out[ny*n+nx]>>24;if(a>edge)edge=a;}
    emoji_edit_near[y*n+x]=(unsigned char)edge;}
}
static uint32_t emoji_edit_over_white(uint32_t p,unsigned edge){
  unsigned a=p>>24;if(edge<=a)return p;unsigned oa=a+edge*(255-a)/255;if(!oa)return p;unsigned c[3];
  for(int i=0;i<3;i++){unsigned pc=(p>>(8*i))&255;c[i]=(pc*a+255*edge*(255-a)/255)/oa;}return c[0]|c[1]<<8|c[2]<<16|oa<<24;
}
static void emoji_edit_render(void){
  if(emoji_edit.mask_dirty)emoji_edit_mask();if(!emoji_edit.has)return;
  int n=emoji_edit.side;emoji_edit_sample(emoji_edit.out,n);emoji_edit_sample(emoji_edit.view,EMOJI_EDIT_VIEW);
  if(emoji_edit.outline){emoji_edit_near_map(emoji_edit.out);
    for(int i=0;i<n*n;i++)emoji_edit.out[i]=emoji_edit_over_white(emoji_edit.out[i],emoji_edit_near[i]);
    for(int y=0;y<EMOJI_EDIT_VIEW;y++)for(int x=0;x<EMOJI_EDIT_VIEW;x++){int k=y*EMOJI_EDIT_VIEW+x;emoji_edit.view[k]=emoji_edit_over_white(emoji_edit.view[k],emoji_edit_near[(y*n/EMOJI_EDIT_VIEW)*n+x*n/EMOJI_EDIT_VIEW]);}}
  emoji_edit.view_dirty=false;
}
static void emoji_edit_clamp(void){
  emoji_edit.zoom=fminf(8,fmaxf(.5f,emoji_edit.zoom));emoji_edit.cx=fminf((float)emoji_edit.tw,fmaxf(0,emoji_edit.cx));emoji_edit.cy=fminf((float)emoji_edit.th,fmaxf(0,emoji_edit.cy));
}
// A quarter turn clockwise: the erased points and the middle turn with the picture.
static void emoji_edit_turn(void){
  if(emoji_edit.mask_dirty)emoji_edit_mask();if(!emoji_edit.has)return;
  int th=emoji_edit.th;for(int i=0;i<emoji_edit.erase_count;i++){int x=emoji_edit.erase[i].x,y=emoji_edit.erase[i].y;emoji_edit.erase[i].x=th-1-y;emoji_edit.erase[i].y=x;}
  float cx=emoji_edit.cx;emoji_edit.cx=th-emoji_edit.cy;emoji_edit.cy=cx;emoji_edit.turns=(emoji_edit.turns+1)&3;emoji_edit.mask_dirty=true;
}
// The flip mirrors the original, so in the turned picture it mirrors across the axis that was horizontal first.
static void emoji_edit_mirror(void){
  if(emoji_edit.mask_dirty)emoji_edit_mask();if(!emoji_edit.has)return;
  bool across=emoji_edit.turns&1;int tw=emoji_edit.tw,th=emoji_edit.th;
  for(int i=0;i<emoji_edit.erase_count;i++){if(across)emoji_edit.erase[i].y=th-1-emoji_edit.erase[i].y;else emoji_edit.erase[i].x=tw-1-emoji_edit.erase[i].x;}
  if(across)emoji_edit.cy=th-emoji_edit.cy;else emoji_edit.cx=tw-emoji_edit.cx;
  emoji_edit.flip=!emoji_edit.flip;emoji_edit.mask_dirty=true;
}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
// A picture from the computer, fitted into 512 px (alpha-weighted averages). True when one was read.
static bool emoji_edit_choose(void){
  wchar_t path[1024]={0},filter[256]={0};LocalizeNativeText("TEXT_IMAGE_FILE_TYPE_GIF",filter,200);size_t index=wcslen(filter)+1;wcscpy(filter+index,L"*.png;*.jpg;*.jpeg;*.gif;*.bmp");
  OPENFILENAMEW dlg={0};dlg.lStructSize=sizeof(dlg);dlg.lpstrFile=path;dlg.nMaxFile=1024;dlg.lpstrFilter=filter;dlg.Flags=OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  if(!native_open_file(&dlg))return false;
  FILE* f=_wfopen(path,L"rb");if(!f)return false;fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
  if(size<=0||size>16*1024*1024){fclose(f);show_toast(LocalizeText("TEXT_STICKER_FILE_TOO_LARGE"),true);return false;}
  unsigned char* raw=malloc((size_t)size);if(!raw){fclose(f);return false;}bool read=fread(raw,1,(size_t)size,f)==(size_t)size;fclose(f);if(!read){free(raw);return false;}
  int w=0,h=0,c=0;bool sane=stbi_info_from_memory(raw,(int)size,&w,&h,&c)&&w>0&&h>0&&w<=8192&&h<=8192;
  unsigned char* pixels=sane?stbi_load_from_memory(raw,(int)size,&w,&h,&c,4):NULL;free(raw);
  if(!pixels){show_toast(LocalizeText("TEXT_CLAN_EMOJI_FILE_TYPES"),true);return false;}
  float scale=fminf(1,(float)EMOJI_EDIT_WORK/(w>h?w:h));int ow=(int)fmaxf(1,roundf(w*scale)),oh=(int)fmaxf(1,roundf(h*scale));
  uint32_t* original=malloc((size_t)ow*oh*4);if(!original){stbi_image_free(pixels);return false;}
  for(int y=0;y<oh;y++){int y0=y*h/oh,y1=(y+1)*h/oh;if(y1<=y0)y1=y0+1;for(int x=0;x<ow;x++){int x0=x*w/ow,x1=(x+1)*w/ow;if(x1<=x0)x1=x0+1;unsigned r=0,g=0,b=0,a=0;
    for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){const unsigned char* q=pixels+((size_t)j*w+i)*4;r+=q[0]*q[3];g+=q[1]*q[3];b+=q[2]*q[3];a+=q[3];}
    unsigned count=(unsigned)((y1-y0)*(x1-x0));original[y*ow+x]=a?(r/a)|(g/a)<<8|(b/a)<<16|(a/count)<<24:0;}}
  stbi_image_free(pixels);emoji_edit_free();emoji_edit.original=original;emoji_edit.ow=ow;emoji_edit.oh=oh;emoji_edit.has=true;emoji_edit_defaults();return true;
}
#else
static bool emoji_edit_choose(void){show_toast(LocalizeText("TEXT_IMAGE_PICKER_IS_CURRENTLY_AVAILABLE_IN_THE_WINDOWS_BUI_F933F8BE"),true);return false;}
#endif
// The square (side x side) as the base64 of a PNG (NULL when it could not be made).
static char* emoji_edit_encode(void){
  if(emoji_edit.view_dirty||emoji_edit.mask_dirty)emoji_edit_render();if(!emoji_edit.has)return NULL;
  struct{unsigned char* bytes;size_t length,room;bool failed;} out={0};
  bool written=stbi_write_png_to_func(sticker_png_append,&out,emoji_edit.side,emoji_edit.side,4,emoji_edit.out,emoji_edit.side*4)&&!out.failed;
  char* encoded=written?malloc(4*(out.length+2)/3+1):NULL;if(encoded)mg_base64_encode(out.bytes,out.length,encoded,4*(out.length+2)/3+1);
  free(out.bytes);return encoded;
}
// Choose picture: a new picture, then the editor.
static void clan_emoji_editor_choose(void){image_edit_cur=&image_edit_states[0];if(emoji_edit_choose())emoji_edit.requested=true;}
static void clan_emoji_editor_reopen(void){image_edit_cur=&image_edit_states[0];if(emoji_edit.has)emoji_edit.requested=true;}
static bool clan_emoji_editor_has(void){return image_edit_states[0].has;}
static void clan_emoji_editor_forget(void){image_edit_cur=&image_edit_states[0];emoji_edit_free();}
// The big view: the checkerboard, the square, the drag, the wheel and the erase clicks.
static void emoji_edit_canvas(void){
  float side=EMOJI_EDIT_VIEW;ImVec2 at;igGetCursorScreenPos(&at);ImDrawList* draw=igGetWindowDrawList();
  igInvisibleButton("##emoji_edit_canvas",(ImVec2){side,side},0);touch_controls_canvas(false);bool hovered=igIsItemHovered(0),activated=igIsItemActivated(),active=igIsItemActive();
  float cell=side/12;for(int i=0;i<12;i++)for(int j=0;j<12;j++)ImDrawList_AddRectFilled(draw,(ImVec2){at.x+i*cell,at.y+j*cell},(ImVec2){at.x+(i+1)*cell,at.y+(j+1)*cell},(i+j)%2?0xff50443a:0xff3c322a,0,0);
  picture_atlas_draw(draw,emoji_edit.view,EMOJI_EDIT_VIEW,EMOJI_EDIT_VIEW,at,(ImVec2){at.x+side,at.y+side},0);
  ImDrawList_AddRect(draw,at,(ImVec2){at.x+side,at.y+side},0xffedb45b,0,0,2);
  ImGuiIO* io=igGetIO_Nil();float per=emoji_edit_step()*emoji_edit.side/side; // turned pixels per view pixel
  if(hovered&&io->MouseWheel!=0){float mx=io->MousePos.x-at.x-side*.5f,my=io->MousePos.y-at.y-side*.5f;float before=per;
    emoji_edit.zoom*=powf(1.15f,io->MouseWheel);emoji_edit_clamp();float after=emoji_edit_step()*emoji_edit.side/side;
    // Zoom about the mouse: the point under it stays there.
    emoji_edit.cx+=mx*(before-after);emoji_edit.cy+=my*(before-after);emoji_edit_clamp();emoji_edit.view_dirty=true;per=after;}
  if(emoji_edit.erase_tool){if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
    if(activated&&emoji_edit.erase_count<EMOJI_EDIT_ERASES){int x=(int)floorf(emoji_edit.cx+(io->MousePos.x-at.x-side*.5f)*per),y=(int)floorf(emoji_edit.cy+(io->MousePos.y-at.y-side*.5f)*per);
      if(x>=0&&y>=0&&x<emoji_edit.tw&&y<emoji_edit.th&&emoji_edit.turned[(size_t)y*emoji_edit.tw+x]>>24){int k=emoji_edit.erase_count++;emoji_edit.erase[k].x=x;emoji_edit.erase[k].y=y;emoji_edit.erase[k].tolerance=emoji_edit.erase_tolerance;emoji_edit.mask_dirty=true;}}}
  else{if(hovered)igSetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if(active&&(io->MouseDelta.x!=0||io->MouseDelta.y!=0)){emoji_edit.cx-=io->MouseDelta.x*per;emoji_edit.cy-=io->MouseDelta.y*per;emoji_edit_clamp();emoji_edit.view_dirty=true;}}
}
// The editor's window, every frame, for the state in use (id: the popup's; title and hint: text keys; minimap: the
// preview shows the minimap instead of chats; seen: the New bubble key, seen once the editor is shown). True when
// Use picture was clicked: *asset then holds the new PNG (the caller owns it).
static bool image_edit_popup(const char* id,const char* title,const char* hint,bool minimap,const char* seen,char** asset){
  if(emoji_edit.requested&&emoji_edit.has){emoji_edit.requested=false;emoji_edit.view_dirty=true;igOpenPopup_Str(id,0);ui_settings_mark_seen(seen);}
  ImGuiViewport* view=igGetMainViewport();igSetNextWindowPos((ImVec2){view->WorkPos.x+view->WorkSize.x*.5f,view->WorkPos.y+view->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
  if(!igBeginPopupModal(id,NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings)){igPopStyleVar(1);return false;}
  bool used=false;
  if(!emoji_edit.has){igCloseCurrentPopup();igEndPopup();igPopStyleVar(1);return false;}
  const float gap=12;
  const ImVec2 panel_padding=ui_social_window_padding(igGetStyle()->WindowPadding);
  const float tool_content_width=fmaxf(152,igGetFontSize()*11);
  const float tool_width=tool_content_width+2*panel_padding.x;
  const float tools_width=tool_width*2+gap;
  const float editor_width=EMOJI_EDIT_VIEW+gap+tools_width;
  const bool tools_beside_canvas=editor_width+2*panel_padding.x<=view->WorkSize.x;
  const float content_width=tools_beside_canvas?editor_width:tools_width;
  centered_heading(LocalizeText(title),(ImVec4){.9f,.94f,1,1});
  igPushTextWrapPos(igGetCursorPosX()+content_width);
  igTextDisabled("%s",LocalizeText(hint));
  igPopTextWrapPos();
  igSpacing();

  if(igButton(LocalizeLabel("TEXT_CLAN_EMOJI_PICTURE_CHANGE"),(ImVec2){0,0}))emoji_edit_choose();
  igSameLine(0,-1);
  if(igButton(LocalizeLabel("TEXT_CLAN_EMOJI_ROTATE"),(ImVec2){0,0}))emoji_edit_turn();
  igSameLine(0,-1);
  if(igButton(LocalizeLabel("TEXT_CLAN_EMOJI_FLIP"),(ImVec2){0,0}))emoji_edit_mirror();
  const char* zoom=LocalizeText("TEXT_CLAN_EMOJI_ZOOM");
  ImVec2 zoom_size;
  igCalcTextSize(&zoom_size,zoom,NULL,false,0);
  ImVec2 button_end,window_pos;
  igGetItemRectMax(&button_end);
  igGetWindowPos(&window_pos);
  if(button_end.x+gap+zoom_size.x+igGetStyle()->ItemSpacing.x+110<=window_pos.x+panel_padding.x+content_width)
    igSameLine(0,gap);
  igAlignTextToFramePadding();
  igTextDisabled("%s",zoom);
  igSameLine(0,-1);
  igSetNextItemWidth(110);
  if(igSliderFloat("##emoji_zoom",&emoji_edit.zoom,.5f,8,"%.2fx",ImGuiSliderFlags_Logarithmic|ImGuiSliderFlags_AlwaysClamp)){
    emoji_edit_clamp();
    emoji_edit.view_dirty=true;
  }
  igSpacing();
  if(emoji_edit.mask_dirty||emoji_edit.view_dirty)emoji_edit_render();
  if(!emoji_edit.has){igCloseCurrentPopup();igEndPopup();igPopStyleVar(1);return false;}
  if(!tools_beside_canvas)igSetCursorPosX(igGetCursorPosX()+(content_width-EMOJI_EDIT_VIEW)*.5f);
  igBeginGroup();emoji_edit_canvas();
  // How it shows in a chat: at the chat's emoji size and a little larger, on a dark and on a light ground. A minimap
  // marker: at its minimap size (16 px) and twice that, on the minimap's dark ground beside a snake dot.
  int n=emoji_edit.side;
  if(minimap){igTextDisabled("%s",LocalizeText("TEXT_CLAN_MARKER_EDITOR_PREVIEW"));ImVec2 at;igGetCursorScreenPos(&at);ImDrawList* draw=igGetWindowDrawList();float h=56;
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+EMOJI_EDIT_VIEW,at.y+h},0xff1a1612,6,0);ImDrawList_AddCircle(draw,(ImVec2){at.x+EMOJI_EDIT_VIEW*.5f,at.y+h*.5f},h*.45f,0x40ffffff,32,1);
    float sides[2]={16,32},x=at.x+EMOJI_EDIT_VIEW*.5f-34;for(int s=0;s<2;s++){float side=sides[s];ImVec2 lo={x,at.y+(h-side)*.5f};picture_atlas_draw(draw,emoji_edit.out,n,n,lo,(ImVec2){lo.x+side,lo.y+side},2);x+=side+20;}
    ImDrawList_AddCircleFilled(draw,(ImVec2){at.x+24,at.y+h*.5f},3,0xffc0c0c0,12);ImDrawList_AddCircleFilled(draw,(ImVec2){at.x+EMOJI_EDIT_VIEW-30,at.y+h*.35f},3,0xff6fb5ff,12);
    igDummy((ImVec2){EMOJI_EDIT_VIEW,h});}
  else{igTextDisabled("%s",LocalizeText("TEXT_CLAN_EMOJI_CHAT_PREVIEW"));ImVec2 at;igGetCursorScreenPos(&at);ImDrawList* draw=igGetWindowDrawList();float h=44,sides[2]={20,32};
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+EMOJI_EDIT_VIEW*.5f-2,at.y+h},0xff2a2420,4,0);ImDrawList_AddRectFilled(draw,(ImVec2){at.x+EMOJI_EDIT_VIEW*.5f+2,at.y},(ImVec2){at.x+EMOJI_EDIT_VIEW,at.y+h},0xffe8e4e0,4,0);
    for(int g=0;g<2;g++){float x=at.x+g*(EMOJI_EDIT_VIEW*.5f+2)+10;for(int s=0;s<2;s++){float side=sides[s];ImVec2 lo={x,at.y+(h-side)*.5f};picture_atlas_draw(draw,emoji_edit.out,n,n,lo,(ImVec2){lo.x+side,lo.y+side},0);x+=side+12;}}
    igDummy((ImVec2){EMOJI_EDIT_VIEW,h});}
  igEndGroup();
  if(tools_beside_canvas)igSameLine(0,gap);
  igBeginGroup();
  const ImGuiChildFlags panel_flags=ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysAutoResize;
  if(ui_social_begin_child("##emoji_background",(ImVec2){tool_width,0},panel_flags,ImGuiWindowFlags_NoScrollbar)){
    if(igCheckbox(LocalizeLabel("TEXT_STICKER_REMOVE_BACKGROUND"),&emoji_edit.remove))emoji_edit.mask_dirty=true;
    igBeginDisabled(!emoji_edit.remove);
    igTextDisabled("%s",LocalizeText("TEXT_STICKER_TOLERANCE"));
    igSetNextItemWidth(tool_content_width);
    if(igSliderInt("##emoji_tolerance",&emoji_edit.tolerance,5,120,"%d",0))emoji_edit.mask_dirty=true;
    igEndDisabled();
  }
  igEndChild();
  igSameLine(0,gap);
  if(ui_social_begin_child("##emoji_erase",(ImVec2){tool_width,0},panel_flags,ImGuiWindowFlags_NoScrollbar)){
    igCheckbox(LocalizeLabel("TEXT_CLAN_EMOJI_ERASE"),&emoji_edit.erase_tool);
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLAN_EMOJI_ERASE_TIP"));
    igBeginDisabled(!emoji_edit.erase_tool);
    igTextDisabled("%s",LocalizeText("TEXT_CLAN_EMOJI_ERASE_TOLERANCE"));
    igSetNextItemWidth(tool_content_width);
    igSliderInt("##emoji_erase_tolerance",&emoji_edit.erase_tolerance,5,120,"%d",0);
    igEndDisabled();
    igBeginDisabled(!emoji_edit.erase_count);
    if(igButton(LocalizeLabel("TEXT_CLAN_EMOJI_ERASE_UNDO"),(ImVec2){0,0})){
      emoji_edit.erase_count--;
      emoji_edit.mask_dirty=true;
    }
    igEndDisabled();
  }
  igEndChild();
  if(igCheckbox(LocalizeLabel("TEXT_CLAN_EMOJI_OUTLINE"),&emoji_edit.outline))emoji_edit.view_dirty=true;
  igEndGroup();

  igSpacing();
  igSeparator();
  igSpacing();
  float footer_start=igGetCursorPosX();
  if(igButton(LocalizeLabel("TEXT_RESET_DAEE7606"),(ImVec2){0,0}))emoji_edit_defaults();
  const char* use=LocalizeText("TEXT_CLAN_EMOJI_USE");
  const char* cancel=LocalizeText("TEXT_CANCEL_19766ED6");
  igSameLine(footer_start+content_width-action_width(use)-igGetStyle()->ItemSpacing.x-action_width(cancel),-1);
  if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  igSameLine(0,-1);
  if(colored_action(LocalizeLabel("TEXT_CLAN_EMOJI_USE"),true)){char* png=emoji_edit_encode();if(png){*asset=png;used=true;igCloseCurrentPopup();}}
  igEndPopup();igPopStyleVar(1);return used;
}
static bool clan_emoji_editor_popup(char** asset){
  image_edit_cur=&image_edit_states[0];
  return image_edit_popup("##clan_emoji_editor","TEXT_CLAN_EMOJI_EDITOR","TEXT_CLAN_EMOJI_EDITOR_HINT",false,CLAN_EMOJI_EDITOR_KEY,asset);
}
// The minimap marker image (clan_markers.inc): side 16, or 32 for VIP. Choosing a picture opens the editor.
#define CLAN_MARKER_EDITOR_KEY "CLAN_MARKER_IMAGE_EDITOR"
static bool clan_marker_editor_choose(int side){image_edit_cur=&image_edit_states[1];emoji_edit.side=side;if(!emoji_edit_choose())return false;emoji_edit.requested=true;return true;}
static void clan_marker_editor_reopen(int side){image_edit_cur=&image_edit_states[1];if(!emoji_edit.has)return;if(emoji_edit.side!=side){emoji_edit.side=side;emoji_edit.view_dirty=true;}emoji_edit.requested=true;}
static bool clan_marker_editor_has(void){return image_edit_states[1].has;}
static void clan_marker_editor_forget(void){image_edit_cur=&image_edit_states[1];emoji_edit_free();}
// The edited marker at 32 x 32 (a 16 px one doubled), for the dialog's preview of the player's marker.
static void clan_marker_editor_pixels(uint32_t* out32){const image_edit_state* e=&image_edit_states[1];int n=e->side;for(int y=0;y<32;y++)for(int x=0;x<32;x++)out32[y*32+x]=e->out[(y*n/32)*n+x*n/32];}
static bool clan_marker_editor_popup(char** asset){
  image_edit_cur=&image_edit_states[1];
  return image_edit_popup("##clan_marker_editor","TEXT_CLAN_MARKER_EDITOR","TEXT_CLAN_MARKER_EDITOR_HINT",true,CLAN_MARKER_EDITOR_KEY,asset);
}
