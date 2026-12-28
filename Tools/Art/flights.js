'use strict'
const meta=window.flightData, by=id=>document.getElementById(id)
const map=new Image(), cache={}, waiting=new Set()
const tint=['#82dbff','#c3ff59'], yellow='#ffda68', fire='#ff9156'
const scale=meta.size, records=[null,null], spots=[[],[]], pick=[null,null]
const tools=['Pistol','SMG','Rifle','Shotgun','Sniper']
const initial=meta.routes[0],field=meta.field||32
const routeName=n=>meta.labels?.[n]||n+' areas'
let elapsed=0,end=0,active=false,last=0,speed=12,trails=true
let anchor=null,seed=meta.seeds[0],right=meta.selected,ready=false
const clock=t=>Math.floor(t/60)+':'+String(Math.floor(t%60)).padStart(2,'0')
const clamp=(v,a,b)=>Math.min(b,Math.max(a,v))
function bind(canvas){
 const w=canvas.clientWidth,h=canvas.clientHeight,d=Math.min(3,Math.max(2,Math.ceil(devicePixelRatio)))
 if(canvas.width!==w*d||canvas.height!==h*d){canvas.width=w*d;canvas.height=h*d}
 const c=canvas.getContext('2d')
 c.setTransform(d,0,0,d,0,0)
 return [c,w,h]
}
function ring(c,x,y,r,fill,stroke,width=1){
 c.beginPath()
 c.arc(x,y,r,0,Math.PI*2)
 if(fill){c.fillStyle=fill;c.fill()}
 if(stroke){c.lineWidth=width;c.strokeStyle=stroke;c.stroke()}
}
function frameAt(frames,t){
 let i=clamp(Math.floor(t-frames[0][0]),0,frames.length-1)
 while(i>0&&frames[i][0]>t)i--
 while(i+1<frames.length&&frames[i+1][0]<=t)i++
 return i
}
function panel(side){
 const canvas=by(side?'b':'a'), [c,w,h]=bind(canvas)
 const run=records[side],fs=run.frames,done=elapsed>=run.end
 const i=frameAt(fs,elapsed),a=fs[i],b=fs[i+1]||a
 const q=b===a?0:clamp((elapsed-a[0])/(b[0]-a[0]),0,1)
 if(meta.street && streetPanel(c,w,h,run,fs,i,a,b,q,side,done))return
 c.drawImage(map,0,0,w,h)
 const mix=(x,y)=>(x+(y-x)*q)*w/scale,stable=k=>mix(a[k],b[k])
 const x=stable(2),y=stable(3),r=stable(4)
 c.fillStyle='#04122938'
 c.fillRect(0,0,w,h)
 c.beginPath();c.rect(0,0,w,h)
 c.moveTo(x+r,y);c.arc(x,y,r,0,Math.PI*2)
 c.fillStyle=done?'#152442aa':'#30105180'
 c.fill('evenodd')
 ring(c,x,y,r,null,'#d5c2ffdd',1.5)
 c.setLineDash([4,4])
 if(a[7]<a[4]-30)ring(c,a[5]*w/scale,a[6]*w/scale,a[7]*w/scale,null,'#fffefaee',1.15)
 c.setLineDash([])
 const suffix=side?'B':'A', output=by('detail'+suffix), focused=pick[side]
 const count=done?1:a[8].length
 by('alive'+suffix).textContent=count
 spots[side]=[]
 output.textContent=''
 if(done){
   c.fillStyle='#04102290';c.fillRect(0,0,w,h)
   c.font='800 '+Math.max(20,w*.069)+'px Display,sans-serif';c.fillStyle=tint[side];c.textAlign='center'
   c.fillText('FINISHED   '+clock(run.end),w/2,h/2+5)
   return
 }
 const points=a[8].map(p=>{
   const peer=b[8].find(l=>p[0]===l[0])||p
   return [p,mix(p[1],peer[1]),mix(p[2],peer[2])]
 })
 const selected=points.find(([p])=>p[0]===focused)
 const ident=n=>n===0?'Pilot':'Bot '+String(n).padStart(2,'0')
 if(selected){
   const [p]=selected, state=p[4]&1?'Gliding':(p[3]===-1?'Hammer':tools[p[3]])
   output.textContent=ident(p[0])+' · '+state+(p[4]&2?' · Fired':'')
 }else if(focused!==null)output.textContent=ident(focused)+' · Out'
 const small=w<260,rad=Math.max(2.15,Math.min(4.3,w*.0085))
 c.lineJoin='round'
 for(const [p,px,py] of points){
   const focus=p[0]===focused
   if((trails||focus)&&elapsed>1){
     const len=focus?i:p[0]===0?34:17
     c.beginPath();c.moveTo(px,py)
     for(let k=i;k>=Math.max(0,i-len);k--){
       const prev=fs[k].index[p[0]]
       if(!prev)break
       c.lineTo(prev[1]*w/scale,prev[2]*w/scale)
     }
     c.lineWidth=focus?2.3:1.4
     c.strokeStyle=p[0]===0?'#ffdf69ed':focus?tint[side]:'#ffffffa0'
     c.stroke()
   }
 }
 points.sort(([p],[b])=>(p[0]===focused?3:!p[0]?2:p[4]&2?1:0)-(b[0]===focused?3:!b[0]?2:b[4]&2?1:0))
 for(const [p,px,py] of points){
   const player=p[0]===0,focus=p[0]===focused,mark=player?yellow:'#fffef9'
   const d=rad*(player?1.46:focus?1.26:1)
   if(p[4]&2){
     ring(c,px,py,d+3.2+q*2,'#ff824352',fire,small?1.6:2.35)
   }
   if(focus)ring(c,px,py,d+7.5,null,tint[side],2)
   if(player){
     c.save();c.translate(px,py);c.rotate(Math.PI/4);c.fillStyle=mark
     c.fillRect(-d,-d,d*2,d*2);c.lineWidth=1.85;c.strokeStyle='#041022'
     c.strokeRect(-d,-d,d*2,d*2);c.restore()
   }else ring(c,px,py,d,mark,'#011c28',small?1:1.55)
   spots[side].push([p[0],px,py])
 }
}
function timeline(){
 const [c,w,h]=bind(by('chart')),low=h-21,high=11
 const x=t=>t/end*w, y=n=>low-(n-1)/(field-1)*(low-high)
 c.clearRect(0,0,w,h)
 c.textBaseline='bottom';c.font='11px Reef,sans-serif'
 c.strokeStyle='#2c4559';c.lineWidth=1
 for(const count of [field,field/2,1]){
   c.beginPath();c.moveTo(0,y(count));c.lineTo(w,y(count));c.stroke()
 }
 for(let t=0;t<end;t+=w>680?60:120){
   const xx=x(t);c.beginPath();c.moveTo(xx,high);c.lineTo(xx,low);c.stroke()
   c.textAlign=t?'center':'left';c.fillStyle='#96b1c8'
   if(xx<w-18)c.fillText(clock(t),xx,h-1)
 }
 records.forEach((g,j)=>{
   let n=field
   c.beginPath();c.moveTo(0,y(n))
   for(const frame of g.frames){
     if(frame[8].length===n)continue
     c.lineTo(x(frame[0]),y(n));n=frame[8].length
     c.lineTo(x(frame[0]),y(n))
   }
   c.lineTo(x(g.end),y(n));c.lineTo(x(g.end),y(1))
   c.strokeStyle=tint[j];c.lineWidth=2;c.stroke()
   c.lineTo(x(g.end),low);c.lineTo(0,low);c.closePath();c.fillStyle=tint[j]+'13';c.fill()
 })
 const xx=x(elapsed)
 c.beginPath();c.moveTo(xx,5);c.lineTo(xx,low+2);c.strokeStyle='#fff';c.lineWidth=1.6;c.stroke()
 ring(c,clamp(xx,4,w-4),6,4,'#fff',null)
 records.forEach((g,j)=>{
   const n=elapsed>=g.end?1:g.frames[frameAt(g.frames,elapsed)][8].length
   ring(c,xx,y(n),3.5,tint[j],'#061325',1)
 })
}
function paint(){
 if(!ready||!map.naturalWidth)return
 panel(0);panel(1);timeline()
 by('clock').textContent=clock(elapsed)
 by('chart').setAttribute('aria-valuenow',Math.round(elapsed))
 by('chart').setAttribute('aria-valuetext',clock(elapsed))
 by('action').disabled=nextShot()==null
}
function nextShot(){
 let soon=Infinity
 for(const {frames} of records){
   for(let i=frameAt(frames,elapsed)+1;i<frames.length;i++){
     if(frames[i][0]>elapsed+.6&&frames[i].firing&&!frames[i-1].firing){
       soon=Math.min(soon,frames[i][0]);break
     }
   }
 }
 return isFinite(soon)?soon:null
}
function play(value){
 active=value;last=performance.now()
 by('play').textContent=value?'Ⅱ Pause':'▶ Play'
 by('play').setAttribute('aria-label',value?'Pause replay':'Play replay')
 if(active&&elapsed>=end)seek(0)
}
function seek(t){
 elapsed=clamp(t,0,end)
 if(elapsed>=end&&active)play(false)
 paint()
}
function tick(now){
 if(active&&ready)seek(elapsed+Math.min(Math.max(0,now-last),125)*speed*.001)
 last=now;requestAnimationFrame(tick)
}
function table(){
 const body=by('numbers');body.replaceChildren()
 by('nameB').textContent=by('target').textContent=routeName(right)
 by('scope').textContent=meta.seeds.length>1?'Medians across '+meta.seeds.length+' rounds per side':'One round per side'
 for(const [label,key,asTime] of meta.columns||[
    ['1 minute','after60'],['2 minutes','after120'],['6 minutes','after360'],['9 minutes','after540'],
    ['Half the field left','firstHalf',true],['Longest quiet spell','longSilence',true]
 ]){
   const tr=body.insertRow();tr.insertCell().textContent=label
   for(const side of [initial,right]){
     const n=meta.metrics[side][key];tr.insertCell().textContent=asTime?clock(Math.round(n)):key==='medianGear'?n.toFixed(1)+'s':n
   }
 }
}
window.loadFlights=(number,data)=>{
 waiting.delete(number);cache[number]=data
 for(const record of Object.values(data)){
   record.frames.forEach(frame=>{
     frame.index=Object.fromEntries(frame[8].map(p=>[p[0],p]))
     frame.firing=frame[8].some(p=>p[4]&2)
   })
 }
 if(number===seed)show()
}
function show(){
 ready=false
 if(!cache[seed]){
   if(waiting.has(seed))return
   const script=document.createElement('script')
   script.src=(meta.folder||'Flights')+'/'+seed+'.js'
   waiting.add(seed)
   script.onerror=()=>{
     waiting.delete(seed)
     by('detailA').textContent='Round unavailable'
   }
   document.head.appendChild(script)
   return
 }
 records[0]=cache[seed][initial];records[1]=cache[seed][right]
 pick[0]=pick[1]=null
 end=Math.max(...records.map(r=>r.end))
 by('end').textContent=clock(end)
 by('chart').setAttribute('aria-valuemax',end)
 if(meta.street)streetLoaded()
 ready=true;table();seek(elapsed)
}
function switchTo(n,k){
 if(!meta.seeds.includes(n)||!meta.routes.slice(1).includes(k))return
 play(false)
 seed=n;right=k
 by('seed').value=n;by('route').value=k
 history.replaceState(null,'',location.href.split('#')[0]+'#'+[n,k,Math.round(elapsed),...(meta.street?streetHash():[])].join('/'))
 show()
}
function link(){
 const [n,k,t,peer]=location.hash.slice(1).split('/').map(Number)
 if(meta.street)streetLink(peer)
 elapsed=isFinite(t)&&t>=0?t:120
 switchTo(meta.seeds.includes(n)?n:meta.seeds[0],meta.routes.slice(1).includes(k)?k:meta.selected)
}
function manual(t){
 if(!ready||t==null)return
 play(false);seek(t)
 history.replaceState(null,'',location.href.split('#')[0]+'#'+[seed,right,Math.round(elapsed),...(meta.street?streetHash():[])].join('/'))
}
meta.seeds.forEach((n,i)=>by('seed').add(new Option(String(i+1).padStart(2,'0')+'   ·   '+n,n)))
meta.routes.slice(1).forEach(n=>by('route').add(new Option(routeName(n),n)))
by('seed').onchange=e=>switchTo(+e.target.value,right)
by('route').onchange=e=>switchTo(seed,+e.target.value)
by('play').onclick=()=>play(!active)
by('rate').onchange=e=>speed=parseInt(e.target.value,10)
by('back').onclick=()=>manual(elapsed-15)
by('fwd').onclick=()=>manual(elapsed+15)
by('action').onclick=()=>manual(nextShot())
by('trails').onclick=e=>{
 trails=!trails;e.target.textContent=trails?'Hide trails':'Show trails'
 e.target.setAttribute('aria-pressed',trails)
 paint()
}
by('finale').onclick=()=>manual(records[1].frames.find(f=>f[8].length===2)?.[0]??records[1].end-5)
document.querySelectorAll('button[data-t]').forEach(b=>b.onclick=()=>manual(Number(b.dataset.t)))
function scrub(e){
 const box=by('chart').getBoundingClientRect()
 manual((e.clientX-box.left)/box.width*end)
}
by('chart').onpointerdown=e=>{
 by('chart').setPointerCapture(e.pointerId);anchor=e.pointerId;scrub(e)
}
by('chart').onpointermove=e=>{if(e.pointerId===anchor)scrub(e)}
by('chart').onlostpointercapture=()=>anchor=null
;['a','b'].forEach((key,i)=>by(key).addEventListener('click',e=>{
 const box=by(key).getBoundingClientRect()
 let closest=22,id=null
 for(const [actor,x,y] of spots[i]){
    const d=Math.hypot(e.clientX-box.left-x,e.clientY-box.top-y)
    if(d<closest){closest=d;id=actor}
 }
 if(meta.street){streetPick(id);return}
 pick[i]=id===pick[i]?null:id;paint()
}))
addEventListener('keydown',e=>{
 if(!ready||e.altKey||e.ctrlKey||e.metaKey)return
 if(e.key!=='Escape'&&['SELECT','BUTTON','A'].includes(e.target.tagName))return
 const amount=e.shiftKey?15:1
 switch(e.key){
   case ' ':play(!active);break
   case 'Home':manual(0);break
   case 'End':manual(end);break
   case 'ArrowRight':manual(elapsed+amount);break
   case 'ArrowLeft':manual(elapsed-amount);break
   case 'Escape':if(meta.street)streetPick(null);else{pick[0]=pick[1]=null;paint()}break
   default:return
 }
 e.preventDefault()
})
document.addEventListener('visibilitychange',()=>{if(document.hidden)play(false)})
addEventListener('resize',paint)
addEventListener('hashchange',link)
document.fonts.ready.then(paint)
map.onload=paint;map.src='Island/Overview.webp'
link()
requestAnimationFrame(tick)
