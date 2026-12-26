(function(root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) module.exports = api;
  if (root) root.CHOOMWallModel = api;
})(typeof globalThis !== 'undefined' ? globalThis : this, function() {
  'use strict';
  const COLORS = Object.freeze({
    a: Object.freeze([0.30, 0.70, 0.84]), b: Object.freeze([0.88, 0.56, 0.29]),
    grid: Object.freeze([0.40, 0.49, 0.56]), cue: Object.freeze([0.82, 0.88, 0.91]),
    loop: Object.freeze([0.54, 0.73, 0.66])
  });
  function clamp(v,a,b){return Math.max(a,Math.min(b,v));}
  function beatAt(seconds,bpm){return seconds*bpm/60;}
  function phraseIndex(seconds,bpm){return Math.floor(beatAt(seconds,bpm)/16);}
  function activityAt(seconds,bpm,seed,phaseBeats=0){
    const beat=beatAt(seconds,bpm)+phaseBeats,phase=((beat%1)+1)%1;
    const pulse=Math.pow(Math.max(0,1-Math.min(phase,1-phase)*3.2),2);
    const bar=Math.floor(beat/4),phrase=Math.floor(beat/16);
    const slow=0.47+0.20*Math.sin(seconds*0.31+seed)+0.13*Math.sin(seconds*0.83+seed*2.1);
    const variation=0.78+0.22*Math.sin(bar*1.7+phrase*0.8+seed);
    return clamp(slow*variation+0.31*pulse,0.08,1);
  }
  function addBlock(out,x,y,z,sx,sy,sz,color,deck,alpha){
    out.push({center:[x,y,z],dims:[sx,sy,sz],color:[color[0],color[1],color[2],alpha],meta:[deck,0,0,0]});
  }
  function generateInstances(s){
    const out=[],step=0.5,half=s.horizon;
    const fadeA=s.xfade>0?1-s.xfade*0.72:1,fadeB=s.xfade<0?1+s.xfade*0.72:1;
    for(let deck=0;deck<2;deck++){
      const bpm=deck===0?s.bpmA:s.bpmB,pos=deck===0?s.posA:s.posB,cx=deck===0?-2.05:2.05;
      const base=deck===0?COLORS.a:COLORS.b,fade=deck===0?fadeA:fadeB,seed=deck===0?1.3:4.7;
      const phaseBeats=deck===0?(s.phaseA||0):(s.phaseB||0),count=Math.ceil(half*2/step);
      for(let i=0;i<=count;i++){
        const rel=-half+i*step,absolute=pos+rel,activity=activityAt(absolute,bpm,seed,phaseBeats)*s.activity;
        const beat=beatAt(absolute,bpm)+phaseBeats,phase=((beat%1)+1)%1;
        const low=clamp(activity*(0.72+0.18*Math.sin(absolute*0.19+seed)),0.06,1.8);
        const mid=clamp(activity*(0.62+0.25*Math.sin(absolute*0.47+seed*2)),0.06,1.8);
        const high=clamp(activity*(0.42+0.38*Math.sin(absolute*1.23+seed*3)),0.06,1.8);
        let width=1.18,depth=0.34,height=0.14+low*0.92,x=cx;
        if(s.mode==='density'){width=0.48+mid*0.66;depth=0.22+high*0.22;height=0.12+activity*0.55;}
        if(s.mode==='field'){width=0.46+high*0.45;depth=0.22;height=0.10+activity*1.2;x+=Math.sin(absolute*0.29+seed)*0.30;}
        const pulseBoost=0.72+0.28*Math.pow(Math.max(0,1-Math.min(phase,1-phase)*3),2);
        const alpha=clamp((0.42+activity*0.46)*fade,0.13,0.98);
        const color=[clamp(base[0]*(0.68+high*0.28),0,1),clamp(base[1]*(0.68+mid*0.28),0,1),clamp(base[2]*(0.68+low*0.24),0,1)];
        addBlock(out,x,rel*0.56,height*0.5,width,depth,height*pulseBoost,color,deck,alpha);
      }
      if(s.showGrid){
        const firstBarBeat=Math.ceil((beatAt(pos-half,bpm)+phaseBeats)/4)*4,lastBeat=beatAt(pos+half,bpm)+phaseBeats;
        for(let beatNo=firstBarBeat;beatNo<=lastBeat;beatNo+=4){
          const rel=(beatNo-phaseBeats)*60/bpm-pos,phrase=Math.round(beatNo)%16===0;
          addBlock(out,cx,rel*0.56,0.025,phrase?2.72:2.24,phrase?0.075:0.035,phrase?0.055:0.025,
            phrase?[0.74,0.83,0.88]:[0.30,0.39,0.46],deck,phrase?0.82:0.38);
        }
      }
      if(s.showCues){
        const cue=deck===0?s.cueA:s.cueB;
        addBlock(out,cx,cue*0.56,0.075,2.65,0.09,0.12,COLORS.cue,deck,0.95);
        const loopSeconds=s.loopBars*4*60/bpm,loopStart=cue,loopEnd=cue+loopSeconds;
        addBlock(out,cx,loopStart*0.56,0.045,2.34,0.055,0.07,COLORS.loop,deck,0.9);
        addBlock(out,cx,loopEnd*0.56,0.045,2.34,0.055,0.07,COLORS.loop,deck,0.9);
        addBlock(out,deck===0?-3.38:3.38,(loopStart+loopEnd)*0.28,0.06,0.055,Math.abs(loopEnd-loopStart)*0.28,0.08,COLORS.loop,deck,0.48);
      }
    }
    addBlock(out,0,0,-0.015,0.025,half*1.12*0.56,0.025,[0.31,0.39,0.46],0,0.42);
    addBlock(out,0,0,-0.045,8.0,0.025,0.018,[0.68,0.76,0.82],0,0.36);
    return out;
  }
  function packInstances(instances){
    const stride=16,data=new Float32Array(instances.length*stride);
    for(let i=0;i<instances.length;i++){
      const b=instances[i],o=i*stride;
      data.set([b.center[0],b.center[1],b.center[2],1],o);
      data.set([b.dims[0],b.dims[1],b.dims[2],0],o+4);
      data.set(b.color,o+8);data.set(b.meta,o+12);
    }
    return data;
  }
  return Object.freeze({COLORS,clamp,beatAt,phraseIndex,activityAt,generateInstances,packInstances});
});