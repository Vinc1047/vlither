// The legacy single drawing stays intact; a missing library imports it once.
static food_shape_entry shape_entries[FOOD_SHAPE_LIMIT];
static int shape_count;static uint32_t shape_next=1,shape_seed;static bool shape_loaded;
static const char* shape_template_keys[]={"TEXT_FOOD_TEMPLATE_RING","TEXT_FOOD_TEMPLATE_STAR","TEXT_FOOD_TEMPLATE_CRESCENT","TEXT_FOOD_TEMPLATE_HALF_MOON","TEXT_FOOD_TEMPLATE_PLANET","TEXT_FOOD_TEMPLATE_SATURN","TEXT_FOOD_TEMPLATE_HEART","TEXT_FOOD_TEMPLATE_DIAMOND","TEXT_FOOD_TEMPLATE_HEXAGON","TEXT_FOOD_TEMPLATE_FLOWER","TEXT_FOOD_TEMPLATE_COMET","TEXT_FOOD_TEMPLATE_SNOWFLAKE"};
int food_shape_template_count(void){return (int)(sizeof(shape_template_keys)/sizeof(shape_template_keys[0]));}
const char* food_shape_template_key(int index){return shape_template_keys[index>=0&&index<food_shape_template_count()?index:0];}
static bool shape_polygon(float x,float y,const float* vx,const float* vy,int count){bool inside=false;for(int i=0,j=count-1;i<count;j=i++)if(((vy[i]>y)!=(vy[j]>y))&&(x<(vx[j]-vx[i])*(y-vy[i])/(vy[j]-vy[i])+vx[i]))inside=!inside;return inside;}
void food_shape_template(unsigned char* out,int which){
 memset(out,0,N*N);if(which<=0||which>=food_shape_template_count()){food_shape_default(out);return;}
 float vx[10],vy[10];int points=which==1?10:6;
 for(int i=0;i<points;i++){float angle=-1.57079633f+i*6.2831853f/points,r=which==1&&i%2?23:52;vx[i]=64+cosf(angle)*r;vy[i]=64+sinf(angle)*r;}
 for(int y=1;y<N-1;y++)for(int x=1;x<N-1;x++){float dx=x+.5f-64,dy=y+.5f-64,r=hypotf(dx,dy);bool fill=false;
  switch(which){
   case 1:case 8:fill=shape_polygon(x+.5f,y+.5f,vx,vy,points);break;
   case 2:fill=r<50&&hypotf(dx-22,dy+7)>44;break;
   case 3:fill=r<50&&dx<=0;break;
   case 4:fill=r<46;break;
   case 5:{float u=dx*.94f+dy*.342f,v=-dx*.342f+dy*.94f;float outer=u*u/(58*58.f)+v*v/(21*21.f),inner=u*u/(49*49.f)+v*v/(13*13.f);if(outer<1&&inner>1)out[y*N+x]=5;fill=r<35;break;}
   case 6:{float hx=dx/45,hy=-dy/45,z=hx*hx+hy*hy-1;fill=z*z*z-hx*hx*hy*hy*hy<0;break;}
   case 7:fill=fabsf(dx)+fabsf(dy)<55;break;
   case 9:fill=r<36+14*cosf(5*atan2f(dy,dx));break;
  }if(fill)out[y*N+x]=1;
 }
 if(which==4){food_shape_dot(out,47,50,23,6);food_shape_dot(out,52,68,20,6);food_shape_dot(out,80,75,25,6);food_shape_dot(out,86,45,15,2);}
 if(which==9)food_shape_dot(out,64,64,18,5);
 if(which==10){food_shape_line(out,20,15,84,74,13,1);food_shape_line(out,17,36,77,83,9,1);food_shape_line(out,44,15,91,67,8,1);food_shape_dot(out,85,80,45,1);food_shape_dot(out,91,75,12,2);}
 if(which==11){for(int i=0;i<6;i++){float a=i*1.04719755f,ux=cosf(a),uy=sinf(a);food_shape_line(out,64,64,(int)(64+ux*51),(int)(64+uy*51),6,1);for(int side=-1;side<=1;side+=2){float b=a+side*.8f;food_shape_line(out,(int)(64+ux*30),(int)(64+uy*30),(int)(64+ux*30+cosf(b)*18),(int)(64+uy*30+sinf(b)*18),5,1);}}}
}
static void shape_library_load(void){
 if(shape_loaded)return;shape_loaded=true;shape_seed=(uint32_t)rand()^((uint32_t)rand()<<16)^0x9e3779b9u;
 FILE* f=fopen(FOOD_SHAPE_LIBRARY_FILE,"rb");bool okay=false;
 if(f){char magic[8];uint32_t count=0,next=0;okay=fread(magic,1,8,f)==8&&!memcmp(magic,"VLSHAP01",8)&&fread(&count,4,1,f)==1&&count<=FOOD_SHAPE_LIMIT&&fread(&next,4,1,f)==1&&next;
  for(uint32_t i=0;okay&&i<count;i++){food_shape_entry* e=&shape_entries[i];unsigned char enabled=0;okay=fread(&e->id,4,1,f)==1&&e->id&&e->id<next&&fread(&enabled,1,1,f)==1&&enabled<=1&&fread(e->name,1,FOOD_SHAPE_NAME,f)==FOOD_SHAPE_NAME&&memchr(e->name,0,FOOD_SHAPE_NAME)&&fread(e->cells,1,N*N,f)==N*N;e->enabled=enabled!=0;
   for(int j=0;okay&&j<N*N;j++)if(e->cells[j]>=FOOD_SHAPE_COLORS)okay=false;for(uint32_t j=0;okay&&j<i;j++)if(shape_entries[j].id==e->id)okay=false;
  }if(okay){shape_count=(int)count;shape_next=next;}fclose(f);
 }
 if(!okay){shape_count=1;shape_next=2;memset(shape_entries,0,sizeof(shape_entries));shape_entries[0].id=1;shape_entries[0].enabled=true;strcpy(shape_entries[0].name,"Custom Shape");food_shape_load(shape_entries[0].cells);}
}
static bool shape_library_write(void){
 const char* temporary=FOOD_SHAPE_LIBRARY_FILE ".tmp";FILE* f=fopen(temporary,"wb");if(!f)return false;uint32_t count=(uint32_t)shape_count;
 bool okay=fwrite("VLSHAP01",1,8,f)==8&&fwrite(&count,4,1,f)==1&&fwrite(&shape_next,4,1,f)==1;
 for(int i=0;okay&&i<shape_count;i++){const food_shape_entry* e=&shape_entries[i];unsigned char enabled=e->enabled;okay=fwrite(&e->id,4,1,f)==1&&fwrite(&enabled,1,1,f)==1&&fwrite(e->name,1,FOOD_SHAPE_NAME,f)==FOOD_SHAPE_NAME&&fwrite(e->cells,1,N*N,f)==N*N;}
 if(fclose(f))okay=false;
#ifdef _WIN32
 if(okay)okay=MoveFileExA(temporary,FOOD_SHAPE_LIBRARY_FILE,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
 if(okay)okay=rename(temporary,FOOD_SHAPE_LIBRARY_FILE)==0;
#endif
 if(!okay)remove(temporary);return okay;
}
static void shape_library_changed(void){if(!++revision)revision=1;}
int food_shape_library_count(void){shape_library_load();return shape_count;}
int food_shape_library_enabled(void){shape_library_load();int n=0;for(int i=0;i<shape_count;i++)n+=shape_entries[i].enabled;return n;}
const food_shape_entry* food_shape_library_get(int index){shape_library_load();return index>=0&&index<shape_count?&shape_entries[index]:NULL;}
const food_shape_entry* food_shape_library_find(uint32_t id){shape_library_load();for(int i=0;i<shape_count;i++)if(shape_entries[i].id==id)return &shape_entries[i];return NULL;}
uint32_t food_shape_library_store(uint32_t id,const char* name,const unsigned char* cells){
 shape_library_load();if(!name||!name[0]||!cells||strlen(name)>=FOOD_SHAPE_NAME)return 0;for(int i=0;i<N*N;i++)if(cells[i]>=FOOD_SHAPE_COLORS)return 0;
 int index=-1;for(int i=0;i<shape_count;i++)if(shape_entries[i].id==id)index=i;
 if(id&&index<0)return 0;bool adding=!id;if(adding&&(shape_count>=FOOD_SHAPE_LIMIT||shape_next==UINT32_MAX))return 0;
 if(adding)index=shape_count++;food_shape_entry old=shape_entries[index];uint32_t old_next=shape_next;
 food_shape_entry* e=&shape_entries[index];if(adding){memset(e,0,sizeof(*e));e->id=shape_next++;e->enabled=true;}snprintf(e->name,sizeof(e->name),"%s",name);memcpy(e->cells,cells,N*N);
 if(!shape_library_write()){shape_entries[index]=old;shape_next=old_next;if(adding)shape_count--;return 0;}shape_library_changed();return e->id;
}
bool food_shape_library_enable(uint32_t id,bool enabled){shape_library_load();for(int i=0;i<shape_count;i++)if(shape_entries[i].id==id){bool old=shape_entries[i].enabled;if(old==enabled)return true;shape_entries[i].enabled=enabled;if(!shape_library_write()){shape_entries[i].enabled=old;return false;}shape_library_changed();return true;}return false;}
bool food_shape_library_delete(uint32_t id){shape_library_load();int index=-1;for(int i=0;i<shape_count;i++)if(shape_entries[i].id==id)index=i;if(index<0)return false;food_shape_entry old=shape_entries[index];memmove(shape_entries+index,shape_entries+index+1,(shape_count-index-1)*sizeof(old));shape_count--;
 if(!shape_library_write()){memmove(shape_entries+index+1,shape_entries+index,(shape_count-index)*sizeof(old));shape_entries[index]=old;shape_count++;return false;}shape_library_changed();return true;}
float food_shape_rotation(uint32_t key){shape_library_load();key^=shape_seed^0xa341316cu;key^=key>>16;key*=0x7feb352du;key^=key>>15;key*=0x846ca68bu;key^=key>>16;return (key>>8)*(6.28318530718f/16777216.f);}
int food_shape_library_tile(uint32_t key){shape_library_load();static int enabled[FOOD_SHAPE_LIMIT],count;static unsigned choices_revision;if(choices_revision!=revision){count=0;for(int i=0;i<shape_count;i++)if(shape_entries[i].enabled)enabled[count++]=i+1;choices_revision=revision;}if(!count)return 0;
 key^=shape_seed;key^=key>>16;key*=0x7feb352du;key^=key>>15;key*=0x846ca68bu;key^=key>>16;return enabled[key%(uint32_t)count];}

bool food_shape_library_ensure(void){
 shape_library_load();static unsigned atlas_revision;if(atlas_revision==revision)return true;
 const int side=N*FOOD_SHAPE_ATLAS_GRID;unsigned char* image=calloc((size_t)side*side,4);if(!image)return false;unsigned char fallback[N*N];memset(fallback,0,sizeof(fallback));food_shape_dot(fallback,64,64,112,1);
 for(int tile=0;tile<=shape_count;tile++){const unsigned char* cells=tile?shape_entries[tile-1].cells:fallback;int left=(tile%FOOD_SHAPE_ATLAS_GRID)*N,top=(tile/FOOD_SHAPE_ATLAS_GRID)*N;
  for(int y=1;y<N-1;y++)for(int x=1;x<N-1;x++){unsigned char value=cells[y*N+x];if(value>=FOOD_SHAPE_COLORS)value=0;unsigned char* p=image+4*((size_t)(top+y)*side+left+x);for(int c=0;c<3;c++)p[c]=value>1?food_shape_palette[value][c]:0;p[3]=value==1?255:0;}
 }
 FILE* f=fopen(FOOD_SHAPE_ATLAS_FILE,"wb");bool okay=false;if(f){okay=stbi_write_png_to_func(write_to_file,f,side,side,4,image,side*4)&&!ferror(f);if(fclose(f))okay=false;}free(image);if(okay)atlas_revision=revision;return okay;
}
