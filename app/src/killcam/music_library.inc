// The same saved audio and history used by Add Music in the editor.
static char library_audio_playing[780];static bool library_audio_paused;static float library_audio_volume=1;
static size_t library_audio_offset;
#ifdef _WIN32
static HWAVEOUT library_audio_device;static WAVEHDR library_audio_header;static int16_t* library_audio_samples;static size_t library_audio_frames;
#endif
void clip_player_music_library_stop(void){
#ifdef _WIN32
 if(library_audio_device){waveOutReset(library_audio_device);waveOutUnprepareHeader(library_audio_device,&library_audio_header,sizeof(library_audio_header));waveOutClose(library_audio_device);library_audio_device=NULL;}free(library_audio_samples);library_audio_samples=NULL;library_audio_frames=0;
#endif
 library_audio_playing[0]=0;library_audio_paused=false;library_audio_offset=0;
}
static void library_audio_toggle(void){
#ifdef _WIN32
 if(library_audio_device){if(library_audio_paused)waveOutRestart(library_audio_device);else waveOutPause(library_audio_device);library_audio_paused=!library_audio_paused;}
#endif
}
static void library_audio_play(const char* path){
 if(!strcmp(path,library_audio_playing)){library_audio_toggle();return;}clip_player_music_library_stop();
#ifdef _WIN32
 wchar_t wide[1024];if(!MultiByteToWideChar(CP_UTF8,0,path,-1,wide,1024))return;library_audio_samples=clip_music_load(wide,48000,&library_audio_frames);if(!library_audio_samples||!library_audio_frames||library_audio_frames>UINT32_MAX/4){clip_player_music_library_stop();return;}
 WAVEFORMATEX fmt={.wFormatTag=WAVE_FORMAT_PCM,.nChannels=2,.nSamplesPerSec=48000,.nAvgBytesPerSec=192000,.nBlockAlign=4,.wBitsPerSample=16};
 if(waveOutOpen(&library_audio_device,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){library_audio_device=NULL;clip_player_music_library_stop();return;}
 waveOutSetVolume(library_audio_device,(DWORD)(library_audio_volume*65535)*0x00010001u);
 memset(&library_audio_header,0,sizeof(library_audio_header));library_audio_header.lpData=(LPSTR)library_audio_samples;library_audio_header.dwBufferLength=(DWORD)(library_audio_frames*4);
 if(waveOutPrepareHeader(library_audio_device,&library_audio_header,sizeof(library_audio_header))!=MMSYSERR_NOERROR||waveOutWrite(library_audio_device,&library_audio_header,sizeof(library_audio_header))!=MMSYSERR_NOERROR){clip_player_music_library_stop();return;}snprintf(library_audio_playing,sizeof(library_audio_playing),"%s",path);
#endif
}
static void library_audio_visualizer(void){
#ifdef _WIN32
 if(!library_audio_device)return;if(library_audio_header.dwFlags&WHDR_DONE){clip_player_music_library_stop();return;}
 MMTIME position={.wType=TIME_SAMPLES};waveOutGetPosition(library_audio_device,&position,sizeof(position));size_t frame=library_audio_offset+(position.wType==TIME_SAMPLES?position.u.sample:0);
 ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);float width=fminf(640,room.x);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));igGetCursorScreenPos(&at);ImDrawList* draw=igGetWindowDrawList();
 for(int bar=0;bar<40;bar++){double energy=0;int samples=0;for(int i=0;i<64;i++){size_t n=frame+bar*64+i;if(n>=library_audio_frames)break;double left=library_audio_samples[n*2]/32768.,right=library_audio_samples[n*2+1]/32768.;energy+=(left*left+right*right)*.5;samples++;}float level=samples?fminf(1,sqrt(energy/samples)*3):0;float h=3+level*42;ImVec2 low={at.x+bar*(width/40),at.y+48-h};ImDrawList_AddRectFilled(draw,low,(ImVec2){low.x+width/40-3,at.y+48},library_audio_paused?0xff8c8c8c:0xff9cdb62,3,0);}
 igDummy((ImVec2){width,54});
