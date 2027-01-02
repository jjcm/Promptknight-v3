'use strict'
const $ = (selector,root=document)=>root.querySelector(selector)
const html = value=>String(value??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))
const number = n=>Number(n).toLocaleString()
const date = (n,time=false)=>n?html(new Date(n*1000).toLocaleString([],time?{month:'short',day:'numeric',hour:'numeric',minute:'2-digit'}:{month:'short',day:'numeric',year:'numeric'})):'–'
const clock = t=>html(new Date(t*1000).toLocaleTimeString([], {hour:'numeric',minute:'2-digit'}))
function duration(seconds){
 const m=Math.ceil(Math.max(0,seconds)/60)
 return m>59?Math.floor(m/60)+'h '+(m%60?m%60+'m':''):m+' min'
}
function elapsed(s){
 s=Math.max(0,s)
 return Math.floor(s/60)+'m '+String(s%60).padStart(2,'0')+'s'
}
const workbook={
 players:{title:'Players',hint:'Find a player',filters:{'':'All players',online:'Online',match:'In a match',game:'Game open',website:'On the site',offline:'Offline'}},
 games:{title:'Active games'},
 skins:{title:'Skins',hint:'Search skin, creator or prompt',filters:{'':'All skins',generated:'Player creations',original:'Originals',trial:'Trials',kept:'Kept by creator',blended:'In the Blender',requests:'Every request',failed:'Failed',canceled:'Canceled',refunded:'Refunded',checkout:'Awaiting payment'}},
 failed:{title:'Failed skins',hint:'Search creator or prompt',filters:{'':'All failures',failed:'Failed',refunded:'Refunded'}},
 queue:{title:'Skin queue'},
 weapons:{title:'Weapon balance'}
}
const statusName={match:'In match',game:'Game open',website:'On site',offline:'Offline',drop:'Dropping',battle:'In battle',
 results:'Results',forming:'Forming',connecting:'Connecting',live:'Live',working:'Creating',queued:'Waiting',checkout:'Checkout',ready:'Ready',connected:'Connected',
 normal:'Normal',imperfect:'Imperfect',original:'Original',study:'Art study',trial:'Trial',blended:'Blender',kept:'Kept',canceled:'Canceled',failed:'Failed',refunded:'Refunded',joining:'Joining',reconnecting:'Reconnecting'}
