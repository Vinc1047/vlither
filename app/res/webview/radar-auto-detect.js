// Runs inside the stream's WebView, only while automatic minimap detection is requested.
// Finds a dark circular map using edge coverage around its perimeter, rather than one bright pixel.
function vlitherDetectRadar(pixels,width,height) {
  const light=new Float32Array(width*height);
  for(let i=0;i<light.length;i++)light[i]=Math.max(pixels[i*4],pixels[i*4+1],pixels[i*4+2]);
  const sample=(x,y)=>light[((y+.5)|0)*width+((x+.5)|0)];
  const abs=Math.abs,max=Math.max,min=Math.min;
  const angles=24, rings=[];
  for(let r=Math.max(5,Math.round(height*.025));r<=height*.3;r+=2){
    const offsets=[];
    for(let k=0;k<angles;k++){const a=k*Math.PI*2/angles;offsets.push([Math.cos(a),Math.sin(a)]);}
    rings.push({r,offsets});
  }
  // QR finder squares contain a 1:1:3:1:1 black/white run in both axes.
  // Mask the finders and QR rectangles before evaluating circular map edges.
  const finders=[],qrBoxes=[];
  function ratio(runs){const total=runs.reduce((a,b)=>a+b,0),m=total/7;if(m<.65)return 0;for(let k=0;k<5;k++)if(abs(runs[k]-(k===2?3:1)*m)>(k===2?1.3:.85)*m)return 0;return m;}
  const black=(x,y)=>x>=0&&y>=0&&x<width&&y<height&&sample(x,y)<110;
  function vertical(x,y){if(!black(x,y))return null;let top=y,bottom=y;
    while(top>0&&black(x,top-1))top--;while(bottom+1<height&&black(x,bottom+1))bottom++;
    let a=top-1,b=bottom+1,wa=0,wb=0,ba=0,bb=0;
    while(a>=0&&!black(x,a)){wa++;a--;}while(a>=0&&black(x,a)){ba++;a--;}
    while(b<height&&!black(x,b)){wb++;b++;}while(b<height&&black(x,b)){bb++;b++;}
    const m=ratio([ba,wa,bottom-top+1,wb,bb]);return m?{y:(top+bottom)/2,m}:null;
  }
  for(let y=1;y<height-1;y++){
    const runs=[];let start=0,last=black(0,y);
    for(let x=1;x<=width;x++){const bit=x<width?black(x,y):!last;if(bit===last)continue;
      runs.push({black:last,start,length:x-start});start=x;last=bit;
      if(runs.length<5)continue;const r=runs.slice(-5);if(!r[0].black||!r[2].black||!r[4].black)continue;
      const m=ratio(r.map(v=>v.length));if(!m)continue;const cx=r[2].start+(r[2].length-1)/2,v=vertical(Math.round(cx),y);
      if(!v||abs(v.m-m)>Math.max(1,m*.65))continue;
      if(finders.length<32&&!finders.some(f=>Math.hypot(f.x-cx,f.y-v.y)<m*3))finders.push({x:cx,y:v.y,m:(m+v.m)/2});
    }
  }
  for(const a of finders)for(const b of finders)for(const c of finders){
    if(a===b||a===c||b===c)continue;const m=Math.max(a.m,b.m,c.m);
    if(abs(a.y-b.y)>m*2||abs(a.x-c.x)>m*2||abs(a.x-b.x)<m*9||abs(a.y-c.y)<m*9)continue;
    const dx=abs(a.x-b.x),dy=abs(a.y-c.y);if(abs(dx-dy)>Math.max(dx,dy)*.25)continue;
    if(qrBoxes.length>=16)continue;
    if(Math.max(a.m,b.m,c.m)>Math.min(a.m,b.m,c.m)*1.5)continue;
    qrBoxes.push({x0:Math.min(a.x,b.x,c.x)-m*5,y0:Math.min(a.y,b.y,c.y)-m*5,x1:Math.max(a.x,b.x,c.x)+m*5,y1:Math.max(a.y,b.y,c.y)+m*5});
  }
  function qrAt(x,y,r){return finders.some(f=>Math.hypot(x-f.x,y-f.y)<f.m*5+r*.3)||qrBoxes.some(b=>x>=b.x0&&x<=b.x1&&y>=b.y0&&y<=b.y1);}
  function zone(x,y){const corner=(x<width*.28||x>width*.72)&&(y<height*.34||y>height*.66);if(corner)return 0;return x<width*.2||x>width*.8||y<height*.26||y>height*.74?1:2;}
  let best=null;

  function score(cx,cy,r,offsets) {
    if(qrAt(cx,cy,r))return null;
    let hits=0,total=0,inside=0,bright=0;
    for(let k=0;k<angles;k++){
      // Spread the early rejection samples around the whole circle.
      const o=offsets[(k*7)%angles],x=o[0],y=o[1];
      const inner=sample(cx+x*(r-2),cy+y*(r-2)),outer=sample(cx+x*(r+2),cy+y*(r+2)),rim=sample(cx+x*r,cy+y*r);
      const edge=max(abs(rim-inner),abs(rim-outer),abs(inner-outer)*.8);
      const tangent=max(abs(rim-sample(cx+x*r-y*2,cy+y*r+x*2)),abs(rim-sample(cx+x*r+y*2,cy+y*r-x*2)));
      if(edge>=9&&edge>=tangent+4)hits++;
      total+=min(80,edge);
      const v=sample(cx+x*r*.55,cy+y*r*.55);inside+=v;if(v>145)bright++;
      if(k===7&&hits<5)return null;
    }
    const coverage=hits/angles,mean=inside/angles;
    if(coverage<.75||mean>105||bright>angles*.2)return null;
    const value=total/angles*coverage*(1-bright/angles)*(1+.15*(abs(cx/width-.5)+abs(cy/height-.5)));
    return value>=11?{x:cx/width,y:cy/height,size:r*2/height,score:value,confidence:Math.min(1,coverage*(value/25))}:null;
  }
  // Corners always win over edge-only candidates, even if a central overlay has stronger contrast.
  // Central content is never an automatic fallback; it remains selectable manually.
  let selectedZone=0;
  for(let pass=0;pass<2&&!best;pass++){selectedZone=pass;
    for(const ring of rings){const r=ring.r;
      for(let y=r+2;y<height-r-2;y+=2)for(let x=r+2;x<width-r-2;x+=2){if(zone(x,y)!==pass)continue;const found=score(x,y,r,ring.offsets);if(found&&(!best||found.score>best.score))best=found;}
    }
  }
  if(!best)return null;
  // Refine the coarse centre and radius to a video-pixel-scale crop.
  const cx=best.x*width,cy=best.y*height,rr=best.size*height*.5;
  const offsets=rings[0].offsets;
  for(let r=Math.max(5,rr-2);r<=rr+2;r++)for(let y=cy-3;y<=cy+3;y++)for(let x=cx-3;x<=cx+3;x++){
    if(x-r-2<0||y-r-2<0||x+r+2>=width||y+r+2>=height)continue;
    if(zone(x,y)!==selectedZone)continue;
    const found=score(x,y,r,offsets);if(found&&found.score>best.score)best=found;
  }
  return best;
}