#endif
}
static void library_music_open(const char* path,bool explorer){
#ifdef _WIN32
 wchar_t wide[1024];if(!MultiByteToWideChar(CP_UTF8,0,path,-1,wide,1024))return;
 if(explorer){wchar_t full[1024],args[1100];if(!GetFullPathNameW(wide,1024,full,NULL))return;swprintf(args,1100,L"/select,\"%ls\"",full);ShellExecuteW(NULL,L"open",L"explorer.exe",args,NULL,SW_SHOWNORMAL);}
 else ShellExecuteW(NULL,L"open",wide,NULL,NULL,SW_SHOWNORMAL);
#else
 (void)path;(void)explorer;
#endif
}
// A video-style seek bar: a thin track, progress fill and a draggable playhead.
static bool library_audio_playhead(float* seconds,float total){
 ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);float width=fmaxf(20,room.x),height=24,left=at.x+7,span=fmaxf(1,width-14),y=at.y+height*.5f;
 igInvisibleButton("##music_playhead",(ImVec2){width,height},0);bool held=igIsItemActive(),hovered=igIsItemHovered(0),changed=false;
 if(held&&total>0){*seconds=fmaxf(0,fminf(total,(igGetIO_Nil()->MousePos.x-left)/span*total));changed=true;}
 float x=left+span*(total>0?fmaxf(0,fminf(1,*seconds/total)):0);ImDrawList* draw=igGetWindowDrawList();
 ImDrawList_AddRectFilled(draw,(ImVec2){left,y-4},(ImVec2){left+span,y+4},0xff3a3a3a,4,0);
 ImDrawList_AddRectFilled(draw,(ImVec2){left,y-4},(ImVec2){x,y+4},0xffffa040,4,0);
 ImDrawList_AddCircleFilled(draw,(ImVec2){x,y},held||hovered?7:5,0xffffffff,20);
 if(hovered&&total>0){char stamp[32];clock_text(fmaxf(0,fminf(total,(igGetIO_Nil()->MousePos.x-left)/span*total)),stamp,sizeof(stamp));igSetTooltip("%s",stamp);}
 return changed;
}
static void library_audio_player(void){
 igBeginChild_Str("##music_player",(ImVec2){0,0},ImGuiChildFlags_Borders,0);
 igTextColored((ImVec4){.45f,.8f,1,1},"\ue911  %s",LocalizeText("TEXT_CLIP_LIBRARY_MUSIC_TAB"));igSpacing();igSeparator();igSpacing();
 const char* name=strrchr(library_audio_playing,'/');const char* back=strrchr(library_audio_playing,'\\');if(back&&(!name||back>name))name=back;name=name?name+1:library_audio_playing;
 if(!library_audio_playing[0]){ImVec2 room,size;igGetContentRegionAvail(&room);const char* empty=LocalizeText("TEXT_MUSIC_NO_AUDIO_SELECTED");igCalcTextSize(&size,empty,NULL,false,-1);igSetCursorPosY(igGetCursorPosY()+fmaxf(0,(room.y-size.y)*.5f));igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));igTextDisabled("%s",empty);igEndChild();return;}
 igTextWrapped("%s",name);igSpacing();library_audio_visualizer();
