/** 16-second annotated edit from the 60 Hz in-engine finish test.
 * Run after combat_reel.py with the matching tag. Requires ffmpeg,
 * original audio under Saved/AudioSource and the mark.cjs dependencies.
 */
const fs=require('node:fs'), {execFileSync}=require('node:child_process')
const {Resvg}=require('../../.venv/illustration/node_modules/@resvg/resvg-js')
const proof='Proof/Combat', report=JSON.parse(fs.readFileSync(proof+'/Finishes.json'))
if(report.rate!==60 || report.resolution.join()!=='1920,1080')throw Error('Use the full HD 60 Hz test')
const root='Saved/Plates/'+report.source, dir=root+'/plates'
const log=fs.readFileSync(root+'/take.log','utf8')
const marks=Array.from(log.matchAll(/Night marker ([\d.]+) Finish_(\d)_(\d)_34/g),m=>m.slice(1).map(Number))
if(marks.length!==9 || marks.some(([t],i)=>Math.abs(t-marks[0][0]-1.8*i)>.002))throw Error('Unrecognized clip cadence')
const rules=fs.readFileSync('Source/PromptsNight/NightRules.cpp','utf8')
const weapons=Array.from(rules.matchAll(/\{TEXT\("(\w+)"\),TEXT\("(\w+)"\),0x/g),m=>m.slice(1))
const grades=Array.from(rules.match(/Names\[\]=\{([^}]+)\}/)[1].matchAll(/TEXT\("(\w+)"\)/g),m=>m[1])
const hues=rules.match(/Colors\[\]=\{([^}]+)\}/)[1].replaceAll('0x','#').split(',')
if(weapons.length!==5 || grades.length!==5 || hues.length!==5)throw Error('Check the current arsenal')
const fontFiles=['BarlowCondensed-ExtraBold.ttf','Reef-Bold.ttf'].map(f=>'Content/Type/'+f)
const knight=fs.readFileSync('Content/Ink/Brand.png').toString('base64')
fs.mkdirSync(dir,{recursive:true})
const plates=marks.map(([,kind,level],idx)=>{
  let stars=''
  for(let j=0;j<5;j++)stars+='<path transform="translate('+(438+j*36)+' 106)" d="M 0 -19 Q 2 -3 16 0 Q 2 2 0 19 Q -2 2 -16 0 Q -2 -3 0 -19 Z" fill="'+(j<=level?hues[level]:'#445174')+'"/>'
  const [name,group]=weapons[kind]
  const label=`<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="692" height="174">
    <path d="M37 29H658Q671 29 668 44L651 147Q649 164 632 164H24Q12 164 15 148L32 43Z" fill="#050b24" opacity=".68"/>
    <path d="M41 19H663Q675 19 672 34L655 137Q653 152 638 152H22Q8 152 11 137L28 34Q30 19 41 19" fill="#101839" opacity=".96"/>
    <path d="M638 19H665Q677 19 674 34L655 138Q653 152 639 152H613Z" fill="${hues[level]}"/>
    <path d="M612 19H625L600 152H588Z" fill="${hues[level]}" opacity=".25"/>
    <image xlink:href="data:image/png;base64,${knight}" width="151" height="151" x="16" y="0"/>
    <text font-family="Reef" font-weight="700" x="181" y="63" font-size="29" fill="#fcfeff">${name.toUpperCase()}   /   ${group.toUpperCase()}</text>
    <text font-family="Barlow Condensed" font-weight="800" x="178" y="122" font-size="53" fill="${hues[level]}">${grades[level].toUpperCase()}</text>${stars}</svg>`
  const image=new Resvg(label,{font:{fontFiles,loadSystemFonts:false}}).render().asPng()
  const file=dir+'/gear'+idx+'.png'
  fs.writeFileSync(file,image)
  return file
})
if(process.argv.includes('--labels')) process.exit(0)
// One three-beat phrase per finish at the game's 112.5 bpm. Take 96
// contiguous frames from each 108-frame hold, bypassing the swap frame.
const takeStart=(Math.round(60*marks[0][0])-68+6)/60
const args=['-hide_banner','-loglevel','error','-y','-ss',String(takeStart),'-t','16','-i',root+'/raw.mp4',
  '-loop','1','-framerate','60','-t','1.6','-i','Content/Ink/Cover.png']
for(const path of plates)args.push('-i',path)
for(const key of ['HouseLights','Pick','GoldRise','Swap'])args.push('-i','Saved/AudioSource/'+key+'.wav')
let fx=["[0:v]select='lt(mod(n,108),96)',setpts=N/60/TB,setsar=1,format=yuv420p[p0]"]
for(let i=0;i<9;i++)fx.push('[p'+i+']['+(i+2)+":v]overlay=x=42:y=860:enable='between(n,"+i*96+','+(i*96+95)+")'[p"+(i+1)+']')
fx.push('[p9]fade=t=in:d=0.09,fade=t=out:st=14.30:d=0.10[on]',
        '[1:v]setsar=1,format=yuv420p,fade=t=in:d=0.10,fade=t=out:st=1.40:d=0.20[out]',
        '[on][out]concat=n=2:v=1:a=0[v]',
        '[11:a]atrim=end=16,volume=0.76[score]',
        '[12:a]asplit=3[up1][up2][up3]',
        '[13:a]volume=0.32,adelay=6400:all=1[a4]',
        '[14:a]asplit=4[swap5][swap6][swap7][swap8]')
for(let i=1;i<9;i++)if(i!==4)fx.push('['+(i<4?'up':'swap')+i+']volume='+(i<4?.16:.23)+',adelay='+i*1600+':all=1[a'+i+']')
fx.push('[score][a1][a2][a3][a4][a5][a6][a7][a8]amix=inputs=9:duration=first:normalize=0,alimiter=limit=0.88:level=0:latency=1,afade=t=out:st=15.36:d=0.64[a]')
const file=root+'/Armory.mp4'
args.push('-filter_complex_threads','3','-filter_complex',fx.join(';'),'-map','[v]','-map','[a]',
 '-c:v','libx264','-threads','4','-preset','fast','-crf','16','-pix_fmt','yuv420p','-c:a','aac','-b:a','224k','-ar','48000',
 '-movflags','+faststart','-metadata','title=PromptKnight • Five weapon finishes',file)
const verify=process.argv.includes('--verify')
if(!verify) execFileSync('ffmpeg',args)
const published=proof+'/Armory.mp4'
const [video,sound]=JSON.parse(execFileSync('ffprobe',['-v','error','-show_streams','-of','json',verify?published:file])).streams
if(+video.nb_frames!==960||Math.abs(+sound.duration-16)>.04)throw Error('Unexpected take length')
if(!verify) fs.renameSync(file,published)
const markers={}
marks.forEach(([,kind,tier],i)=>{markers[weapons[kind][0]+'_'+grades[tier]]=Number((i*1.6).toFixed(1))})
markers.Cover=14.4
fs.writeFileSync(proof+'/Armory.json',JSON.stringify({source:report.source,engine:report.engine,
  rate:60,frames:960,duration:16,resolution:[video.width,video.height],music:'House Lights',
  cues:['Pick','GoldRise','Swap'],markers},null,2)+'\n')
console.log('Armory, 16 s, 960 frames with stereo mix')
