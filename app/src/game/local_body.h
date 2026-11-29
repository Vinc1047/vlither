#ifndef VLITHER_LOCAL_BODY_H
#define VLITHER_LOCAL_BODY_H
// Local body path ported from the APK's single_player update. No synthetic
// network packet may extrapolate a point along an out-of-date heading.
static inline void local_body_scale(game_data* g,snake* o){
 o->sc=fminf(6,1+(o->sct-2)/106.f);o->scang=.13f+.87f*powf((7-o->sc)/6,2);
 o->ssp=g->data.nsp1+g->data.nsp2*o->sc;o->fsp=o->ssp+.1f;o->wsep=fmaxf(GD_NSEP,6*o->sc);
}
static inline void local_body_length(game_data* g,snake* o){
 float old=o->tl;o->tl=o->sct+fminf(1,o->fam);float delta=o->tl-old;
 if(fabsf(delta)<1e-6f)return;
 for(int j=0,k=o->flpos;j<GD_EEZ;j++,k=(k+1)%GD_EEZ)o->fls[k]-=delta*g->data.xfas[j];
 o->fl=o->fls[o->flpos];o->fltg=GD_EEZ;
}
static inline void local_body_shrink(game_data* g,snake* o){
 if(o->sct<=2)return;
 for(int k=0;k<tdarray_length(o->pts);k++)if(!o->pts[k].dying){o->pts[k].dying=true;o->sct--;break;}
 local_body_scale(g,o);local_body_length(g,o);
}
static inline bool local_body_advance(game_data* g,snake* o){
 int count=tdarray_length(o->pts);if(!count)return false;
 body_part* last=o->pts+count-1;float dx=o->xx-last->xx,dy=o->yy-last->yy,distance=hypotf(dx,dy);
 if(distance<o->msl)return false;
 bool grow=o->fam>=1&&o->sct<400;
 if(grow){o->fam-=1;o->sct++;}else for(int k=0;k<count;k++)if(!o->pts[k].dying){o->pts[k].dying=true;break;}
 body_part point={0};point.xx=o->xx;point.yy=o->yy;point.smu=1;point.ltn=distance/o->msl;point.ebx=dx;point.eby=dy;
 point.iang=fmodf(atan2f(dy,dx)+PI2,PI2)*65536/PI2;
 tdarray_push(&o->pts,&point);count=tdarray_length(o->pts);
 int lead=count-3,n=0,shape=3;
 for(int k=lead-1;k>=0;k--){
  body_part* a=o->pts+k;body_part* b=o->pts+lead;float ox=a->xx,oy=a->yy,os=a->smu;
  n++;float blend=g->data.cst*fminf(1,n/4.f);a->xx+=(b->xx-a->xx)*blend;a->yy+=(b->yy-a->yy)*blend;
  a->smu=g->data.smus[shape];if(shape<GD_SMUC_M3)shape++;
  if(o->iiv){
   for(int j=0,p=a->fpos;j<GD_EEZ;j++,p=(p+1)%GD_EEZ){a->fxs[p]-=(a->xx-ox)*g->data.xfas[j];a->fys[p]-=(a->yy-oy)*g->data.xfas[j];a->fsmus[p]-=(a->smu-os)*g->data.xfas[j];}
   a->fx=a->fxs[a->fpos];a->fy=a->fys[a->fpos];a->fsmu=a->fsmus[a->fpos];a->ftg=GD_EEZ;
  }
  lead=k;
 }
 local_body_scale(g,o);if(grow)local_body_length(g,o);
 // Only the fractional body length is smoothed. Head coordinates stay exactly
// where the local integrator put them, as in the APK.
 float delta=1-o->chl;o->chl=0;
 if(o->iiv){for(int j=0,p=o->fpos;j<GD_EEZ;j++,p=(p+1)%GD_EEZ)o->fchls[p]-=delta*g->data.xfas[j];o->fchl=o->fchls[o->fpos];o->ftg=GD_EEZ;}
 return true;
}
#endif
