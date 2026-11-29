static void clan_detection_settings(const social_snapshot* d,const social_team* team){
 clan_tag_symbols_sync(d);
 igSeparatorText(LocalizeText("TEXT_CLAN_TRIGGER_TAGS"));{ImVec2 end;igGetItemRectMax(&end);if(!ui_settings_seen("TEXT_CLAN_TRIGGER_TAGS"))ui_settings_new_bubble_for(end.x-30,end.y-igGetTextLineHeight(),26,"TEXT_CLAN_TRIGGER_TAGS");}
 // Allow Standalone per slot (backend clan_tag_rules.go): edited with the tag, sent with its request (channel 1 off, 2 on).
 static social_id edited_team,was_pending[3];static char edits[3][15],approved[3][15],claimed[15];static bool edit_standalone[3],approved_standalone[3];
 char tags[3][15]={{0}};const char* next=team->track_tags;
 for(int k=0;k<3&&next;k++){const char* end=strchr(next,'\n');size_t n=end?(size_t)(end-next):strlen(next);if(n>14)n=14;memcpy(tags[k],next,n);next=end?end+1:NULL;}
 bool reset=edited_team!=team->id||strcmp(claimed,team->claimed_tag);edited_team=team->id;snprintf(claimed,sizeof(claimed),"%s",team->claimed_tag);
 igTextWrapped("%s",LocalizeText("TEXT_CLAN_TRIGGER_TAGS_HELP"));
 float button_width=fmaxf(action_width(LocalizeText("TEXT_REQUEST_CLAN_TAGS")),fmaxf(action_width(LocalizeText("TEXT_CHANGE_CLAN_TAG")),action_width(LocalizeText("TEXT_CLAN_TAG_REQUEST_PENDING"))))+16;
 // The bubble shows here when the display tag's checkbox (owners only) is not on screen, and once the trigger tags were seen.
 bool bubble=team->owner!=d->self_id&&ui_settings_seen("TEXT_CLAN_TRIGGER_TAGS");
 float standalone_width=igGetFrameHeight()+igGetStyle()->ItemInnerSpacing.x+action_width(LocalizeText("TEXT_CLAN_TAG_STANDALONE"))+(bubble&&!ui_settings_seen("CLAN_TAG_STANDALONE")?ui_settings_new_bubble_width()+6:0);
 if(!igBeginTable("clan_detection_slots",4,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0))return;
 igTableSetupColumn("tag",ImGuiTableColumnFlags_WidthStretch,1,0);igTableSetupColumn("standalone",ImGuiTableColumnFlags_WidthFixed,standalone_width,0);igTableSetupColumn("remove",ImGuiTableColumnFlags_WidthFixed,igGetFrameHeight(),0);igTableSetupColumn("request",ImGuiTableColumnFlags_WidthFixed,button_width,0);
 for(int k=0;k<3;k++){
  const social_request* pending=NULL;for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_CLAN_TAG_REQUEST&&d->requests[i].team_id==team->id&&d->requests[i].feature==k+1){pending=&d->requests[i];break;}
  bool standalone=!(team->track_bracket&(1<<k))&&!clan_tag_bracket_forced(tags[k]);
  if(reset||was_pending[k]||(!strcmp(edits[k],approved[k])&&edit_standalone[k]==approved_standalone[k])){snprintf(edits[k],sizeof(edits[k]),"%s",tags[k]);edit_standalone[k]=tags[k][0]?standalone:true;}
  snprintf(approved[k],sizeof(approved[k]),"%s",tags[k]);approved_standalone[k]=tags[k][0]?standalone:true;
  if(pending){snprintf(edits[k],sizeof(edits[k]),"%s",pending->tags);edit_standalone[k]=!pending->bracket;}was_pending[k]=pending?pending->id:0;
  igPushID_Int(k);igTableNextRow(0,0);igTableSetColumnIndex(0);igBeginDisabled(pending!=NULL);igSetNextItemWidth(-1);igInputText("##detection_tag",edits[k],sizeof(edits[k]),ImGuiInputTextFlags_CharsUppercase|ImGuiInputTextFlags_CallbackCharFilter,clan_tag_filter,NULL);igEndDisabled();
  igTableSetColumnIndex(1);igAlignTextToFramePadding();igBeginDisabled(pending!=NULL||!edits[k][0]);if(clan_standalone_checkbox(LocalizeLabel("TEXT_CLAN_TAG_STANDALONE"),edits[k],&edit_standalone[k]))ui_settings_mark_seen("CLAN_TAG_STANDALONE");igEndDisabled();if(bubble&&k==0)clan_standalone_bubble();
  igTableSetColumnIndex(2);igBeginDisabled(pending||!approved[k][0]);if(icon_button("##remove_detection_tag",0xe9ac,igGetFrameHeight())){if(run((social_command){.action=SOCIAL_REQUEST_CLAN_TAGS,.team_id=team->id,.value=k+1,.code=""}))ui_settings_mark_seen("TEXT_CLAN_TRIGGER_TAGS");}igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_REQUEST_CLAN_TAG_REMOVAL"));
  const char* key=pending?"TEXT_CLAN_TAG_REQUEST_PENDING":approved[k][0]?"TEXT_CHANGE_CLAN_TAG":"TEXT_REQUEST_CLAN_TAGS";
  bool want_standalone=edit_standalone[k]&&!clan_tag_bracket_forced(edits[k]),changed=strcmp(edits[k],approved[k])||(edits[k][0]&&want_standalone!=approved_standalone[k]);
  igTableSetColumnIndex(3);if(pending){igPushStyleVar_Float(ImGuiStyleVar_DisabledAlpha,1);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.65f,.32f,.06f,1});igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.82f,.52f,1});}
  igBeginDisabled(pending||!changed);if(igButton(LocalizeLabel(key),(ImVec2){-1,0})){if(run((social_command){.action=SOCIAL_REQUEST_CLAN_TAGS,.team_id=team->id,.value=k+1,.code=edits[k],.channel=(social_channel)(want_standalone?2:1)}))ui_settings_mark_seen("TEXT_CLAN_TRIGGER_TAGS");}igEndDisabled();if(pending){igPopStyleColor(2);igPopStyleVar(1);}igPopID();
 }
 igEndTable();
 for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_CLAN_TAG_REQUEST&&d->requests[i].team_id==team->id)igTextWrapped("%s: %s",LocalizeText("TEXT_PENDING_331551B0"),d->requests[i].reason);
}
