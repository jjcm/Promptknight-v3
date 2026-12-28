/** Present the same Unreal takes at full frame rate, with a common action clock.
 * Usage from root: node Tools/Art/expressions.cjs Saved/QA/peal01.mp4
 * Tracks are Kiko (local and comparison), Skyflare, then Blade Hare.
 */
const fs=require('node:fs'), path=require('node:path')
const {execFileSync:run}=require('node:child_process')
const {Resvg}=require('../../.venv/illustration/node_modules/@resvg/resvg-js')
const dir='Proof/Play/Expressions', work='Saved/QA/Expressions'
for(const p of [dir,work])fs.mkdirSync(p,{recursive:true})
const fontFiles=['ArchivoBlack-Regular.ttf','BarlowCondensed-ExtraBold.ttf','Reef-Bold.ttf'].map(s=>'Content/Type/'+s)
function inspect(file,n,w,h){
 const proc=run('ffprobe',['-v','error','-select_streams','v:0','-of','json','-show_streams',file])
 const a=JSON.parse(proc).streams[0]
 if(+a.nb_frames!==n||a.r_frame_rate!=='60/1'||a.width!==w||a.height!==h)throw Error('Wrong take length or gate in '+file)
}
const source=process.argv[2]
const mode=process.argv[3]||'faces'
const detail=mode==='detail',curls=mode==='curls',hands=mode==='hands'||curls||detail
const turns=mode==='turns',paired=turns?process.argv[4]:null
const repair=mode==='repair'||mode==='sailor'||mode==='lifeguard'
if(!hands&&!repair&&!turns&&mode!=='faces')throw Error('Unknown comparison')
const frames=turns?1200:(curls||detail)?960:hands?974:repair?649:420
inspect(source,turns?frames:repair||hands?frames*2:1680,1600,900)
if(turns)inspect(paired,frames,1600,900)
const swatches=['#dcff55','#ff967e','#68f5e5']
const a='Archivo Black',b='Barlow Condensed'
function type(str,x,y,size,color,font=a,space=0,anchor='start'){
 str=str.replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;')
 return '<text x="'+x+'" y="'+y+'" font-family="'+font+'" font-weight="'+(font===b?'800':'400')+'" font-size="'+size+'" letter-spacing="'+space+'" fill="'+color+'" text-anchor="'+anchor+'">'+str+'</text>'
}
function rect(x,y,w,h,fill){return '<rect x="'+x+'" y="'+y+'" width="'+w+'" height="'+h+'" fill="'+fill+'"/>'}
function panel(name,title,ids,labels,desc){
 const width=1920/ids.length
 let grey='#c2c9e9',paper='#fbfbff',midnight='#111331'
 let svg='<svg xmlns="http://www.w3.org/2000/svg" width="1920" height="1080">'
 svg+=rect(0,0,1920,90,midnight)+rect(0,990,1920,90,midnight)
 const word=fs.readFileSync('Tools/Art/Wordmark.svg','utf8').split('height="362">')[1].split('</svg>')[0]
 svg+='<g transform="translate(31 4) scale(.231)">'+word+'</g>'
 svg+=rect(216,24,2,44,'#4e5577')+type('MOTION LAB',250,59,38,paper,b,1.5)
 svg+=type(title,483,58,32,swatches[0],a,-.6)
 svg+=type('SABIN   /   UNREAL ENGINE    •    60 FPS',1880,56,26,grey,b,1.65,'end')
 let filters=[],sinks=[]
 if(!paired)filters.push('[0:v]split='+ids.length+ids.map((_,i)=>'[r'+i+']').join(''))
 ids.forEach((id,i)=>{
  const base=i*width
  svg+=rect(base+35,1017,7,36,swatches[i])
  svg+=type(labels[i],base+61,1047,37,paper,a,-.8)
  svg+=type(desc[i],base+width-32,1045,25,grey,b,1,'end')
  if(i)svg+=rect(base-2,90,4,900,midnight)
  const first=id*frames,stop=first+frames
  if(paired)filters.push('['+i+':v]setpts=PTS-STARTPTS,crop='+width+':900[panel'+i+']')
  else filters.push('[r'+i+']trim=start_frame='+first+':end_frame='+stop+',setpts=PTS-STARTPTS,crop='+width+':900[panel'+i+']')
  sinks.push('[panel'+i+']')
 })
 svg+='</svg>'
 let overlay=path.join(work,name+'.png')
 fs.writeFileSync(overlay,new Resvg(svg,{font:{fontFiles,loadSystemFonts:false}}).render().asPng())
 filters.push(sinks.join('')+'hstack=inputs='+ids.length+',pad=1920:1080:0:90[stage]')
 filters.push('[stage]['+(paired?2:1)+':v]overlay=0:0:format=auto,format=yuv420p[out]')
 let target=path.join(dir,name+'.mp4')
 function ffmpeg(...args){run('ffmpeg',['-loglevel','error','-nostdin','-y',...args],{stdio:'inherit'})}
 ffmpeg('-i',source,...(paired?['-i',paired]:[]),'-i',overlay,'-filter_complex',filters.join(';'),'-map','[out]','-an','-c:v','libx264','-preset','fast','-g','60','-crf','15','-movflags','+faststart',target)
 inspect(target,frames,1920,1080)
 ffmpeg('-ss',curls?'2.8':turns?'3.99':hands?'1.41':repair?'1.05':'4.01','-i',target,'-frames:v','1','-vf','scale=1440:-2','-q:v','2',target.replace('.mp4','.jpg'))
 console.log(target,frames,'frames verified')
}
if(turns){
 panel('Footwork','TURN IN PLACE',[0,1],['FIRST PASS','PIVOT STEPS'],['TRELLIS.2    /    38% SPEED','TRELLIS.2    /    38% SPEED'])
} else if(detail) {
 panel('Details','BALANCE AND FLEX',[0,1],['EARLIER FIT','REVISED FIT'],['ORIGINAL TAKES    /    SLOW MOTION','SAME TAKES    /    SLOW MOTION'])
} else if(curls) {
 panel('Curls','EIGHT ARMS IN MOTION',[0,1],['EARLIER FIT','REVISED FIT'],['TRELLIS.2    /    ORIGINAL TAKES','TRELLIS.2    /    SAME TAKES'])
} else if(hands) {
 panel('Contact','WRISTS & LANDINGS',[0,1],['EARLIER FIT','REVISED FIT'],['TRELLIS.2    /    ORIGINAL TAKES','TRELLIS.2    /    SAME TAKES'])
} else if(mode==='sailor') {
 panel('Sailor','SALT RACER   /   HAIR AND HANDS',[0,1],['FIRST FIT','FINISHED RIG'],['TRELLIS.2','TRELLIS.2    /    65 JOINTS'])
} else if(mode==='lifeguard') {
 panel('Lifeguard','CURL CRUSHER   /   EYE DETAIL',[0,1],['FIRST FIT','FINISHED RIG'],['TRELLIS.2','TRELLIS.2'])
} else if(repair) {
 panel('Recovery','SANDY SWIFT   /   SURFACE REPAIR',[0,1],['FIRST FIT','FINISHED RIG'],['TRELLIS.2   /   23 JOINTS','TRELLIS.2   /   31 JOINTS'])
} else {
panel('Take','VICTORY TAKES',[0,2,3],['KIKO','SKYFLARE','BLADE HARE'],['TRELLIS.2','TRELLIS.2','TRELLIS.2'])
panel('Kiko','ONE CHARACTER, TWO SCULPTS',[0,1],['TRELLIS.2','MESHY'],['KIKO  /  A','KIKO  /  B'])
}
