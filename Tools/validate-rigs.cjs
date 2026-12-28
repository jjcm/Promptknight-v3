/* Offline glTF verification. Install gltf-validator in .venv/validator. */
const fs = require('node:fs');
const path = require('node:path');
const validator = require('../.venv/validator/node_modules/gltf-validator');
async function validate(file) {
  const bytes=fs.readFileSync(file);
  const gltf=JSON.parse(bytes.toString('utf8',20,20+bytes.readUInt32LE(12)));
  const report=await validator.validateBytes(new Uint8Array(bytes),{uri:path.basename(file),maxIssues:150});
  const issues=report.issues, seen=new Set();
  console.log(path.basename(file),gltf.skins[0].joints.length,'joints',gltf.animations?.length,
    'clips',issues.numErrors,'errors',issues.numWarnings,'warnings',issues.numInfos,'infos');
  for(const m of issues.messages) {
    if(seen.has(m.code))continue;
    seen.add(m.code);
    console.log(m.code,m.message?.slice(0,196),m.pointer);
  }
  if(issues.numErrors || issues.numWarnings)process.exitCode=1;
  if(process.env.NIGHT_RIG_REPORT) {
    const name=path.basename(file,'.glb');
    fs.mkdirSync(process.env.NIGHT_RIG_REPORT,{recursive:true});
    fs.writeFileSync(path.join(process.env.NIGHT_RIG_REPORT,name+'.json'),JSON.stringify(report,null,2)+'\n');
  }
}
(async()=>{for(const file of process.argv.slice(2))await validate(file)})();
