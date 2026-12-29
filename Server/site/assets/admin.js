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
 queue:{title:'Skin queue'}
}
const statusName={match:'In match',game:'Game open',website:'On site',offline:'Offline',drop:'Dropping',battle:'In battle',
 results:'Results',forming:'Forming',connecting:'Connecting',live:'Live',working:'Creating',queued:'Waiting',checkout:'Checkout',ready:'Ready',connected:'Connected',
 original:'Original',study:'Art study',trial:'Trial',blended:'Blender',kept:'Kept',canceled:'Canceled',failed:'Failed',refunded:'Refunded',joining:'Joining',reconnecting:'Reconnecting'}
const badge=s=>`<span class="state" data-state="${html(s)}">${html(statusName[s]||s)}</span>`
const picture=s=>s.image?`<img loading="lazy" alt="" src="${html(s.image)}">`:'<svg class="ico" aria-hidden="true"><use href="#skins"/></svg>'
const blank=(title,desc)=>`<div class="blank"><h3>${html(title)}</h3><p>${html(desc)}</p></div>`
const list=$('#rows'), box=$('#detail'), text=$('#q'), filter=$('#filter'), stamp=$('#sync'), tabs=[...document.querySelectorAll('[data-view]')]
let view='players',page=1,refreshing,lastData,relay,searchTimer,lastHTML='',exactCreator=false
function meters(s){
 const summaries={players:[s.players,number(s.online)+' online'],games:[s.games,number(s.connected)+' connected'],
  skins:[s.ready+s.originals,number(s.ready)+' made · '+s.originals+' built-in'],queue:[s.queue,number(s.running||0)+' running · '+number(s.queue-(s.running||0))+' waiting']}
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
  <ul>${g.seats.map(p=>`<li><div class="art">${picture(p)}</div><div><strong>${html(p.name)}</strong><small>${html(p.title||g.mode)}${p.host?' · Host':''}</small></div><span>${p.status!=='connected'?badge(p.status):p.team?'Team '+p.team:''}</span></li>`).join('')}</ul>
 </article>`).join('')}</div>`
}
function skins(data){
 if(!data.rows.length)return blank('No matching skins','Try a different creator, description or filter.')
 return `<div class="catalog">${data.rows.map((s,i)=>`<button type="button" class="creation" data-item="${i}">
  <div class="art">${picture(s)}${badge(s.ownership||s.state)}</div>
  <div class="caption"><h3>${html(s.title||s.description||'Image request')}</h3><span>${html(s.name)}</span></div>
 </button>`).join('')}</div>`
}
function detail(s){
 if(!s)return
 $('div',box).innerHTML=`<div class="art">${picture(s)}</div><div class="copy">${badge(s.ownership||s.state)}
 <h2 id="detail-title">${html(s.title||'Skin request')}</h2>
 <strong>${html(s.name)}</strong>${s.created?`<small>${s.lane==='rapid'?'Rapid':'Free'} · ${date(s.created,true)}</small>`:''}
 <p>${html(s.description||s.stage)}</p>${s.stage&&s.description?`<p>${html(s.stage)}</p>`:''}</div>`
 box.showModal()
}
function queue(data){
 const active=data.rows.filter(s=>s.state==='working').length
 $('[data-view="queue"] small').textContent=active+' running · '+(data.total-active)+' waiting'
 return `<div class="lanes-view">${['free','rapid'].map(lane=>{
  const info=data.lanes[lane], jobs=data.rows.filter(s=>s.lane===lane)
  return `<section class="lane-box"><header><h3>${lane==='free'?'Free':'Rapid'} <span>${jobs.length}</span></h3><div class="worker" data-up="${info.online}">${info.online?'Worker online':'Worker offline'}</div></header>
    ${!jobs.length?'<div class="quiet-lane">No requests in this queue.</div>':`<ol>${jobs.map(s=>`<li>
     <span class="pos">${s.position}</span><div class="row-info"><div><strong>${html(s.name)}</strong>${badge(s.state)}</div>
     <p>${html(s.title||s.description||'Image request')}</p>
     ${s.state==='working'?`<div class="work-progress"><span>${html(s.stage||'Creating')}</span><b>${Math.round(s.progress*100)}%</b></div><progress value="${Math.max(0,Math.min(1,s.progress))}" max="1"></progress>`:''}
     <small>Queued ${date(s.queued,true)}</small><span class="eta">${info.online&&s.seconds!=null?`Est. ${clock(data.asOf+s.seconds)} · ${duration(s.seconds)}`:'Estimate unavailable'}</span>
    </div></li>`).join('')}</ol>`}
   </section>`
 }).join('')}</div>`
}
function show(data){
 lastData=data
 $('#who').textContent=data.admin
 meters(data.stats)
 const markup=({players,games:matches,queue,skins})[view](data)
 if(lastHTML!==markup){
  const index=document.activeElement?.dataset.item
  list.innerHTML=markup;lastHTML=markup
  if(index!==undefined)list.querySelector('[data-item="'+Number(index)+'"]')?.focus({preventScroll:true})
 }
 const pages=$('#pages')
 pages.hidden=!workbook[view].filters||data.total<=data.size
 $('span',pages).textContent=`${(page-1)*data.size+1}–${Math.min(data.total,page*data.size)} of ${number(data.total)}`
 $('#prev').disabled=page===1
 $('#next').disabled=page*data.size>=data.total
}
function expire(){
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
 document.title=cfg.title+' · PromptKnight admin'
 for(const btn of tabs)btn.setAttribute('aria-pressed',String(btn.dataset.view===view))
 $('#pages').hidden=true; lastHTML='';lastData=null
 list.innerHTML='<div class="blank">Loading…</div>'
 history.replaceState(null,'','/admin?view='+view)
 refresh()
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
