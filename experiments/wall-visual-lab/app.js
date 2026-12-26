(() => {
'use strict';
const $=id=>document.getElementById(id),M=window.CHOOMWallModel,canvas=$('gpu');
const state={mode:'structure',bpmA:124,bpmB:128,phaseA:0,phaseB:0,playingA:true,playingB:true,posA:0,posB:0,xfade:0,cueA:8,cueB:-5,loopBars:4,showGrid:true,showCues:true,activity:1,horizon:24,camera:{azimuth:0.10,elevation:0.43,distance:17,targetX:0,targetY:0,targetZ:0},dragging:false,lastX:0,lastY:0,device:null,pipeline:null,bindGroup:null,uniformBuffer:null,instanceBuffer:null,instanceCapacity:2048,lastFrame:0,lastSnapshot:0,raf:0,lost:false,context:null,format:null,depthTexture:null};
const SHADER=[
'struct Uniforms { viewProj: mat4x4<f32>, params: vec4<f32> };',
'struct Block { center: vec4<f32>, dims: vec4<f32>, color: vec4<f32>, meta: vec4<f32> };',
'@group(0) @binding(0) var<uniform> uniforms: Uniforms;',
'@group(0) @binding(1) var<storage, read> blocks: array<Block>;',
'struct VertexOut { @builtin(position) position: vec4<f32>, @location(0) color: vec4<f32>, @location(1) shade: f32 };',
'const CUBE: array<vec3<f32>,36> = array<vec3<f32>,36>(',
'vec3<f32>(-0.5,-0.5,0.5),vec3<f32>(0.5,-0.5,0.5),vec3<f32>(0.5,0.5,0.5),vec3<f32>(-0.5,-0.5,0.5),vec3<f32>(0.5,0.5,0.5),vec3<f32>(-0.5,0.5,0.5),',
'vec3<f32>(0.5,-0.5,-0.5),vec3<f32>(-0.5,-0.5,-0.5),vec3<f32>(-0.5,0.5,-0.5),vec3<f32>(0.5,-0.5,-0.5),vec3<f32>(-0.5,0.5,-0.5),vec3<f32>(0.5,0.5,-0.5),',
'vec3<f32>(-0.5,0.5,0.5),vec3<f32>(0.5,0.5,0.5),vec3<f32>(0.5,0.5,-0.5),vec3<f32>(-0.5,0.5,0.5),vec3<f32>(0.5,0.5,-0.5),vec3<f32>(-0.5,0.5,-0.5),',
'vec3<f32>(-0.5,-0.5,-0.5),vec3<f32>(0.5,-0.5,-0.5),vec3<f32>(0.5,-0.5,0.5),vec3<f32>(-0.5,-0.5,-0.5),vec3<f32>(0.5,-0.5,0.5),vec3<f32>(-0.5,-0.5,0.5),',
'vec3<f32>(0.5,-0.5,0.5),vec3<f32>(0.5,-0.5,-0.5),vec3<f32>(0.5,0.5,-0.5),vec3<f32>(0.5,-0.5,0.5),vec3<f32>(0.5,0.5,-0.5),vec3<f32>(0.5,0.5,0.5),',
'vec3<f32>(-0.5,-0.5,-0.5),vec3<f32>(-0.5,-0.5,0.5),vec3<f32>(-0.5,0.5,0.5),vec3<f32>(-0.5,-0.5,-0.5),vec3<f32>(-0.5,0.5,0.5),vec3<f32>(-0.5,0.5,-0.5));',
'const FACE_SHADE:array<f32,6>=array<f32,6>(1.0,0.54,0.76,0.38,0.68,0.60);',
'@vertex fn vs(@builtin(vertex_index) vertexIndex:u32,@builtin(instance_index) instanceIndex:u32)->VertexOut{',
'let b=blocks[instanceIndex];let local=CUBE[vertexIndex];let world=b.center.xyz+local*b.dims.xyz;',
'var out:VertexOut;out.position=uniforms.viewProj*vec4<f32>(world,1.0);out.color=b.color;out.shade=FACE_SHADE[vertexIndex/6u];return out;}',
'@fragment fn fs(input:VertexOut)->@location(0) vec4<f32>{let c=input.color.rgb*input.shade;return vec4<f32>(c,input.color.a);}'
].join('\n');
function normalize(v){const l=Math.hypot(v[0],v[1],v[2])||1;return[v[0]/l,v[1]/l,v[2]/l];}
function cross(a,b){return[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];}
function perspective(fovy,aspect,near,far){const f=1/Math.tan(fovy/2),nf=1/(near-far);return new Float32Array([f/aspect,0,0,0,0,f,0,0,0,0,(far+near)*nf,-1,0,0,2*far*near*nf,0]);}
function lookAt(eye,center,up){const z=normalize([eye[0]-center[0],eye[1]-center[1],eye[2]-center[2]]),x=normalize(cross(up,z)),y=cross(z,x);return new Float32Array([x[0],y[0],z[0],0,x[1],y[1],z[1],0,x[2],y[2],z[2],0,-(x[0]*eye[0]+x[1]*eye[1]+x[2]*eye[2]),-(y[0]*eye[0]+y[1]*eye[1]+y[2]*eye[2]),-(z[0]*eye[0]+z[1]*eye[1]+z[2]*eye[2]),1]);}
function multiply(a,b){const o=new Float32Array(16);for(let c=0;c<4;c++)for(let r=0;r<4;r++)o[c*4+r]=a[r]*b[c*4]+a[4+r]*b[c*4+1]+a[8+r]*b[c*4+2]+a[12+r]*b[c*4+3];return o;}
function cameraMatrix(){const c=state.camera,ce=Math.cos(c.elevation),eye=[c.targetX+Math.sin(c.azimuth)*ce*c.distance,c.targetY-Math.cos(c.azimuth)*ce*c.distance,c.targetZ+Math.sin(c.elevation)*c.distance];return multiply(perspective(0.78,canvas.width/Math.max(1,canvas.height),0.1,180),lookAt(eye,[c.targetX,c.targetY,c.targetZ],[0,0,1]));}
function formatTime(s){const sign=s<0?'−':'',v=Math.abs(s),m=Math.floor(v/60),sec=(v%60).toFixed(1).padStart(4,'0');return sign+String(m).padStart(2,'0')+':'+sec;}
function updateReadouts(){
 $('bpmAOut').textContent=state.bpmA.toFixed(1)+' BPM';$('bpmBOut').textContent=state.bpmB.toFixed(1)+' BPM';$('phaseAOut').textContent=state.phaseA.toFixed(2)+' beats';$('phaseBOut').textContent=state.phaseB.toFixed(2)+' beats';
 $('xfadeOut').textContent=Math.abs(state.xfade)<0.03?'CENTRE':state.xfade<0?'A '+Math.round(-state.xfade*100)+'%':'B '+Math.round(state.xfade*100)+'%';
 $('cueAOut').textContent=(state.cueA<0?'−':'+')+Math.abs(state.cueA).toFixed(1)+' s';$('cueBOut').textContent=(state.cueB<0?'−':'+')+Math.abs(state.cueB).toFixed(1)+' s';$('loopBarsOut').textContent=state.loopBars+' bars';$('activityOut').textContent=state.activity.toFixed(2)+'×';$('horizonOut').textContent=state.horizon+' seconds';$('positionReadout').textContent='A '+formatTime(state.posA)+'   B '+formatTime(state.posB);
}
function toast(msg){const t=$('toast');t.textContent=msg;t.classList.add('show');clearTimeout(toast.timer);toast.timer=setTimeout(()=>t.classList.remove('show'),1800);}
function setMode(mode){state.mode=mode;document.querySelectorAll('#modes button').forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.mode===mode)));}
function syncButtons(){$('playA').textContent=state.playingA?'PAUSE':'PLAY';$('playB').textContent=state.playingB?'PAUSE':'PLAY';$('playA').classList.toggle('active',state.playingA);$('playB').classList.toggle('active',state.playingB);}
function resize(){const dpr=Math.min(window.devicePixelRatio||1,2),w=Math.max(1,Math.floor(canvas.clientWidth*dpr)),h=Math.max(1,Math.floor(canvas.clientHeight*dpr));if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h;if(state.device)state.context.configure({device:state.device,format:state.format,alphaMode:'premultiplied'});}}
async function initGPU(){
 if(!navigator.gpu){showHint('WebGPU is not available','This browser does not expose navigator.gpu. Use a current Chrome or Edge build with a compatible adapter and hardware acceleration enabled.');return false;}
 try{
  const adapter=await navigator.gpu.requestAdapter({powerPreference:'high-performance'});if(!adapter){showHint('No compatible GPU adapter','The browser exposes WebGPU, but no compatible graphics adapter was returned. Check browser hardware acceleration and GPU driver support.');return false;}
  const device=await adapter.requestDevice({label:'CHOOM Wall Field Lab'});state.device=device;state.adapter=adapter;state.format=navigator.gpu.getPreferredCanvasFormat();state.context=canvas.getContext('webgpu');state.context.configure({device,format:state.format,alphaMode:'premultiplied'});
  state.uniformBuffer=device.createBuffer({size:80,usage:GPUBufferUsage.UNIFORM|GPUBufferUsage.COPY_DST});state.instanceBuffer=device.createBuffer({size:state.instanceCapacity*64,usage:GPUBufferUsage.STORAGE|GPUBufferUsage.COPY_DST});
  const module=device.createShaderModule({label:'Wall Field WGSL',code:SHADER}),info=await module.getCompilationInfo(),errors=info.messages.filter(m=>m.type==='error');if(errors.length)throw new Error(errors.map(e=>e.message).join('\n'));
  state.pipeline=device.createRenderPipeline({label:'Instanced block field',layout:'auto',vertex:{module,entryPoint:'vs'},fragment:{module,entryPoint:'fs',targets:[{format:state.format,blend:{color:{srcFactor:'src-alpha',dstFactor:'one-minus-src-alpha',operation:'add'},alpha:{srcFactor:'one',dstFactor:'one-minus-src-alpha',operation:'add'}}}]},primitive:{topology:'triangle-list',cullMode:'back'},depthStencil:{format:'depth24plus',depthWriteEnabled:true,depthCompare:'less'}});
  state.bindGroup=device.createBindGroup({layout:state.pipeline.getBindGroupLayout(0),entries:[{binding:0,resource:{buffer:state.uniformBuffer}},{binding:1,resource:{buffer:state.instanceBuffer}}]});
  device.lost.then(info=>{state.lost=true;$('gpuStatus').textContent='GPU DEVICE LOST';$('gpuDot').style.background='#d58b69';toast('GPU device lost: '+(info.message||info.reason));});
  device.addEventListener('uncapturederror',e=>{console.error('WebGPU error',e.error);toast('GPU validation error — see browser console');});
  $('gpuStatus').textContent='WEBGPU / WGSL ACTIVE';$('gpuDot').style.background='#9bc6a2';resize();return true;
 }catch(err){console.error(err);showHint('WebGPU initialisation failed',String(err.message||err));return false;}
}
function showHint(title,text){$('hintTitle').textContent=title;$('hintText').textContent=text;$('hint').style.display='block';$('gpuStatus').textContent='GPU UNAVAILABLE';$('gpuDot').style.background='#d58b69';}
function render(now){
 if(!state.device||state.lost)return;const dt=state.lastFrame?Math.min((now-state.lastFrame)/1000,0.08):0;state.lastFrame=now;
 if(state.playingA)state.posA+=dt;if(state.playingB)state.posB+=dt;resize();
 const instances=M.generateInstances(state),data=M.packInstances(instances);
 if(data.byteLength>state.instanceBuffer.size){let size=state.instanceBuffer.size;while(size<data.byteLength)size*=2;state.instanceBuffer.destroy();state.instanceBuffer=state.device.createBuffer({size,usage:GPUBufferUsage.STORAGE|GPUBufferUsage.COPY_DST});state.bindGroup=state.device.createBindGroup({layout:state.pipeline.getBindGroupLayout(0),entries:[{binding:0,resource:{buffer:state.uniformBuffer}},{binding:1,resource:{buffer:state.instanceBuffer}}]});}
 state.device.queue.writeBuffer(state.instanceBuffer,0,data);const matrix=cameraMatrix(),uniform=new Float32Array(20);uniform.set(matrix,0);uniform.set([now/1000,state.xfade,state.mode==='structure'?0:state.mode==='density'?1:2,0],16);state.device.queue.writeBuffer(state.uniformBuffer,0,uniform);
 if(!state.depthTexture||state.depthTexture.width!==canvas.width||state.depthTexture.height!==canvas.height){if(state.depthTexture)state.depthTexture.destroy();state.depthTexture=state.device.createTexture({size:[canvas.width,canvas.height,1],format:'depth24plus',usage:GPUTextureUsage.RENDER_ATTACHMENT});}
 const encoder=state.device.createCommandEncoder(),pass=encoder.beginRenderPass({colorAttachments:[{view:state.context.getCurrentTexture().createView(),clearValue:{r:0.018,g:0.027,b:0.038,a:1},loadOp:'clear',storeOp:'store'}],depthStencilAttachment:{view:state.depthTexture.createView(),depthClearValue:1,depthLoadOp:'clear',depthStoreOp:'store'}});
 pass.setPipeline(state.pipeline);pass.setBindGroup(0,state.bindGroup);pass.draw(36,instances.length,0,0);pass.end();state.device.queue.submit([encoder.finish()]);
 if(now-state.lastSnapshot>150){updateReadouts();state.lastSnapshot=now;}state.raf=requestAnimationFrame(render);
}
function resetCamera(){state.camera={azimuth:0.10,elevation:0.43,distance:17,targetX:0,targetY:0,targetZ:0};}
function toggleClean(){document.body.classList.toggle('clean');$('togglePanel').textContent=document.body.classList.contains('clean')?'SHOW CONTROLS [H]':'HIDE CONTROLS [H]';}
async function fullscreen(){try{if(!document.fullscreenElement)await document.documentElement.requestFullscreen();else await document.exitFullscreen();}catch(e){toast('Fullscreen request was blocked by the browser');}}
function bind(){
 $('modes').addEventListener('click',e=>{const b=e.target.closest('button[data-mode]');if(b)setMode(b.dataset.mode);});
 $('playA').onclick=()=>{state.playingA=!state.playingA;syncButtons();};$('playB').onclick=()=>{state.playingB=!state.playingB;syncButtons();};
 $('resetA').onclick=()=>{state.posA=0;toast('Deck A transport reset');};$('resetB').onclick=()=>{state.posB=0;toast('Deck B transport reset');};
 const range=(id,key)=>$(id).addEventListener('input',e=>{state[key]=Number(e.target.value);updateReadouts();});
 ['bpmA','bpmB','phaseA','phaseB','xfade','cueA','cueB','loopBars','activity','horizon'].forEach(id=>range(id,id));
 $('showGrid').onchange=e=>state.showGrid=e.target.checked;$('showCues').onchange=e=>state.showCues=e.target.checked;
 $('cameraReset').onclick=()=>{resetCamera();toast('Camera reset');};$('wallMode').onclick=()=>{document.body.classList.add('clean');$('togglePanel').textContent='SHOW CONTROLS [H]';fullscreen();};$('togglePanel').onclick=toggleClean;$('fullScreen').onclick=fullscreen;$('hintClose').onclick=()=>$('hint').style.display='none';
 canvas.addEventListener('pointerdown',e=>{state.dragging=true;state.lastX=e.clientX;state.lastY=e.clientY;canvas.setPointerCapture(e.pointerId);});
 canvas.addEventListener('pointermove',e=>{if(!state.dragging)return;const dx=e.clientX-state.lastX,dy=e.clientY-state.lastY;state.lastX=e.clientX;state.lastY=e.clientY;if(e.buttons===2||e.shiftKey){state.camera.targetX-=dx*0.012;state.camera.targetZ+=dy*0.012;}else{state.camera.azimuth-=dx*0.006;state.camera.elevation=M.clamp(state.camera.elevation+dy*0.005,0.08,1.25);}});
 canvas.addEventListener('pointerup',()=>state.dragging=false);canvas.addEventListener('pointercancel',()=>state.dragging=false);canvas.addEventListener('contextmenu',e=>e.preventDefault());canvas.addEventListener('wheel',e=>{e.preventDefault();state.camera.distance=M.clamp(state.camera.distance+e.deltaY*0.012,7,38);},{passive:false});
 window.addEventListener('resize',resize);document.addEventListener('fullscreenchange',resize);
 window.addEventListener('keydown',e=>{if(['INPUT','BUTTON'].includes(document.activeElement.tagName))return;if(e.code==='KeyH')toggleClean();if(e.code==='KeyF')fullscreen();if(e.code==='KeyR')resetCamera();if(e.code==='Space'){e.preventDefault();state.playingA=!state.playingA;state.playingB=!state.playingB;syncButtons();}});
}
function runSelfTests(){
 const checks=[],check=(ok,name,detail)=>checks.push({ok,name,detail});
 check(Math.abs(M.beatAt(60,120)-120)<1e-9,'Beat conversion','60 seconds at 120 BPM = 120 beats');
 check(M.phraseIndex(32,120)===4,'Phrase index','32 seconds at 120 BPM = phrase index 4 for 16-beat phrases');
 const phaseBase=M.generateInstances(state),phaseShift=M.generateInstances({...state,phaseA:0.25});
 check(phaseBase.filter(b=>b.meta[0]===1&&Math.abs(b.dims[2]-0.055)<1e-9).map(b=>b.center[1]).join(',')===phaseShift.filter(b=>b.meta[0]===1&&Math.abs(b.dims[2]-0.055)<1e-9).map(b=>b.center[1]).join(','),'Independent grid phase','Changing Deck A phase leaves Deck B phrase markers unchanged');
 const a=M.activityAt(1.25,120,1.3);check(a>=0.08&&a<=1,'Activity bounded','Synthetic activity stays in the declared range');
 const sample=M.generateInstances(state);check(sample.length>100&&sample.length<1000,'Instance count bounded',sample.length+' instances generated for two decks');
 check(M.packInstances(sample).length===sample.length*16,'GPU buffer packing','Each instance packs four vec4 values');
 const originalBpmB=state.bpmB;state.bpmB=state.bpmA+10;const independent=M.generateInstances(state);state.bpmB=originalBpmB;check(independent.length===sample.length,'Independent deck data','Deck B can use a distinct BPM without changing instance capacity');
 check(M.generateInstances({...state,showCues:false}).length<sample.length,'Cue visibility toggle','Disabling cue/loop overlays removes their geometry');
 check(M.generateInstances({...state,showGrid:false}).length<sample.length,'Grid visibility toggle','Disabling grid removes beat and phrase markers');
 check(SHADER.includes('@vertex fn vs')&&SHADER.includes('@fragment fn fs'),'WGSL entry points','Vertex and fragment entry points are present');
 const report={passed:checks.filter(c=>c.ok).length,total:checks.length,checks};console.table(checks);console.info('CHOOM Wall Field Lab self-test',report);
 if(new URLSearchParams(location.search).has('selftest')){document.body.classList.remove('clean');$('panel').innerHTML='<div class="panel-head"><strong>Browser self-test</strong><span class="micro">'+report.passed+'/'+report.total+' PASS</span></div>'+checks.map(c=>'<div style="padding:8px 0;border-top:1px solid #29333d"><b style="color:'+(c.ok?'#9bc6a2':'#df8d78')+'">'+(c.ok?'PASS':'FAIL')+'</b> — '+c.name+'<div class="micro">'+c.detail+'</div></div>').join('');}
 return report;
}
async function start(){bind();syncButtons();updateReadouts();runSelfTests();if(await initGPU())state.raf=requestAnimationFrame(render);}
start();
})();