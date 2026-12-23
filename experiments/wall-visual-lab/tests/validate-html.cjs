'use strict';
const fs=require('node:fs');
const path=require('node:path');
const html=fs.readFileSync(path.join(__dirname,'..','index.html'),'utf8');
for(const asset of ['model.js','app.js']){
 if(!html.includes('src="'+asset+'"'))throw new Error('index.html does not load '+asset);
 if(!fs.existsSync(path.join(__dirname,'..',asset)))throw new Error('missing local asset '+asset);
}
if(!html.includes('<canvas id="gpu"'))throw new Error('missing WebGPU canvas');
if(!html.includes('SYNTHETIC PERFORMANCE / NOT LIVE AUDIO'))throw new Error('synthetic-input disclosure missing');
if(!html.includes('WALL VIEW'))throw new Error('wall-view control missing');
console.log('HTML asset and disclosure checks: PASS');