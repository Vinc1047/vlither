static int clan_tag_requests_waiting(const social_snapshot* d){int count=0;for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_CLAN_TAG_REQUEST&&own_decidable(d,&d->requests[i]))count++;return count;}
static void clan_tag_requests_admin(const social_snapshot* d){
 static char reason[128];static social_id reason_for;
 for(size_t i=0;i<d->request_count;i++){
  const social_request* r=&d->requests[i];if(r->type!=SOCIAL_CLAN_TAG_REQUEST||!own_decidable(d,r))continue;
  igPushID_Int(r->id);admin_card_begin("clan_tag_request");user_link(d,r->actor_id,name_of(d,r->actor_id));igTextWrapped("%s",r->reason);
  if(reason_for!=r->id)reason[0]=0;
  if(igInputTextWithHint("##clan_tag_reason",LocalizeText("TEXT_HANDLE_DENY_REASON"),reason,sizeof(reason),0,NULL,NULL))reason_for=r->id;
  if(colored_action(LocalizeLabel("TEXT_ACCEPT_89713B9C"),true))run((social_command){.action=SOCIAL_ACCEPT_REQUEST,.item_id=r->id});igSameLine(0,8);
  igBeginDisabled(reason_for!=r->id||!reason[strspn(reason," ")]);if(colored_action(LocalizeLabel("TEXT_DENY_05A2D733"),false))run((social_command){.action=SOCIAL_REJECT_REQUEST,.item_id=r->id,.text=reason});igEndDisabled();
  admin_card_end();igPopID();
 }
}