#ifdef _WIN32
 if(library_audio_device){
  MMTIME pos={.wType=TIME_SAMPLES};waveOutGetPosition(library_audio_device,&pos,sizeof(pos));
  float seconds=(library_audio_offset+(pos.wType==TIME_SAMPLES?pos.u.sample:0))/48000.f,total=library_audio_frames/48000.f;
  if(library_audio_playhead(&seconds,total)){
   size_t frame=(size_t)(seconds*48000);if(frame>=library_audio_frames)frame=library_audio_frames-1;
   waveOutReset(library_audio_device);waveOutUnprepareHeader(library_audio_device,&library_audio_header,sizeof(library_audio_header));
   library_audio_offset=frame;library_audio_header.lpData=(LPSTR)(library_audio_samples+frame*2);library_audio_header.dwBufferLength=(DWORD)((library_audio_frames-frame)*4);library_audio_header.dwFlags=0;
   if(waveOutPrepareHeader(library_audio_device,&library_audio_header,sizeof(library_audio_header))!=MMSYSERR_NOERROR||waveOutWrite(library_audio_device,&library_audio_header,sizeof(library_audio_header))!=MMSYSERR_NOERROR){clip_player_music_library_stop();}else if(library_audio_paused)waveOutPause(library_audio_device);else waveOutRestart(library_audio_device);
  }
  igTextDisabled("%d:%02d / %d:%02d",(int)seconds/60,(int)seconds%60,(int)total/60,(int)total%60);
  igSpacing();igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.15f,.4f,.29f,1});
  char playback[160];snprintf(playback,sizeof(playback),"%s %s##music_player",library_audio_paused?"\uea1c":"\uea1d",LocalizeText(library_audio_paused?"TEXT_LAUNCHER_PLAY":"TEXT_RECORDING_PAUSE"));
  ImVec2 controls;igGetContentRegionAvail(&controls);float button=fmaxf(60,(controls.x-10)*.5f);
  if(igButton(playback,(ImVec2){button,0}))library_audio_toggle();igPopStyleColor(1);igSameLine(0,10);
  if(igButton(LocalizeLabel("TEXT_RECORDING_STOP"),(ImVec2){button,0}))clip_player_music_library_stop();
  igSpacing();igTextUnformatted(LocalizeText("TEXT_MUSIC_LIBRARY_VOLUME"),NULL);igSetNextItemWidth(-1);
  float volume_percent=library_audio_volume*100;
  if(igSliderFloat("##music_volume",&volume_percent,0,100,"%.0f%%",ImGuiSliderFlags_AlwaysClamp)){library_audio_volume=volume_percent/100;if(library_audio_device)waveOutSetVolume(library_audio_device,(DWORD)(library_audio_volume*65535)*0x00010001u);}
 }
