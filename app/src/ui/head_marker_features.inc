static void head_marker_features_popup(user_settings* usrs){
    // The Smart head marker's features: race detection, with how near a race starts, and race hints.
    if(head_marker_features_requested){head_marker_features_requested=false;igOpenPopup_Str("##head_marker_features",0);}
    {ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});float marker_width=fminf(940,igGetMainViewport()->Size.x*.96f);igSetNextWindowSize((ImVec2){marker_width,0},ImGuiCond_Always);
     igSetNextWindowSizeConstraints((ImVec2){marker_width,0},(ImVec2){marker_width,igGetMainViewport()->Size.y*.9f},NULL,NULL);
     igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
     if(igBeginPopupModal("##head_marker_features",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize)){
       igTextColored((ImVec4){.6f,.8f,1,1},"%s",LocalizeText("TEXT_HEAD_MARKER_FEATURES_TITLE"));
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_HEAD_MARKER_FEATURES_ABOUT"));igPopTextWrapPos();
       igSeparator();
       if(igBeginTable("##marker_feature_columns",2,ImGuiTableFlags_SizingStretchSame|ImGuiTableFlags_BordersInnerV,(ImVec2){0,0},0)){igTableNextRow(0,0);igTableSetColumnIndex(0);
       // Danger hints: red arrows to the sides the snake cannot turn to.
       igCheckbox(LocalizeLabel("TEXT_DANGER_HINTS"),&usrs->danger_hints);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_DANGER_HINTS_ABOUT"));igPopTextWrapPos();
       igSeparator();
       igCheckbox(LocalizeLabel("TEXT_RACE_DETECTION"),&usrs->race_detection);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RACE_DETECTION_ABOUT"));igPopTextWrapPos();
       igBeginDisabled(!usrs->race_detection);
       igTextUnformatted(LocalizeText("TEXT_RACE_REACH_ALONG"),NULL);igSetNextItemWidth(-1);
       igSliderFloat("##race reach along",&usrs->race_reach_along,.5f,8,LocalizeText("TEXT_RACE_REACH_VALUE"),ImGuiSliderFlags_AlwaysClamp);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RACE_REACH_ALONG_ABOUT"));igPopTextWrapPos();
       igTextUnformatted(LocalizeText("TEXT_RACE_REACH_SIDE"),NULL);igSetNextItemWidth(-1);
       igSliderFloat("##race reach side",&usrs->race_reach_side,.5f,4,LocalizeText("TEXT_RACE_REACH_VALUE"),ImGuiSliderFlags_AlwaysClamp);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RACE_REACH_SIDE_ABOUT"));igPopTextWrapPos();
       igSeparator();
       igTextUnformatted(LocalizeText("TEXT_RACE_LEVEL"),NULL);igSetNextItemWidth(-1);
       igSliderFloat("##race level",&usrs->race_level,.05f,1,LocalizeText("TEXT_RACE_REACH_VALUE_2"),ImGuiSliderFlags_AlwaysClamp);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RACE_LEVEL_ABOUT"));igPopTextWrapPos();
       igSeparator();
       igTableSetColumnIndex(1);
       igCheckbox(LocalizeLabel("TEXT_RACE_HINTS"),&usrs->race_hints);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RACE_HINTS_ABOUT"));igPopTextWrapPos();
       // The hint's thresholds, to tune it by.
       igBeginDisabled(!usrs->race_hints);
       igTextUnformatted(LocalizeText("TEXT_RACE_KILL_REACH"),NULL);igSetNextItemWidth(-1);
       igSliderFloat("##race kill reach",&usrs->race_kill_reach,.2f,2,"%.2f",ImGuiSliderFlags_AlwaysClamp);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RACE_KILL_REACH_ABOUT"));igPopTextWrapPos();
       igTextUnformatted(LocalizeText("TEXT_RACE_HEAD_SHARE"),NULL);igSetNextItemWidth(-1);
       igSliderFloat("##race head share",&usrs->race_head_share,0,1.5f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RACE_HEAD_SHARE_ABOUT"));igPopTextWrapPos();
       igTextUnformatted(LocalizeText("TEXT_RACE_DEATH_REACH"),NULL);igSetNextItemWidth(-1);
       igSliderFloat("##race death reach",&usrs->race_death_reach,.2f,2,"%.2f",ImGuiSliderFlags_AlwaysClamp);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RACE_DEATH_REACH_ABOUT"));igPopTextWrapPos();
       igTextUnformatted(LocalizeText("TEXT_RACE_MARGIN"),NULL);igSetNextItemWidth(-1);
       igSliderFloat("##race margin",&usrs->race_margin,-1,1,LocalizeText("TEXT_RACE_REACH_VALUE_2"),ImGuiSliderFlags_AlwaysClamp);
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RACE_MARGIN_ABOUT"));igPopTextWrapPos();
       // What these come to: the lead a swipe takes between two small snakes at the same speed, side by side.
       // Worked out again only when a threshold moves.
       {static char lead[3][16];static float tuned[5]={-1};float apart[3]={.8f,1,1.2f};
        float now[5]={usrs->race_kill_reach,usrs->race_head_share,usrs->race_death_reach,usrs->race_margin,0};
        if(memcmp(now,tuned,sizeof(now))){memcpy(tuned,now,sizeof(now));
         for(int k=0;k<3;k++){float l=race_hint_lead_needed(usrs,apart[k]);if(isnan(l))snprintf(lead[k],sizeof(lead[k]),"-");else snprintf(lead[k],sizeof(lead[k]),"%.2f",l);}}
        igTextColored((ImVec4){.5f,.9f,.55f,1},LocalizeText("TEXT_RACE_LEAD_NEEDED"),lead[0],lead[1],lead[2]);}
       igEndDisabled();
       igEndDisabled();
       igEndTable();}
       igSeparator();
       if(igButton(LocalizeLabel("TEXT_REVERSE_DEFAULTS"),(ImVec2){0,0}))user_settings_head_marker_features_default(usrs);
       igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
       igEndPopup();}
     igPopStyleVar(2);}
}
