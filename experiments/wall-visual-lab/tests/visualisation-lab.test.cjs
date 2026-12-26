'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const M=require('../model.js');
function fixture(overrides={}){return{mode:'structure',bpmA:124,bpmB:128,posA:0,posB:0,phaseA:0,phaseB:0,xfade:0,cueA:8,cueB:-5,loopBars:4,showGrid:true,showCues:true,activity:1,horizon:24,...overrides};}
test('beat conversion uses each deck BPM independently',()=>{assert.equal(M.beatAt(60,120),120);assert.equal(M.beatAt(60,90),90);assert.notEqual(M.beatAt(12,124),M.beatAt(12,128));});
test('phrase index advances every sixteen beats',()=>{assert.equal(M.phraseIndex(0,120),0);assert.equal(M.phraseIndex(8,120),1);assert.equal(M.phraseIndex(32,120),4);});
test('grid phase offsets shift beat-derived activity and marker positions independently',()=>{
 const base=M.generateInstances(fixture()),shifted=M.generateInstances(fixture({phaseA:0.25}));
 const a0=base.filter(b=>b.meta[0]===0&&Math.abs(b.dims[2]-0.055)<1e-9),a1=shifted.filter(b=>b.meta[0]===0&&Math.abs(b.dims[2]-0.055)<1e-9);
 const b0=base.filter(b=>b.meta[0]===1&&Math.abs(b.dims[2]-0.055)<1e-9),b1=shifted.filter(b=>b.meta[0]===1&&Math.abs(b.dims[2]-0.055)<1e-9);
 assert.notDeepEqual(a0.map(b=>b.center[1]),a1.map(b=>b.center[1]));assert.deepEqual(b0.map(b=>b.center[1]),b1.map(b=>b.center[1]));
});
test('synthetic activity is deterministic and bounded',()=>{
 const first=M.activityAt(13.25,127,1.3);assert.equal(first,M.activityAt(13.25,127,1.3));assert.ok(first>=0.08&&first<=1);
 for(let i=-100;i<=100;i++){const value=M.activityAt(i*0.37,70+(i+100)%111,4.7);assert.ok(value>=0.08&&value<=1,'activity out of range at sample '+i);}
});
test('both decks produce independent, identifiable spatial lanes',()=>{
 const blocks=M.generateInstances(fixture()),a=blocks.filter(b=>b.meta[0]===0),b=blocks.filter(b=>b.meta[0]===1);
 assert.ok(a.length>40&&b.length>40);assert.ok(a.some(x=>x.center[0]<0));assert.ok(b.some(x=>x.center[0]>0));
});
test('independent playhead positions shift one deck without changing the other lane',()=>{
 const base=M.generateInstances(fixture()),shifted=M.generateInstances(fixture({posA:11.5}));
 const a0=base.find(b=>b.meta[0]===0&&b.center[1]<-10),a1=shifted.find(b=>b.meta[0]===0&&b.center[1]<-10);
 const b0=base.find(b=>b.meta[0]===1&&b.center[1]<-10),b1=shifted.find(b=>b.meta[0]===1&&b.center[1]<-10);
 assert.notDeepEqual(a0.color,a1.color);assert.deepEqual(b0.color,b1.color);
});
test('crossfader changes emphasis but never removes either deck',()=>{
 const left=M.generateInstances(fixture({xfade:-1})),right=M.generateInstances(fixture({xfade:1}));
 for(const deck of [0,1]){assert.ok(left.some(b=>b.meta[0]===deck));assert.ok(right.some(b=>b.meta[0]===deck));}
 const alpha=blocks=>blocks.filter(b=>b.meta[0]===0&&b.center[1]<-10&&b.dims[2]>0.1).map(b=>b.color[3]);
 assert.ok(Math.max(...alpha(left))>Math.max(...alpha(right)));
});
test('cue and loop overlays are removed when cue visibility is disabled',()=>{
 assert.ok(M.generateInstances(fixture()).length>M.generateInstances(fixture({showCues:false})).length);
});
test('bar and phrase markers are removed when grid visibility is disabled',()=>{
 assert.ok(M.generateInstances(fixture()).length>M.generateInstances(fixture({showGrid:false})).length);
});
test('renderer interpretations use the same data contract but distinct geometry',()=>{
 const structure=M.generateInstances(fixture({mode:'structure'})),density=M.generateInstances(fixture({mode:'density'})),field=M.generateInstances(fixture({mode:'field'}));
 assert.equal(structure.length,density.length);assert.equal(structure.length,field.length);
 assert.notEqual(structure[0].dims[0],density[0].dims[0]);assert.notEqual(structure[0].center[0],field[0].center[0]);
});
test('instance packing matches WGSL four-vec4 storage layout',()=>{
 const blocks=M.generateInstances(fixture({horizon:8})),packed=M.packInstances(blocks);
 assert.ok(packed instanceof Float32Array);assert.equal(packed.length,blocks.length*16);
 assert.ok(Math.abs(packed[0]-blocks[0].center[0])<1e-6);assert.ok(Math.abs(packed[8]-blocks[0].color[0])<1e-6);assert.equal(packed[12],blocks[0].meta[0]);
});
test('instance count remains bounded across supported horizons',()=>{
 for(const horizon of [8,16,24,32]){const count=M.generateInstances(fixture({horizon})).length;assert.ok(count>20&&count<600,'unexpected '+count+' instances at '+horizon+'s');}
});