#endif
 igEndChild();
}
void clip_player_music_library(void){
 static clip_saved_song songs[256];static int count,tab;static double refreshed=-100;static bool reload=true;
 static char deleting[260],deleting_name[128],renaming[260],rename_text[128];
 bool select_history=false;
 char delete_label[180];snprintf(delete_label,sizeof(delete_label),"%s###library_delete_music",LocalizeText("TEXT_CLIP_LIBRARY_DELETE_MUSIC"));
 history_load();
 if(reload||igGetTime()-refreshed>2){count=clip_saved_music_list(songs,256);refreshed=igGetTime();reload=false;}
 ImVec2 available,text;igGetContentRegionAvail(&available);float tools=150;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(available.x-tools)*.5f));
 if(igButton(LocalizeLabel("TEXT_CLIP_LIBRARY_ADD_MUSIC"),(ImVec2){150,0})){music_browse_mode(true);select_history=true;}
 const char* saved_label=LocalizeText("TEXT_PLAYER_SAVED_MUSIC"),*recent_label=LocalizeText("TEXT_PLAYER_MUSIC_FAVORITES");igCalcTextSize(&text,saved_label,NULL,false,-1);float tabs=text.x;igCalcTextSize(&text,recent_label,NULL,false,-1);tabs+=text.x+igGetStyle()->FramePadding.x*4+igGetStyle()->ItemSpacing.x;igGetContentRegionAvail(&available);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(available.x-tabs)*.5f));
 if(igButton(saved_label,(ImVec2){0,0}))tab=0;igSameLine(0,10);if(igButton(recent_label,(ImVec2){0,0})||select_history)tab=1;igSpacing();
 bool ask_delete=false,ask_rename=false;int forget=-1;
 bool show_player=true;igGetContentRegionAvail(&available);float list_width=show_player?fmaxf(220,available.x-fminf(350,available.x*.38f)-12):0;
 if(igBeginChild_Str("##music_library_list",(ImVec2){list_width,0},0,0)){
 if(igBeginTable("##music_library_table",3,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)){
  igTableSetupColumn(LocalizeText("TEXT_CLIP_LIBRARY_TRACK"),ImGuiTableColumnFlags_WidthStretch,3,0);igTableSetupColumn(LocalizeText("TEXT_CLIP_LIBRARY_SOURCE"),ImGuiTableColumnFlags_WidthStretch,1,0);igTableSetupColumn("##actions",ImGuiTableColumnFlags_WidthFixed,230,0);igTableHeadersRow();
  int length=tab==0?count:history_count;
  for(int i=0;i<length;i++){
   const char* path=tab==0?songs[i].path:history[i].path;const char* name=tab==0?songs[i].name:strrchr(path,'/');if(tab!=0){const char* back=strrchr(path,'\\');if(back&&(!name||back>name))name=back;name=name?name+1:path;}
   igPushID_Str(path);igTableNextRow(0,igGetFrameHeight()+12);igTableSetColumnIndex(0);igAlignTextToFramePadding();
   if(tab!=0&&history_starred(i))igTextColored((ImVec4){1,.82f,.25f,1},"\ue9d9  %s",name);else igTextUnformatted(name,NULL);
   if(igIsItemHovered(0))igSetTooltip("%s",path);igTableSetColumnIndex(1);igAlignTextToFramePadding();igTextDisabled("%s",LocalizeText(tab==0?"TEXT_CLIP_LIBRARY_FROM_CLIP":"TEXT_CLIP_LIBRARY_LOCAL_FILE"));
   igTableSetColumnIndex(2);
   if(ui_social_icon_button("##play_music",!strcmp(path,library_audio_playing)&&!library_audio_paused?0xea1d:0xea1c,(ImVec2){38,igGetFrameHeight()}))library_audio_play(path);
   igSameLine(0,6);if(igButton("\ue930##show_music",(ImVec2){38,0}))library_music_open(path,true);
   if(tab==0){igSameLine(0,6);if(igButton("\ue905##rename_music",(ImVec2){38,0})){snprintf(renaming,sizeof(renaming),"%s",path);snprintf(rename_text,sizeof(rename_text),"%s",name);ask_rename=true;}}
   igSameLine(0,6);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.5f,.5f,1});if(igButton("\ue9ac##remove_music",(ImVec2){38,0})){if(tab==0){snprintf(deleting,sizeof(deleting),"%s",path);snprintf(deleting_name,sizeof(deleting_name),"%s",name);ask_delete=true;}else forget=i;}igPopStyleColor(1);
   if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(tab==0?"TEXT_DELETE_E2D0A549":"TEXT_PLAYER_MUSIC_FORGET"));igPopID();
  }
  igEndTable();if(!length)igTextDisabled("%s",LocalizeText(tab==0?"TEXT_PLAYER_SAVED_MUSIC_EMPTY":"TEXT_PLAYER_MUSIC_NONE"));
 } }igEndChild();
 if(show_player){igSameLine(0,12);library_audio_player();}
 if(forget>=0)history_forget(forget);
 if(ask_rename)igOpenPopup_Str("##library_rename_music",0);
 if(igBeginPopup("##library_rename_music",0)){
  igSetNextItemWidth(320);bool apply=igInputText("##music_name",rename_text,sizeof(rename_text),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
  if(igButton(LocalizeLabel("TEXT_CLIP_LIBRARY_SAVE"),(ImVec2){0,0})||apply){char meta[280];snprintf(meta,sizeof(meta),"%s.title",renaming);for(char* c=rename_text;*c;c++)if((unsigned char)*c<32)*c=' ';FILE* f=rename_text[0]?fopen(meta,"wb"):NULL;if(f){fputs(rename_text,f);fclose(f);reload=true;igCloseCurrentPopup();}}
  igSameLine(0,12);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
  igEndPopup();
 }
 if(ask_delete)igOpenPopup_Str(delete_label,0);
 if(igBeginPopupModal(delete_label,NULL,ImGuiWindowFlags_AlwaysAutoResize)){
  igTextUnformatted(LocalizeText("TEXT_CLIP_LIBRARY_DELETE_MUSIC"),NULL);igTextColored((ImVec4){.6f,.8f,1,1},"%s",deleting_name);
  if(igButton(LocalizeLabel("TEXT_DELETE_E2D0A549"),(ImVec2){120,0})){
   if(!strcmp(library_audio_playing,deleting))clip_player_music_library_stop();
   if(!remove(deleting)){char meta[280];snprintf(meta,sizeof(meta),"%s.title",deleting);remove(meta);for(int i=history_count-1;i>=0;i--)if(!strcmp(history[i].path,deleting))history_forget(i);reload=true;igCloseCurrentPopup();}
  }igSameLine(0,12);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){120,0}))igCloseCurrentPopup();igEndPopup();
 }
}
