// Each map follows the same bot ID, assigned a chest before landing. The side
// markers come from recorded camera-independent server coordinates.
let person=0
function streetLink(id){
 person=Number.isInteger(id)&&id>0&&id<field?id:0
 by('focus').value=person
}
function streetHash(){return person?[person]:[]}
function streetPick(id){
 streetLink(id===person?0:id)
 manual(elapsed)
}
function streetLoaded(){
 by('focus').value=person
}
const lots=window.streets.map(([kind,...points])=>{
 const xs=points.filter((_,i)=>i%2===0),ys=points.filter((_,i)=>i%2)
 return {kind,points,x0:Math.min(...xs),y0:Math.min(...ys),x1:Math.max(...xs),y1:Math.max(...ys)}
})
for(let i=1;i<field;i++)by('focus').add(new Option('Bot '+String(i).padStart(2,'0'),i))
by('focus').onchange=e=>streetPick(+e.target.value)
function streetPanel(c,w,h,run,fs,i,a,b,q,side,done){
 if(!person||done)return false
 const plan=run.intents[person], suffix=side?'B':'A'
 const focus=a.index[person],goal=plan.chest,door=plan.door
 const j=focus?i:Math.max(0,fs.findIndex(f=>!f.index[person])-1)
 const lastKnown=focus||fs[j].index[person]
 const future=b.index[person]||lastKnown
 const k=clamp((elapsed-plan.touch-8)/14,0,1),ease=k*k*(3-2*k)
 const at=(p,r,t)=>p+(r-p)*t
 const width=clamp(Math.hypot(goal[0]-door[0],goal[1]-door[1])*2.9,1100,1860)
 const ctr=axis=>at((goal[axis]+door[axis])/2,at(lastKnown[axis+1],future[axis+1],q),ease)
 const left=ctr(0)-width/2,top=ctr(1)-width/2,zoom=w/width
 const x=dx=>(dx-left)*zoom,y=dy=>(dy-top)*zoom
 const meet=(p,r,off)=>at(p[off],r[off],q)
 const shown=(u,v,border=12)=>u>=-border&&v>=-border&&u<=w+border&&v<=h+border
 c.fillStyle='#11283a';c.fillRect(0,0,w,h)
 c.drawImage(map,x(0),y(0),scale*zoom,scale*zoom)
 c.fillStyle='#081d2caa';c.fillRect(0,0,w,h)
 c.lineWidth=1;c.strokeStyle='#afdfed18'
 c.beginPath()
 for(let t=Math.ceil(left/100)*100;t<left+width;t+=100){c.moveTo(x(t),0);c.lineTo(x(t),h)}
 for(let t=Math.ceil(top/100)*100;t<top+width;t+=100){c.moveTo(0,y(t));c.lineTo(w,y(t))}
 c.stroke()
 const sx=x(meet(a,b,2)),sy=y(meet(a,b,3)),sr=meet(a,b,4)*zoom
 c.beginPath();c.rect(0,0,w,h);c.moveTo(sx+sr,sy);c.arc(sx,sy,sr,0,2*Math.PI)
 c.fillStyle='#46196170';c.fill('evenodd');ring(c,sx,sy,sr,null,'#d8b4ff',2)
 c.lineJoin='round'
 for(const part of lots){
   if(part.x1<left||part.x0>left+width||part.y1<top||part.y0>top+width)continue
   const p=part.points
   c.beginPath();c.moveTo(x(p[0]),y(p[1]))
   for(let n=2;n<p.length;n+=2)c.lineTo(x(p[n]),y(p[n+1]))
   c.closePath()
   c.fillStyle=['#8299a6','#a1adb5','#69b9d0','#3d5969','#536976','#708889','#627e90'][part.kind]
   c.strokeStyle='#c0deeb99';c.lineWidth=.7;c.fill();c.stroke()
 }
 const gx=x(goal[0]),gy=y(goal[1]),ux=x(door[0]),uy=y(door[1])
 c.lineWidth=1.8;c.strokeStyle='#fffce7';c.setLineDash([3,5])
 c.beginPath();c.moveTo(ux,uy);c.lineTo(gx,gy);c.stroke();c.setLineDash([])
 ring(c,ux,uy,6,'#10273990','#fffce7',1.5)
 c.fillStyle=yellow;c.strokeStyle='#182733';c.lineWidth=2
 c.fillRect(gx-6,gy-5,12,10);c.strokeRect(gx-6,gy-5,12,10)
 c.fillStyle='#182733';c.fillRect(gx-5,gy-1,10,1.5);c.fillRect(gx-1,gy-1,2,3)
 const points=[],drawPath=(id,u,v,length,ink,size)=>{
   c.beginPath();c.moveTo(u,v)
   for(let n=i;n>=Math.max(i-length,0);n--){
      const prev=fs[n].index[id]
      if(prev)c.lineTo(x(prev[1]),y(prev[2]))
   }
   c.strokeStyle=ink;c.lineWidth=size;c.stroke()
 }
 for(const p of a[8]){
   const r=b.index[p[0]]||p,u=x(meet(p,r,1)),v=y(meet(p,r,2))
   if(!shown(u,v,25))continue
   points.push([p[0],u,v,p])
   if(trails&&p[0]!==person)drawPath(p[0],u,v,7,'#ffffff92',1.8)
 }
 if(trails){
    const u=x(meet(lastKnown,future,1)),v=y(meet(lastKnown,future,2))
    drawPath(person,u,v,Math.max(12,i),tint[side],w<250?2:3)
 }
 points.sort(([l],[r])=>(l===person)-(r===person))
 spots[side]=[]
 for(const [id,u,v,p] of points){
    const target=id===person,radius=(w<260?3.7:5)*(target?1.4:1)
    if(p[4]&2)ring(c,u,v,radius+7,'#ff82437b',fire,2)
    if(target)ring(c,u,v,radius+5,null,tint[side],2)
    if(id===0){
       c.fillStyle=yellow;c.save();c.translate(u,v);c.rotate(Math.PI/4)
       c.fillRect(-radius,-radius,2*radius,2*radius);c.restore()
    }else ring(c,u,v,radius,target?tint[side]:'#fff','#00172c',1.8)
    spots[side].push([id,u,v])
 }
 if(!focus&&shown(x(lastKnown[1]),y(lastKnown[2]))){
   const u=x(lastKnown[1]),v=y(lastKnown[2])
   c.lineWidth=3;c.strokeStyle='#ff9987';c.beginPath()
   c.moveTo(u-6,v-6);c.lineTo(u+6,v+6);c.moveTo(u-6,v+6);c.lineTo(u+6,v-6);c.stroke()
 }
 const item=!focus?'Out':focus[4]&1?'Gliding':focus[3]===-1?'Hammer':tools[focus[3]]
 const timing=plan.gun!=null&&elapsed>=plan.touch+plan.gun?' · Gun in '+plan.gun.toFixed(1)+'s':''
 by('alive'+suffix).textContent=a[8].length
 by('detail'+suffix).textContent='Bot '+String(person).padStart(2,'0')+' · '+item+timing
 return true
}
