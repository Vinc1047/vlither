static const social_request* region_request_own(const social_snapshot* d){
 for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_REGION_REQUEST&&d->requests[i].actor_id==d->self_id)return &d->requests[i];return NULL;
}
static int region_requests_waiting(const social_snapshot* d){int n=0;for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_REGION_REQUEST&&own_decidable(d,&d->requests[i]))n++;return n;}
static void region_requests_admin(const social_snapshot* d){
 ui_settings_mark_seen("TEXT_REGION_REQUESTS");
 static social_id reason_for;static char reason[128];bool any=false;
 for(size_t i=0;i<d->request_count;i++){
  const social_request* r=&d->requests[i];if(r->type!=SOCIAL_REGION_REQUEST||!own_decidable(d,r))continue;
  const social_profile* p=social_get_profile(d,r->actor_id);if(!p)continue;
  any=true;igPushID_Int(r->id);admin_card_begin("region_request");user_link(d,p->id,name_of(d,p->id));
  int to=r->feature>=0&&r->feature<SOCIAL_REGIONS?r->feature:0;igText("%s  ->  %s",LocalizeText(region_names[p->region>=0&&p->region<SOCIAL_REGIONS?p->region:0]),LocalizeText(region_names[to]));
  char typed[128];snprintf(typed,sizeof(typed),"%s",reason_for==r->id?reason:"");igSetNextItemWidth(-1);
  if(igInputTextWithHint("##region_reason",LocalizeText("TEXT_HANDLE_DENY_REASON"),typed,sizeof(typed),0,NULL,NULL)){reason_for=r->id;snprintf(reason,sizeof(reason),"%s",typed);}
  if(colored_action(LocalizeLabel("TEXT_ACCEPT_89713B9C"),true))run((social_command){.action=SOCIAL_ACCEPT_REQUEST,.item_id=r->id});
  igSameLine(0,8);igBeginDisabled(reason_for!=r->id||!reason[strspn(reason," ")]);if(colored_action(LocalizeLabel("TEXT_DENY_05A2D733"),false))run((social_command){.action=SOCIAL_REJECT_REQUEST,.item_id=r->id,.text=reason});igEndDisabled();
  admin_card_end();igPopID();
 }
 if(!any)centered_heading(LocalizeText("TEXT_REGION_NO_REQUESTS"),(ImVec4){.65f,.7f,.75f,1});
}
