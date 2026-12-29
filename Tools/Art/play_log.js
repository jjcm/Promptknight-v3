// Only retain version, timings and simultaneous activity. Never use a log
// line as markup. A rotated file can begin after the session header.
function readPacing(raw){
 const sessions=[],running=new Map(),activity=[]
 const prefix=/^(20\d\d-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z) \+(\d{1,10}\.\d{2})s pid=(\d{1,10}) (.*)$/
 const header=/^=== PromptKnight (\d{1,4}\.\d{1,4}\.\d{1,4}) (Mac|Windows|Linux|Win64) (Development|Shipping) image=0x[0-9a-fA-F]+ ===$/
 const pacing=/^pacing (countdown|drop|battle) n=(\d+) from=(\d+\.\d+) to=(\d+\.\d+) ms=(\d+\.\d+) p95=(>250|\d+\.\d+) p99=(>250|\d+\.\d+) peak=(\d+\.\d+) at=(\d+\.\d+) over25=(\d+) over50=(\d+) over100=(\d+)$/
 for(const line of raw.split(/\r?\n/)){
  if(line.length>512 || !line.startsWith('20'))continue
  const m=prefix.exec(line)
  if(!m)continue
  const [,stamp,age,id,body]=m, t=Date.parse(stamp), boot=t-Number(age)*1000
  if(!Number.isFinite(t) || id==='0')continue
  const h=header.exec(body),p=pacing.exec(body)
  if(!h && !p && !/^(?:phase=(?:lobby|room|countdown|drop|battle|results)\b|=== clean exit ===$|relay (?:connected|ready|closed)\b)/.test(body))continue
  let s=running.get(id)
  if(h || !s || Math.abs(s.start-boot)>1000){
   s={start:boot,label:h?h[2]+' '+h[1]:'Partial session',rows:[]}
   sessions.push(s)
   running.set(id,s)
  }
  activity.push({time:t,id})
  if(!p)continue
  const [n,a,b,total,p95,p99,peak,at,slow,late,stall]=p.slice(2).map(v=>v==='>250'?Infinity:Number(v))
  if(!(n>=1 && n<=1e7 && a<b && b<1e9 && b<=Number(age)+.02 && a<=at && at<=b &&
       total>=peak && total<=(b-a)*1000+.2+.00051*n && peak>0 && p95<=p99 &&
       (p99<=250 || (p99===Infinity && peak>250)) && stall<=late && late<=slow && slow<=n &&
       (s.rows.length===0 || s.rows.at(-1).b<=a)))continue
  s.rows.push({id,phase:p[1],n,a,b,total,p95,p99,peak,at,slow,late,stall,utc:boot+at*1000})
 }
 // Require a positive timestamp inside a window. Never infer overlap
 // from a missing clean-exit line, PID count or a prior crash.
 activity.sort((a,b)=>a.time-b.time)
 for(const s of sessions)for(const r of s.rows){
  let lo=0,hi=activity.length
  while(lo<hi){
   const i=(lo+hi)>>1
   if(activity[i].time<s.start+r.a*1000)lo=i+1
   else hi=i
  }
  r.overlap=false
  for(let i=lo;i<activity.length && activity[i].time<=s.start+r.b*1000;i++){
   if(activity[i].id!==r.id){r.overlap=true;break}
  }
 }
 return sessions.filter(s=>s.rows.length).reverse()
}
let localSessions=[],activeLog=0,revision=0
const timeUTC=t=>new Date(t).toISOString().slice(11,19)
const logLabel=s=>new Date(s.start).toISOString().slice(5,19).replace('T',' ')+' UTC · '+s.label
const chooseLog=$('chooseLog'),logbox=$('logbox')
$('loadLog').onclick=()=>chooseLog.click()
$('clearLog').onclick=()=>{useLog(null);$('loadLog').focus()}
chooseLog.onchange=()=>{if(chooseLog.files[0])useLog(chooseLog.files[0]);chooseLog.value=''}
for(const type of ['dragover','drop','dragleave'])logbox.addEventListener(type,e=>{
 e.preventDefault()
 logbox.classList.toggle('drop',type==='dragover')
 if(type==='drop')useLog(e.dataTransfer.files.length===1?e.dataTransfer.files[0]:undefined)
})
async function useLog(file){
 const ticket=++revision
 localSessions=[]
 activeLog=0
 const announce=$('logmessage')
 announce.textContent=''
 if(file!==null){
  if(!file || file.size>4*1024*1024)announce.textContent='Choose one game log up to 4 MB.'
  else try{
   const result=readPacing(await file.text())
   if(ticket!==revision)return
   localSessions=result
   if(!result.length)announce.textContent='No complete frame summaries found. Choose a log from a game played on version 0.7.9 or later.'
  }catch{
   if(ticket!==revision)return
   announce.textContent='Couldn’t read this file. Please try a different game log.'
  }
 }
 if(mode===6)render()
}
function myLog(){
 const s=localSessions[activeLog]
 $('heading').textContent='Your playtest'
 $('lead').textContent='Use Settings → Show logs in the game, then open PromptKnight-Crash.log here. The report reads the file locally. Nothing is uploaded.'
 $('clearLog').hidden=!s
 $('field').hidden=$('stats').hidden=!s
 $('loadLog').textContent=s?'Choose another log':'Choose game log'
 if(!s){
  for(const id of ['key','units','chart','cursor','stats','readout'])$(id).replaceChildren()
  $('seek').removeAttribute('aria-valuetext')
  notes(['What gets measured','Version 0.7.9 records how long frames take while boarding, gliding and playing. Each point covers up to about 15 seconds. Lobby time is excluded.'],['Checking for a second copy','Use the file from one computer. The reader checks whether another game process wrote to it during the same period.'])
  return
 }
 selector('session','Play session',localSessions.map(logLabel),activeLog,i=>activeLog=i)
 const rows=s.rows,field=rows.map(r=>r.peak),top=Math.max(...field),selected=field.indexOf(top)
 const sum=k=>rows.reduce((a,r)=>a+r[k],0),overlap=rows.filter(r=>r.overlap).length
 const cases=rows[selected],desc=x=>Number.isFinite(x)?fmt(x,2):'over 250'
 const short=x=>x>=1000?[fmt(x/1000,x>=1e4?0:2),'s']:[fmt(x,1),'ms']
 stats(['Average',fmt(1000*sum('n')/sum('total')),'FPS',num(sum('n'))+' frames','after'],
       ['Worst frame',...short(top),timeUTC(cases.utc)+' UTC','before'],
       ['Over 50 ms',num(sum('late')),'',num(sum('stall'))+' over 100 ms'],
       ['Overlap',overlap+' / '+rows.length,'','Periods with activity'])
 $('units').textContent='ms · each point is one period'
 $('key').innerHTML=key('Peak',0)+key('95th percentile',2)+(overlap?key('Other copy active',3,'dot'):'')
 const periods=rows.map(r=>r.phase==='countdown'?'Boarding':r.phase==='drop'?'Glide':'Battle')
 const overlapText=overlap?('Another process wrote to this log in '+overlap+' of '+rows.length+' periods. '+(cases.overlap?'That includes the worst period. ':'')+'Timing alone cannot establish a cause.'):'No other game process wrote to this log during the measured periods. A silent or separately logged instance can still be running.'
 notes(['Other copies',overlapText],['Reading the graph','Select a point to see when its worst frame ended. A pause, window switch or FPS cap can affect the timing. Percentiles round up to the next 0.25 ms. The graph stops at 250 ms.'])
 const tracks=[{c:0,v:field.map(v=>Math.min(v,250))},{c:2,v:rows.map(r=>Math.min(r.p95,250))}]
 plot({n:rows.length,peak:Math.min(250,Math.max(...tracks[0].v,...tracks[1].v)),start:selected,x:i=>clock(rows[i].a),tracks,
  title:'Worst frame and 95th percentile per period in milliseconds',dots:rows.map(r=>r.overlap),
  show:i=>{const r=rows[i]
   return [periods[i]+' · '+clock(r.a)+' – '+clock(r.b),timeUTC(r.utc)+' UTC',
    'Peak '+fmt(r.peak,2)+' ms','p95 '+desc(r.p95)+' ms','p99 '+desc(r.p99)+' ms',
    r.slow+' over 25 ms',r.late+' over 50 ms',r.stall+' over 100 ms',r.overlap?'Second copy active':'']}})
}
