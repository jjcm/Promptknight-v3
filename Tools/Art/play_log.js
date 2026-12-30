let localSessions=[],activeLog=0,revision=0,localJoins=[],activeJoin=0,logTab=0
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
 localJoins=[]
 activeJoin=logTab=activeLog=0
 const announce=$('logmessage')
 announce.textContent=''
 if(file!==null){
  if(!file || file.size>4*1024*1024)announce.textContent='Choose one game log up to 4 MB.'
  else try{
   const text=await file.text()
   if(ticket!==revision)return
   const result=readPacing(text),attempts=readJoins(text)
   localSessions=result
   localJoins=attempts
   if(attempts.length && (!result.length || !attempts[0].launched || attempts[0].failed))logTab=1
   if(!result.length && !attempts.length)announce.textContent='No complete frame summaries or multiplayer joins found. Choose a PromptKnight game log.'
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
 const loaded=!!s||localJoins.length>0
 $('clearLog').hidden=!loaded
 $('field').hidden=$('stats').hidden=!s||!!logTab
 $('loadLog').textContent=loaded?'Choose another log':'Choose game log'
 $('joins').replaceChildren()
 if(s&&localJoins.length)selector('logtab','Log view',['Frame timing','Connections'],logTab,i=>logTab=i)
 if(logTab){showJoin();return}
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

function showJoin(){
 const j=localJoins[activeJoin],panel=$('joins')
 const role=x=>x.slot?'Guest '+x.slot:'Host'
 const reached=!!(j.rx||j.received),sent=!!(j.tx||j.sent)
 const waiting=j.ready&&j.closed&&!sent&&!reached
 const step=(title,good)=>[title,good?'ok':'pending']
 panel.hidden=false
 selector('join','Connection attempt',localJoins.map(x=>timeUTC(x.start)+' UTC · '+role(x)),activeJoin,i=>activeJoin=i)
 const node=(tag,label,kind='',parent=panel)=>{
  const n=document.createElement(tag)
  n.textContent=label
  n.className=kind
  parent.append(n)
  return n
 }
 node('div',logLabel(j)+' · '+role(j)+(j.trace?' · Trace '+j.trace:''),'join-meta')
 const title=j.failure||(j.launched?'Match started':waiting?'No gameplay packets':j.closed?'Connection closed':j.ready?'Relay accepted':j.dial?'Connecting to relay':'Waiting for player skins')
 node('h3',title,j.failed?'bad':j.launched?'ok':'warn')
 const hint=j.reason||(j.launched?'This player reached the match.':waiting?'The relay accepted the connection. Compare the other player’s log at the same time to see if they reached this step.':j.closed?'The log does not confirm a match start.':'The log ends before the next step was recorded.')
 node('p',hint,'join-hint')
 const path=node('div','','join-path')
 const steps=[step('Seats',j.reserved||j.dial),step('Relay',j.ready),step('Packets',reached&&sent),step('Island',j.launched)]
 if(j.failed&&!j.launched){const next=steps.find(x=>x[1]==='pending');if(next)next[1]='bad'}
 for(const [label,kind] of steps)node('span',label,kind,path)
 for(const e of j.events){
  const row=node('div','','join-stage')
  node('time','+'+(e.ms/1000).toFixed(2)+' s','',row)
  node('span',e.label,e.kind,row)
  if(e.value)node('small',e.value,'',row)
 }
 const times=[['DNS',j.dns],['TCP',j.tcp],['TLS',j.tls],['Upgrade',j.upgrade]].filter(x=>x[1]!==undefined)
 const measured=times.map(([k,v])=>k+' '+(v?v+' ms':'—')).join(' · ')
 notes(['Compare attempts','The times on the left start at the first recorded step. Use the UTC time and trace number to match players in the same room. Older builds only show the time.'],
       times.length?['Linux connection timing',measured+'. These are cumulative times. A dash means no measurable duration was recorded.']:['Reading the steps','A green line means the step was recorded. The packet step requires traffic in both directions. A missing step alone cannot explain a disconnect.'])
}