const badge=s=>`<span class="state" data-state="${html(s)}">${html(statusName[s]||s)}</span>`
const picture=s=>s.image?`<img loading="lazy" alt="" src="${html(s.image)}">`:'<svg class="ico" aria-hidden="true"><use href="#skins"/></svg>'
const blank=(title,desc)=>`<div class="blank"><h3>${html(title)}</h3><p>${html(desc)}</p></div>`
const list=$('#rows'), box=$('#detail'), text=$('#q'), filter=$('#filter'), stamp=$('#sync'), tabs=[...document.querySelectorAll('[data-view]')]
let view='players',page=1,refreshing,lastData,relay,searchTimer,lastHTML='',exactCreator=false
function meters(s){
 const summaries={weapons:[guns.length,'Gun variants'],players:[s.players,number(s.online)+' online'],games:[s.games,number(s.connected)+' connected'],
  failed:[s.failed,'Failed or refunded'],skins:[s.ready+s.originals,number(s.ready)+' made · '+s.originals+' built-in'],queue:[s.queue,number(s.running||0)+' running · '+number(s.queue-(s.running||0))+' waiting']}
 for(const tab of tabs){
  const [n,label]=summaries[tab.dataset.view]
  $('strong',tab).textContent=number(n)
  $('small',tab).textContent=label
 }
}
function players(data){
 if(!data.rows.length)return blank('No matching players','Try a different name or status.')
 return `<div class="table-frame"><table><thead><tr><th>Player</th><th>Status</th><th>Joined</th><th>Last match</th><th>Matches</th><th>Wins</th><th>Elims</th><th>Skins made</th></tr></thead><tbody>${data.rows.map(p=>`<tr>
  <td><div class="user"><span class="initial i${[...p.name].reduce((v,c)=>v+c.charCodeAt(0),0)%6}">${html(p.name.slice(0,1).toUpperCase())}</span><strong>${html(p.name)}</strong></div></td><td>${badge(p.status)}</td>
  <td data-label="Joined">${date(p.created)}</td><td data-label="Last match">${p.last?date(p.last,true):'No matches'}</td>
  <td data-label="Matches">${number(p.matches)}</td><td data-label="Wins" class="wins">${number(p.wins)}</td><td data-label="Elims">${number(p.eliminations)}</td>
  <td data-label="Skins made">${p.skins?`<button class="user-skins" aria-label="See skins by ${html(p.name)}" data-creator="${html(p.name)}">${number(p.skins)} <svg class="ico" aria-hidden="true"><use href="#arrow"/></svg></button>`:'0'}</td>
 </tr>`).join('')}</tbody></table></div>`
}
function matches(data){
 if(!data.rows.length)return blank('No games in progress','Connected matches will appear here as players join.')
 return `<div class="games">${data.rows.map(g=>`<article class="match">
  <header><h3>${html(g.mode)}</h3>${badge(g.status)}<time>${elapsed(data.asOf-g.started)}</time></header>
  <p>${g.field?`<b>${number(g.alive)} / ${number(g.field)}</b> remaining · `:''}${g.connected} connected</p>
  <ul>${g.seats.map(p=>`<li><div class="art">${picture(p)}</div><div><strong>${html(p.name)}</strong><small>${html(p.title||g.mode)}${p.party?' · Party '+p.party:''}${p.host?' · Host':''}</small></div><span>${p.status!=='connected'?badge(p.status):p.observer?'Observer':p.team?'Squad '+p.team:''}</span></li>`).join('')}</ul>
 </article>`).join('')}</div>`
}
function failedSkins(data){
 const r=data.repairs
 if(!r)return skins(data)
 const {seen,eligible:n,local,handed,unresolved:failed}=r
 const {recovered=0,failed:unrecovered=0,pending=0,canceled=0}=r.retries||{}
 const finished=recovered+unrecovered
 const {normal=0,imperfect=0}=r.delivered||{}
 const later=[
  finished&&`<b>${recovered} of ${finished}</b> recovered`,
  pending&&`${pending} in progress`,
  canceled&&`${canceled} canceled`
 ].filter(Boolean).join(' · ')
 if(!n&&!later&&!imperfect)return skins(data)
 const meter=(label,count,total)=>{
  const ratio=total?(count/total).toLocaleString(undefined,{style:'percent',maximumFractionDigits:1}):'–'
  const empty=label==='Failed after Astra'?'No handoffs':'No data'
  return `<div><span>${label}</span><strong>${ratio}</strong><small>${total?count+' of '+total:empty}</small></div>`
 }
 return `<section class="repairStats" aria-label="Generation reliability">
  <header><strong>First attempts</strong><small>${n} of ${seen} recent requests tracked · ${local} fixed locally</small></header>
  ${meter('Sent to Astra',handed,n)}
  ${meter('Failed after Astra',failed,handed)}
  ${meter('Overall failures',failed,n)}
  ${later||normal+imperfect?`<footer>
   ${later?`<strong>Later retries</strong> <span>${later}</span>`:''}
   ${normal+imperfect?`<strong>Delivered</strong> <span><b>${normal}</b> normal · <b>${imperfect}</b> imperfect</span>`:''}
  </footer>`:''}
 </section>`+skins(data)
}
function skins(data){
 if(!data.rows.length)return blank('No matching skins','Try a different creator, description or filter.')
 return `<div class="catalog">${data.rows.map((s,i)=>`<button type="button" class="creation" data-item="${i}">
  <div class="art">${picture(s)}${badge(s.ownership||s.state)}${s.grade==='imperfect'?'<b class="gradeTag">Imperfect</b>':''}</div>
  <div class="caption"><h3>${html(s.title||s.description||'Image request')}</h3><span>${html(s.name)}</span></div>
 </button>`).join('')}</div>`
}
let activeSkin=0, studioRequest, studioTimer, playingTimer, studioKey=''
const phases=[['Queue','queue','setup'],['Sketch','concept'],['Model','mesh','rig'],['Film','samples','reader','video','camera','film'],['Motion','track','face'],['Polish','finish','review','export','ready']]
const reasons={
 frame_cut:'The character reached the edge of the sketch.',feet_fused:'The feet overlapped.',no_subject:'No complete silhouette was found.',
 split_subject:'The sketch separated into pieces.',stretch:'The mesh stretched too far.',endpoint:'Limb tips missed the skeleton.',
 head:'The head did not fit.',socket:'The weapon grip missed its socket.',head_clearance:'The hammer came too close to the head.',
 shaft_clearance:'The hammer crossed the body.',skin_clearance_cm:'The equipment clipped through the body.',
 joint_step_deg:'A joint jumped between frames.',joint_speed_deg_s:'A joint turned too quickly.',gun_face_cm:'The weapon crossed the face.',
 rear_grip_cm:'The trigger hand missed the grip.',front_grip_cm:'The supporting hand missed the fore-end.',
 palm_gap_cm:'The palm lifted off the weapon.',palm_depth_cm:'The palm sank into the weapon.',
 gun_accel_cm_per_60hz_step2:'The weapon jerked between frames.',gun_floor_cm:'The weapon crossed the ground.',
 fk_error_cm:'The joints drifted apart.',loop_join_deg:'The pose jumped when the action repeated.',
 stretched_edge_p99:'The surface stretched too far.',compressed_edge_p01:'The surface folded too tightly.',
 foot_step_cm:'A planted foot jumped.',foot_slide_cm:'A planted foot slid.',foot_gap_cm:'A foot floated above the ground.',
 gaze_offset_deg:'The eyes turned away from the target.',lowest_cm:'The body sank into the ground.',
 eye_coverage:'Too much of an eye was hidden.',slip:'The hand slipped on the hammer.',torso:'The tool crossed the torso.',
 travel:'The swing fell short.',loop:'The action did not loop smoothly.',wraps:'The tool turned too far.',
 shoulder:'The shoulder lost alignment.',step:'The motion jumped.',free_hand:'The free hand crossed the handle.',
 clearance:'The tool clipped the character.',pose:'The pose could not be fitted.',samples:'Too few usable frames.'
}
const stageNames={concept:'Sketch',mesh:'3D model',rig:'Skeleton fit',samples:'Pose samples',reader:'Motion tracking setup',video:'Reference videos',camera:'Reference videos',track:'Motion tracking',face:'Facial motion',finish:'Motion checks',review:'Motion checks',export:'Packaging',repair:'Automatic repair',ready:'Ready',queue:'Queue'}
const explain=x=>String(x).replaceAll('_',' ')
const artViewer=$('#inspectArt')
function studioInputs(s){
 const input=s.inputs
 if(!input)return s.description?`<p class="studioPrompt">${html(s.description)}</p>`:''
 const items=[['reference','Reference'],['earlier','Earlier sketch'],['sketch','Sketch']].filter(([key])=>input[key])
 const waiting=['queued','checkout','working'].includes(s.state)
 const notes=[]
 if(input.expired)notes.push('Reference expired')
 if(!input.sketch)notes.push(waiting?'Waiting for sketch':'Sketch not saved')
 const tiles=items.map(([key,label])=>`<button class="sourceTile" type="button" data-source="${key}" aria-label="Enlarge ${label.toLowerCase()}">
   <img src="${html(input[key])}" alt="${label}" decoding="async" referrerpolicy="no-referrer">
   <span>${label}<svg aria-hidden="true" viewBox="0 0 16 16" width="14" height="14"><path d="M9 2h5v5M14 2 9 7M7 14H2V9m0 5 5-5" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"/></svg></span>
 </button>`).join('')
 return `<div class="studioInputs${items.length===1?' oneArt':''}">
    <div class="sourceText"><h3>Original prompt</h3>
    <p class="studioPrompt" dir="auto">${input.prompt?html(input.prompt):'<em>Image only</em>'}</p>
    ${notes.length?`<span class="inputNote">${notes.join(' · ')}</span>`:''}</div>
    ${tiles?`<div class="sourceTiles">${tiles}</div>`:''}
   </div>`
}
function clearArt(){
 if(artViewer.open)artViewer.close()
 $('img',artViewer).removeAttribute('src')
 $('img',artViewer).alt=''
 $('#artCaption').textContent=''
}
artViewer.addEventListener('close',()=>{if(!artViewer.open)clearArt()})
artViewer.addEventListener('click',e=>{
 if(e.target===artViewer){
  const r=artViewer.getBoundingClientRect()
  if(e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom)artViewer.close()
 }
})
function bindStudioInputs(){
 for(const tile of box.querySelectorAll('[data-source]')){
  const image=$('img',tile)
  function missing(){
   tile.disabled=true;image.hidden=true
   $('span',tile).textContent=image.alt+' unavailable'
  }
  image.onerror=missing
  if(image.complete&&!image.naturalWidth)missing()
  tile.onclick=()=>{
   const shown=$('img',artViewer)
   $('#artCaption').textContent=image.alt
   shown.alt=image.alt
   shown.onerror=()=>{if(artViewer.open){clearArt();missing()}}
   shown.src=image.src
   if(!artViewer.open)artViewer.showModal()
  }
 }
}
function stopDetail(){
 clearArt()
 clearTimeout(studioTimer);clearInterval(playingTimer)
 studioRequest?.abort();activeSkin=0;studioKey=''
}
function playContactSheet(s){
 const canvas=$('canvas',box), bar=$('input[type=range]',box), button=$('.motionToggle',box)
 if(!canvas)return
 const img=new Image(),ctx=canvas.getContext('2d')
 let frame=0
 function paint(n){
  frame=n%20;bar.value=String(frame)
  ctx.drawImage(img,frame%5*256,Math.floor(frame/5)*256,256,256,0,0,256,256)
 }
 function flip(play){
  clearInterval(playingTimer)
  if(play)playingTimer=setInterval(()=>{if(!document.hidden)paint(frame+1)},80)
  button.textContent=play?'Pause':'Play'
  button.setAttribute('aria-pressed',String(play))
 }
 img.onload=()=>{
  if(!canvas.isConnected||!box.open||activeSkin!==s.seq)return
  paint(0)
  flip(!matchMedia('(prefers-reduced-motion: reduce)').matches)
  button.onclick=()=>flip(button.textContent==='Play')
  bar.oninput=()=>{flip(false);paint(Number(bar.value))}
 }
 img.onerror=()=>{if(canvas.isConnected)canvas.parentElement.textContent='Motion preview unavailable.'}
 img.src=s.reel
}
const repairNames={
 wider_view:'Wider framing',spaced_view:'More space between limbs',retry_saved:'Retry from saved work',
 new_sculpt:'Rebuild the model',open_pose:'Redraw in an open pose',clear_face:'Clearer view of the face',
 forward_hold:'Move the stock forward',low_hold:'Lower the stock',fold_margin:'Adjust the trigger arm’s reach',
 swing_arc:'Retake with a clearer hammer arc',swing_side:'Retake with the hammer to one side',
 texture_budget:'Reduce texture size'
}
function renderRepairs(r,failed){
 const tried=[]
 let exhausted=false
 for(const [who,actions] of [['Studio',r.local],['Astra',r.astra]]){
  for(const action of actions||[]){
   if(action==='cannot_repair'){exhausted=true;continue}
   tried.push(who+' · '+(repairNames[action]||explain(action)))
  }
 }
 const history=tried.length?`<details class="repairs" ${failed?'open':''}><summary>Repair history (${tried.length})</summary><ul>${tried.map(f=>`<li>${html(f)}</li>`).join('')}</ul></details>`:''
 const hammer=['swing','swing_arc'].includes(r.failure)
 const subject=hammer?'the hammer swing':'this issue'
 const stop=tried.length?'No other automatic fixes are available for ':'No automatic fix is available for '
 return history+(exhausted&&failed?`<p class="repairStop">${stop}${subject}.</p>`:'')
}
function renderStudio(s){
 const failed=['failed','refunded'].includes(s.state), ready=['ready','original','study'].includes(s.state)
 const r=s.report||{}, source=s.lane==='rapid'?'Rapid':s.lane==='free'?'Free queue':'Original cast'
 const label=stageNames[r.step]||stageNames[r.failure]||({swing:'Hammer swing',swing_arc:'Hammer swing',eyes:'Eyes',motion:'Motion checks',size:'Packaging'})[r.failure]
 const status=ready?'Ready':failed?(label?'Stopped at '+label.toLowerCase():'Generation stopped'):
    s.state==='queued'?'Queued':s.state==='checkout'?'Awaiting payment':s.state==='canceled'?'Canceled':s.stage||label||'Preparing'
 let phase=phases.findIndex(values=>values.slice(1).includes(r.step))
 if(ready)phase=phases.length
 if(phase<0 && !failed && s.progress>0)phase=[.01,.075,.18,.79,.916].filter(t=>s.progress>=t).length
 if(phase<0 && s.state==='queued')phase=0
 const stamp=s.finished||s.touched||s.created
 const checks=(r.checks||[]).map(c=>reasons[c]||explain(c))
 const count=r.films||r.planned?String(r.films||0)+(r.planned?' / '+Math.max(r.planned,r.films||0):'')+' clips':''
 const tracked=r.tracked?String(r.tracked)+' tracked':''
 const rig={biped:'Two legs',quadruped:'Four legs',hover:'Hover',crawler:'Crawler',ray:'Wings',radial:'Radial',serpent:'Serpentine'}[r.rig]
 const showProgress=s.state==='working'||(failed&&s.progress>0)
 const motion=[count,tracked].filter(Boolean).join(' · ')|| (ready?'Animation complete':phase>=0&&phase<3?'Animation not started':failed?'No motion data saved':'')
 const heading=s.title||'Skin request'
 const pictureUrl=s.image||s.inputs?.sketch||s.inputs?.reference||s.inputs?.earlier
 const stillLabel=s.image?(s.art==='concept'?'Sketch':s.art==='bind'?'Model':'Portrait'):
  s.inputs?.sketch?'Sketch':s.inputs?.reference?'Reference':s.inputs?.earlier?'Earlier sketch':''
 const still=pictureUrl?`<img class="studioImage" src="${html(pictureUrl)}" alt="${html(heading)} · ${stillLabel}" referrerpolicy="no-referrer">`:
  `<div class="noPreview">${picture(s)}<span>${failed||ready||s.state==='canceled'?'No preview saved':'Waiting for a sketch'}</span></div>`
 $('div',box).innerHTML=`<section class="studioArt">
  ${s.reel?`<div class="reviewPlayer"><canvas width="256" height="256" aria-label="${html(s.clip)} motion preview"></canvas><div>
   <button type="button" class="motionToggle">Play</button><input type="range" min="0" max="19" value="0" aria-label="Preview frame"></div></div>`:still}
  <span class="artType">${html(s.reel?explain(s.clip)+' · motion preview':stillLabel)}</span>
  ${s.reel&&pictureUrl?`<button class="swapArt" type="button">${stillLabel}</button>`:''}
 </section><section class="copy">
  <div class="studioTitle">Skin studio <i aria-hidden="true">✦</i></div>
  <h2 id="detail-title">${html(heading)}</h2>
  <div class="studioBy">${badge(s.ownership||s.state)} <strong>${html(s.name)}</strong> · ${source}</div>
  ${s.grade?`<div class="motionVerdict">${badge(s.grade)}${s.affectedAnimations?.length?' '+html(s.affectedAnimations.map(x=>x==='swing'?'Hammer swing':explain(x).replace(/^./,c=>c.toUpperCase())).join(' · ')):''}</div>`:''}
  ${studioInputs(s)}
  <div class="studioStage"><strong>${html(status)}</strong>${showProgress?`<b>${Math.min(99,Math.floor(s.progress*100))}%</b>`:''}</div>
  ${showProgress?`<progress value="${Math.max(0,Math.min(s.progress,1))}" max="1" aria-label="Skin progress"></progress>`:''}
  ${s.lane?`<ol class="stageLine" aria-label="Production stages">${phases.map(([x],i)=>`<li class="${i===phase?failed?'stopped':'now':i<phase?'done':''}" ${i===phase?'aria-current="step"':''}>${x}</li>`).join('')}</ol>`:''}
  ${motion?`<div class="motionStat">${html(motion)}</div>`:''}
  ${failed?`<div class="cause">${html(checks.length?checks.join(' '):s.stage||'No further details were saved.')}${s.state==='refunded'&&checks.length?' Payment refunded.':''}</div>`:''}
  ${renderRepairs(r,failed)}
  <small class="studioMeta">${[rig,r.meshes?r.meshes+(r.meshes===1?' fit':' fits'):'',r.revision?'Forge '+r.revision:'',stamp?date(stamp,true):''].filter(Boolean).join(' · ')}</small>
  <p role="status" class="studioError"></p>
 </section>`
 bindStudioInputs()
 if(s.reel)playContactSheet(s)
 const swap=$('.swapArt',box)
 if(swap)swap.onclick=()=>{
   const art=$('.studioArt',box),player=$('.reviewPlayer',art)
   if(!$('.studioImage',art))art.insertAdjacentHTML('afterbegin',still)
   const showing=player.hidden=!player.hidden
   $('.studioImage',art).hidden=!showing
   $('.artType',art).textContent=showing?stillLabel:explain(s.clip)+' · motion preview'
   if(showing && $('.motionToggle',art)?.textContent==='Pause')$('.motionToggle',art).click()
   swap.textContent=showing?'Motion':stillLabel
 }
}
async function pollStudio(seq){
 if(!box.open||activeSkin!==seq)return
 const op=studioRequest=new AbortController()
 const timer=setTimeout(()=>op.abort(),12000)
 let delay=4000
 try{
  const res=await fetch('/v1/admin/studio/'+seq,{cache:'no-store',credentials:'same-origin',signal:op.signal})
  if(!box.open||op!==studioRequest)return
  if([401,403].includes(res.status)){expire();location.replace(res.status===401?'/login?next=admin':'/stats');return}
  if(!res.ok)throw Error()
  const s=await res.json()
  if(op!==studioRequest||activeSkin!==seq||s.seq!==seq)return
  const key=JSON.stringify({...s,asOf:0,touched:0,image:s.image?.split('?')[0]})
  if(studioKey!==key){clearInterval(playingTimer);renderStudio(s);studioKey=key}
  else $('.studioError',box).textContent=''
  // A failed request can be resumed in place when the GPU queue empties.
  // Keep the paused frame when the next report hasn't changed.
  if(s.state==='failed')delay=12000
  else if(!['queued','checkout','working'].includes(s.state))delay=0
 }catch{
  if(op===studioRequest&&box.open&&activeSkin===seq&&$('.studioError',box))$('.studioError',box).textContent='Couldn’t refresh this request. Retrying…'
 }finally{
  clearTimeout(timer)
  if(delay&&box.open&&op===studioRequest)studioTimer=setTimeout(()=>pollStudio(seq),delay)
 }
}
function detail(s){
 if(!s)return
 stopDetail()
 activeSkin=s.seq
 renderStudio(s)
 box.showModal()
 if(Number.isSafeInteger(s.seq)&&s.seq>0)pollStudio(s.seq)
}
box.addEventListener('close',()=>{stopDetail();$('div',box).replaceChildren()})
function queueArt(s){
 if(!Number.isSafeInteger(s.seq)||s.seq<=0)return ''
 const url='/v1/admin/studio/'+s.seq+'/'
 const tile=(path,label)=>`<figure><img data-input="${url+path}" alt="" decoding="async" loading="lazy" referrerpolicy="no-referrer"><figcaption>${label}</figcaption></figure>`
 const ref=s.hasPhoto?tile('reference','Reference'):''
 const sketch=/^[0-9a-f]{12}$/.test(s.sketchTag)?tile('sketch?v='+s.sketchTag,'Sketch'):''
 return ref||sketch?`<div class="queueArt">${ref+sketch}</div>`:''
}
function queue(data){
 const active=data.rows.filter(s=>s.state==='working').length
 $('[data-view="queue"] small').textContent=active+' running · '+(data.total-active)+' waiting'
 return `<div class="lanes-view">${['free','rapid'].map(lane=>{
  const info=data.lanes[lane], jobs=data.rows.filter(s=>s.lane===lane)
  return `<section class="lane-box"><header><h3>${lane==='free'?'Free':'Rapid'} <span>${jobs.length}</span></h3><div class="worker" data-up="${info.online}">${info.online?'Worker online':'Worker offline'}</div></header>
    ${!jobs.length?'<div class="quiet-lane">No requests in this queue.</div>':`<ol>${jobs.map(s=>`<li><button class="queueDetail" data-item="${data.rows.indexOf(s)}" aria-label="Inspect ${html(s.name)}’s skin"></button>
     <span class="pos">${s.position}</span><div class="row-info"><div><strong>${html(s.name)}</strong>${badge(s.state)}</div>
     <p dir="auto">${html(s.description||'Image only')}</p>
     ${queueArt(s)}
     ${s.state==='working'?`<div class="work-progress"><span>${html(s.stage||'Creating')}</span><b>${Math.round(s.progress*100)}%</b></div><progress value="${Math.max(0,Math.min(1,s.progress))}" max="1"></progress>`:''}
     <small>Queued ${date(s.queued,true)}</small><span class="eta">${info.delayed?'Delayed · awaiting a new estimate':info.online&&s.seconds!=null?`Est. ${clock(data.asOf+s.seconds)} · ${duration(s.seconds)}`:'Estimate unavailable'}</span>
    </div></li>`).join('')}</ol>`}
   </section>`
 }).join('')}</div>`
}
// Position follows NightRules::Gun. The server only sends bounded numeric
// counters, grouped by shooter type and weapon. No aliases or per-shot logs.
const guns=['Saltpop','Gavel','Kestrel','Mako','Needle','Reefcat','Sunstreak','Horizon','Tempest','Conch','Breaker','Riptide','Nightglass','Monolith','Stargazer']
const families=['Pistol','SMG','Rifle','Shotgun','Sniper']
const tiers=['Common','Uncommon','Rare','Epic','Legendary']
const uses=['shots','hits','damage','knocks','elims','vsPlayers']
const tally=()=>({shots:0,hits:0,damage:0,knocks:0,elims:0,vsPlayers:0})
const combine=(sum,r)=>{for(const k of uses)sum[k]+=r[k];return sum}
const fraction=(a,b,mult=1)=>b?(a*mult/b).toLocaleString(undefined,{maximumFractionDigits:1}):'–'
const percent=(a,b)=>b?fraction(a,b,100)+'%':'–'
let weaponSort='elims',descending=true,focusGun=null
for(const k of ['Build','Mode','Days'])$('#weapon'+k).onchange=()=>refresh()
for(const k of ['Who','Group','Tier'])$('#weapon'+k).onchange=()=>{
 if(k==='Group'){focusGun=null;$('#weaponTier').value=''}
 if(lastData?.view==='weapons')show(lastData)
}
list.addEventListener('click',e=>{
 const b=e.target.closest('button')
 if(!b||view!=='weapons'||!lastData)return
 if(b.dataset.gun!==undefined){
  focusGun=b.dataset.gun===''?null:Number(b.dataset.gun)
  $('#weaponGroup').value=focusGun===null?'model':'tier'
  $('#weaponTier').value=''
  show(lastData)
  $('#weaponFilters').scrollIntoView({block:'nearest'})
  list.querySelector(focusGun===null?'button[data-gun]':'button[data-gun=""]')?.focus({preventScroll:true})
 }else if(b.dataset.sort){
  const key=b.dataset.sort
  descending=weaponSort===key?!descending:true
  weaponSort=key
  show(lastData)
  list.querySelector('[data-sort="'+key+'"]')?.focus({preventScroll:true})
 }
})
function weapons(data){
 const build=$('#weaponBuild'),chosen=build.value
 const options=[...new Set(['',...data.builds,chosen])]
 if(options.join(',')!==Array.from(build.options,o=>o.value).join(',')){
  build.replaceChildren(...options.map(v=>new Option(v?'v'+v:'All builds',v)))
  build.value=chosen
 }
 const who=$('#weaponWho').value,group=$('#weaponGroup').value,tier=$('#weaponTier').value
 $('#weaponTier').disabled=group==='tier'
 const sample=data.sample
 const rounds=who==='bot'?sample.botMatches:sample.matches
 const counts=who==='bot'?`${number(sample.bots)} bot entries`:who==='player'?`${number(sample.players)} players · ${number(sample.entries)} player entries`:`${number(sample.entries)} player entries · ${number(sample.bots)} bot entries`
 const back=focusGun===null?'':`<button type="button" data-gun="" class="weaponBack">← All weapons</button><strong>${guns[focusGun]} by rarity</strong>`
 const context=`<div class="weaponContext">${back}<span>${number(rounds)} ${rounds===1?'match':'matches'} · ${counts}</span></div>`
 if(!rounds)return context+blank('No weapon reports yet',data.builds.length?'Try a different build, match type or time period.':'Reporting starts with matches hosted on version 0.8.4. Earlier results have no weapon breakdown.')
 const names=group==='family'?families:group==='tier'?tiers:guns
 const table=names.map((name,index)=>({name,index,...tally()}))
 const other=['Hammer','Vehicle','Barrel'].map(name=>({name,...tally()}))
 const total=tally()
 for(const r of data.rows){
  if(who!=='all' && r.bot!==(who==='bot'))continue
  if(r.slot>=75){if(other[r.slot-75])combine(other[r.slot-75],r);continue}
  const model=Math.floor(r.slot/5),level=r.slot%5
  if(focusGun!==null && model!==focusGun || tier!=='' && level!==Number(tier))continue
  const i=group==='family'?Math.floor(model/3):group==='tier'?level:model
  combine(table[i],r)
  combine(total,r)
 }
 const stat=(label,n)=>`<div><span>${label}</span><strong>${n}</strong></div>`
 const headline=`<div class="weaponHeadline">${stat('Gun elims',number(total.elims))}${stat('Vs. players',number(total.vsPlayers))}${stat('Hit rate',percent(total.hits,total.shots))}${stat('Damage / shot',fraction(total.damage,total.shots))}</div>`
 const columns=[['elims','Elims'],['vsPlayers','Vs. players'],['shots','Shots'],['accuracy','Hit rate'],['damage','Damage'],['knocks','Knocks'],['perShot','Dmg / shot'],['efficiency','Elims / 100 shots']]
 const value=(r,k)=>k==='accuracy'?r.hits:k==='perShot'?r.damage:k==='efficiency'?r.elims:r[k]
 const rate=k=>['accuracy','perShot','efficiency'].includes(k)
 const score=r=>rate(weaponSort)?(r.shots?value(r,weaponSort)/r.shots:-1):r[weaponSort]
 const format=(r,k)=>k==='accuracy'?percent(r.hits,r.shots):rate(k)?fraction(value(r,k),r.shots,k==='efficiency'?100:1):number(r[k])
 table.sort((a,b)=>(score(a)-score(b))*(descending?-1:1)||b.shots-a.shots||a.index-b.index)
 const header=columns.map(([k,label])=>`<div role="columnheader" aria-sort="${weaponSort!==k?'none':descending?'descending':'ascending'}"><button type="button" data-sort="${k}">${label}${weaponSort===k?(descending?' ↓':' ↑'):''}</button></div>`).join('')
 const rows=table.map(r=>{
  const model=group==='model',style=(group==='tier'?'tier':'type')+(model?Math.floor(r.index/3):r.index)
  const name=model?`<button type="button" data-gun="${r.index}" aria-label="Show ${r.name} by rarity">${r.name} <span aria-hidden="true">›</span></button><small>${families[Math.floor(r.index/3)]}</small>`:`<b>${r.name}</b>`
  const cells=columns.map(([k,label])=>`<div role="cell" data-label="${label}">${format(r,k)}</div>`).join('')
  return `<div class="weaponLine ${style}${r.shots?'':' quiet'}" role="row">
    <div class="gunName" role="rowheader">${name}</div>
    <div class="gunShare" role="cell"><progress max="${total.elims||1}" value="${r.elims}" aria-label="${r.name} share of gun eliminations"></progress><b>${percent(r.elims,total.elims)}</b></div>${cells}
   </div>`
 }).join('')
 const all=focusGun===null && tier===''
 const extras=all?`<div class="otherCredit"><strong>Other eliminations</strong>${other.map(r=>`<span>${r.name} <b>${number(r.elims)}</b></span>`).join('')}</div>`:''
 return context+headline+`<div class="weaponTable" role="table" aria-label="Weapon performance">
  <div class="weaponLine weaponHead" role="row"><div role="columnheader">${group==='tier'?'Rarity':group==='family'?'Class':'Weapon'}</div><div role="columnheader">Elim share</div>${header}</div>${rows}</div>`+extras+
  `<p class="weaponFoot">Shares use gun eliminations in this view. Vs. players counts eliminations of human opponents. Each shotgun blast counts as one shot. Damage includes shields and excludes overkill. Bots are counted through the last player’s result.</p>`
}
function show(data){
 lastData=data
 $('#who').textContent=data.admin
 meters(data.stats)
 const markup=({players,games:matches,queue,skins,failed:failedSkins,weapons})[view](data)
 if(lastHTML!==markup){
  const index=document.activeElement?.dataset.item
  // Keep loaded, access-controlled thumbnails only while the same item is
  // visible in this queue. Polling a timer must not fetch the same image.
  const thumbs=new Map([...list.querySelectorAll('img[data-input]')].map(img=>[img.dataset.input,img]))
  list.innerHTML=markup;lastHTML=markup
  for(const image of list.querySelectorAll('img[data-input]')){
   const url=image.dataset.input, existing=thumbs.get(url)
   if(existing){image.replaceWith(existing);continue}
   image.onerror=()=>{image.closest('figure')?.remove()}
   image.src=url
  }
  if(index!==undefined)list.querySelector('[data-item="'+Number(index)+'"]')?.focus({preventScroll:true})
 }
 const pages=$('#pages')
 pages.hidden=!workbook[view].filters||data.total<=data.size
 $('span',pages).textContent=`${(page-1)*data.size+1}–${Math.min(data.total,page*data.size)} of ${number(data.total)}`
 $('#prev').disabled=page===1
 $('#next').disabled=page*data.size>=data.total
}
function expire(){
 if(kindDialog.open)kindDialog.close()
 clearArt()
 relay?.abort()
 list.replaceChildren()
 $('#who').textContent='My account'
 text.value=''
 for(const el of tabs){$('strong',el).textContent='–';$('small',el).textContent=''}
 if(box.open)box.close()
 $('div',box).replaceChildren()
 lastHTML='';lastData=null
}
async function refresh(){
 clearTimeout(searchTimer);relay?.abort()
 const op=relay=new AbortController()
 const params=new URLSearchParams({view,page})
 if(view==='weapons')for(const key of ['Mode','Build','Days'])params.set(key.toLowerCase(),$('#weapon'+key).value)
 if(exactCreator)params.set('creator',1)
 if(workbook[view].filters){params.set('q',text.value.trim());params.set('filter',filter.value)}
 const timer=setTimeout(()=>op.abort(),15000)
 refreshing=true
 $('#refresh').disabled=true
 list.setAttribute('aria-busy','true')
 try{
  const res=await fetch('/v1/admin?'+params,{signal:op.signal,credentials:'same-origin',cache:'no-store'})
  if(op!==relay)return
  if([401,403].includes(res.status)){
    expire();location.replace(res.status===401?'/login?next=admin':'/stats');return
  }
  if(!res.ok)throw Error('Unable to load this view.')
  const data=await res.json()
  if(op!==relay)return
  if(data.total&&page>1&&(page-1)*data.size>=data.total){page=1;return refresh()}
  show(data)
  stamp.textContent='Live · '+clock(data.asOf)
  stamp.dataset.ready='yes'
  $('#alert').hidden=true
 }catch(e){
  if(op!==relay)return
  $('#alert').hidden=false
  $('#alert').textContent='Unable to refresh. Check your connection or try again.'
  stamp.dataset.ready='no';stamp.textContent='Paused'
  if(!lastHTML)list.replaceChildren()
 }finally{
  clearTimeout(timer)
  if(op===relay){refreshing=false;$('#refresh').disabled=false;list.removeAttribute('aria-busy')}
 }
}
function openView(name,query='',choice=''){
 view=Object.hasOwn(workbook,name)?name:'players'
 const cfg=workbook[view]
 exactCreator=view==='skins'&&choice==='generated'&&!!query
 page=1;text.value=query
 text.placeholder=cfg.hint||'';text.setAttribute('aria-label',cfg.hint||'Search')
 $('.filters').hidden=!cfg.filters
 filter.replaceChildren(...Object.entries(cfg.filters||{}).map(([key,value])=>new Option(value,key)))
 if(choice)filter.value=choice
 $('#heading').textContent=cfg.title
 $('#manageKind').hidden=view!=='players'
 $('#weaponFilters').hidden=view!=='weapons'
 document.title=cfg.title+' · PromptKnight admin'
 for(const btn of tabs)btn.setAttribute('aria-pressed',String(btn.dataset.view===view))
 $('#pages').hidden=true; lastHTML='';lastData=null
 list.innerHTML='<div class="blank">Loading…</div>'
 history.replaceState(null,'','/admin?view='+view)
 refresh()
}
const kindDialog=$('#changeKind'),kindForm=$('#kindForm'),kindName=$('#kindName')
let writingKind=false
function updateKind(){
 const kind=kindForm.elements.kind.value
 $('#saveKind').disabled=writingKind||!kind||!kindName.validity.valid
 $('#saveKind').textContent=writingKind?'Saving…':kind==='test'?'Hide from admin':kind==='player'?'Show in admin':'Save'
}
$('#manageKind').onclick=()=>{
 if(view!=='players'||writingKind)return
 kindForm.reset()
 $('#kindStatus').textContent=''
 kindDialog.showModal()
 updateKind()
}
kindForm.oninput=()=>{$('#kindStatus').textContent='';updateKind()}
$('#cancelKind').onclick=()=>kindDialog.close()
kindDialog.onclose=()=>{kindForm.reset();$('#kindStatus').textContent=''}
kindForm.onsubmit=async e=>{
 e.preventDefault()
 const kind=kindForm.elements.kind.value
 if(writingKind||!kind||!kindForm.reportValidity())return
 const username=kindName.value.trim()
 writingKind=true;kindName.disabled=true;$('fieldset',kindForm).disabled=true
 updateKind()
 try{
  const res=await fetch('/v1/admin/account-kind',{method:'POST',credentials:'same-origin',cache:'no-store',
   headers:{'Content-Type':'application/json'},body:JSON.stringify({username,kind}),signal:AbortSignal.timeout(12000)})
  if([401,403].includes(res.status)){expire();location.replace(res.status===401?'/login?next=admin':'/stats');return}
  const body=await res.json()
  if(!res.ok){if(kindDialog.open)$('#kindStatus').textContent=body.error||'Couldn’t update this account.';return}
  if(body.kind!==kind)throw Error()
  if(kindDialog.open)kindDialog.close()
  if(view==='players'){page=1;text.value='';filter.value=''}
  refresh()
 }catch{if(kindDialog.open)$('#kindStatus').textContent='Couldn’t confirm the change. Refresh and try again.'}
 finally{
  writingKind=false;kindName.disabled=false;$('fieldset',kindForm).disabled=false
  updateKind()
 }
}
for(const tab of tabs)tab.onclick=()=>openView(tab.dataset.view)
$('#refresh').onclick=refresh
filter.onchange=()=>{page=1;exactCreator=false;refresh()}
text.oninput=()=>{
 clearTimeout(searchTimer);page=1;exactCreator=false
 searchTimer=setTimeout(refresh,220)
}
for(const [id,n] of [['prev',-1],['next',1]]){
 $('#'+id).onclick=()=>{page+=n;refresh();$('.data-heading').scrollIntoView({block:'start'})}
}
list.addEventListener('click',e=>{
 const target=e.target.closest('button')
 if(!target)return
 if(target.dataset.creator) openView('skins',target.dataset.creator,'generated')
 else if(target.dataset.item!==undefined)detail(lastData.rows[Number(target.dataset.item)])
})
box.addEventListener('click',e=>{if(e.target===box)box.close()})
window.addEventListener('pagehide',expire)
window.addEventListener('pageshow',e=>{if(e.persisted)location.reload()})
document.addEventListener('visibilitychange',()=>{if(!document.hidden)refresh()})
setInterval(()=>{if(!refreshing&&!document.hidden)refresh()},10000)
openView(new URLSearchParams(location.search).get('view'))
