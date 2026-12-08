// Clan marker pictures use the same content hash protocol as avatars, keyed by
// both membership IDs. The 16px images are expanded only for the UI pixel atlas.
static bool marker_pixels(const unsigned char* bytes,size_t size,uint32_t* out){
 int w=0,h=0,c=0;if(size<8||memcmp(bytes,"\x89PNG",4)||!stbi_info_from_memory(bytes,(int)size,&w,&h,&c)||w!=h||(w!=16&&w!=32))return false;
 unsigned char* rgba=stbi_load_from_memory(bytes,(int)size,&w,&h,&c,4);if(!rgba)return false;
 for(int y=0;y<32;y++)for(int x=0;x<32;x++)memcpy(&out[y*32+x],rgba+4*((y*w/32)*w+x*w/32),4);stbi_image_free(rgba);return true;
}
static void marker_cache_file(char* path,size_t size,social_id team,social_id user,uint64_t hash){snprintf(path,size,"%s/marker_%u_%u_%016llx.png",picture_cache(),team,user,(unsigned long long)hash);}
static bool marker_cache_load(social_clan_marker* marker,uint64_t hash){
 char path[USERDATA_PATH_MAX];marker_cache_file(path,sizeof(path),marker->team_id,marker->user_id,hash);FILE* f=fopen(path,"rb");if(!f)return false;
 unsigned char bytes[8192];size_t got=fread(bytes,1,sizeof(bytes),f);bool complete=fgetc(f)==EOF;fclose(f);
 if(!complete||picture_hash(bytes,got)!=hash||!marker_pixels(bytes,got,marker->image)){remove(path);return false;}marker->image_hash=hash;return true;
}
static void marker_cache_store(const social_clan_marker* marker,const unsigned char* bytes,size_t size){
 char path[USERDATA_PATH_MAX],older[USERDATA_PATH_MAX],part[USERDATA_PATH_MAX+24];marker_cache_file(path,sizeof(path),marker->team_id,marker->user_id,marker->image_hash);
 const char* cache=picture_cache();snprintf(older,sizeof(older),"%s/marker_%u_%u_*.png",cache,marker->team_id,marker->user_id);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 _mkdir(cache);WIN32_FIND_DATAA found;HANDLE search=FindFirstFileA(older,&found);if(search!=INVALID_HANDLE_VALUE){do{char old[USERDATA_PATH_MAX+MAX_PATH];snprintf(old,sizeof(old),"%s/%s",cache,found.cFileName);if(strcmp(old,path))remove(old);}while(FindNextFileA(search,&found));FindClose(search);}
#else
 mkdir(cache,0755);glob_t found;if(!glob(older,0,NULL,&found)){for(size_t i=0;i<found.gl_pathc;i++)if(strcmp(found.gl_pathv[i],path))remove(found.gl_pathv[i]);globfree(&found);}
#endif
 // another running client may store the same marker: written under another name first
 snprintf(part,sizeof(part),"%s.%08x.part",path,(unsigned)(mg_millis()*2654435761u^(uintptr_t)&part));
 FILE* f=fopen(part,"wb");if(!f)return;bool written=fwrite(bytes,1,size,f)==size;if(fclose(f)||!written||rename(part,path))remove(part);
}
static bool marker_kept_picture(remote_state* r,struct mg_str item,social_clan_marker* marker,const social_clan_marker* held){
 size_t got=json_picture(item,"$.image");
 if(got){if(!marker_pixels(picture_data,got,marker->image))return false;marker->image_hash=picture_hash(picture_data,got);if(!held||held->image_hash!=marker->image_hash)marker_cache_store(marker,picture_data,got);return true;}
 int length=0,offset=mg_json_get(item,"$.image",&length);if(offset<0)return false;const char* value=item.buf+offset;
 if(length==3&&!memcmp(value,"\"=\"",3)){if(held&&held->has_image){memcpy(marker->image,held->image,sizeof(marker->image));marker->image_hash=held->image_hash;return true;}if(r)r->full_snapshot=true;return false;}
 if(length!=19||value[1]!='#')return false;char digits[17];memcpy(digits,value+2,16);digits[16]=0;uint64_t wanted=strtoull(digits,NULL,16);
 if(held&&held->has_image&&held->image_hash==wanted){memcpy(marker->image,held->image,sizeof(marker->image));marker->image_hash=wanted;return true;}
 if(r&&r->cache_reads<PICTURE_READS){r->cache_reads++;if(marker_cache_load(marker,wanted))return true;
  if(r->need_count<PICTURE_NEEDS){size_t used=strlen(r->need);snprintf(r->need+used,sizeof(r->need)-used,"%sm%u:%u",used?",":"",marker->team_id,marker->user_id);r->need_count++;}else r->reads_left=true;
 }else if(r)r->reads_left=true;
 if(held&&held->has_image){memcpy(marker->image,held->image,sizeof(marker->image));marker->image_hash=held->image_hash;return true;}return false;
}
