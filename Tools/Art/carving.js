'use strict'
const $=id=>document.getElementById(id)
const stage=$('stage'), strip=$('strip'), sites=$('sites')
const pad=i=>String(i).padStart(2,'0')
const cap=(n,limit=1)=>Math.max(0,Math.min(limit,n))
let site=-1, shot=-1, cut=50, zoom=1, x=0, y=0, request=0, drag=null
const images=()=>[$('a'),$('b')]

function divide(value){
  cut=cap(value,100)
  stage.style.setProperty('--cut',cut+'%')
  stage.setAttribute('aria-valuenow',Math.round(cut))
  stage.setAttribute('aria-valuetext',Math.round(cut)+'% before, '+Math.round(100-cut)+'% after')
  $('before').hidden=cut<22
  $('after').hidden=cut>78
  $('edge').hidden=cut<=0||cut>=100
  for (const b of document.querySelectorAll('[data-cut]')){
    b.setAttribute('aria-pressed',+b.dataset.cut===50 ? cut>0&&cut<100 : cut===+b.dataset.cut)
  }
}
function move(){
  x=cap(x,zoom-1)
  y=cap(y,zoom-1)
  for (const image of images())image.style.transform='translate('+(-x*100)+'%,'+(-y*100)+'%) scale('+zoom+')'
}
function scale(value,px=.5,py=.5){
  const last=zoom
  zoom=value
  x=(x+px)*zoom/last-px
  y=(y+py)*zoom/last-py
  move()
  for(const b of document.querySelectorAll('[data-scale]'))b.setAttribute('aria-pressed',+b.dataset.scale===zoom)
  $('hint').textContent=zoom===1?'Drag the divider or press ← →':'Drag the image to pan or the line to compare'
  stage.style.cursor=zoom===1?'ew-resize':'grab'
  $('edge').style.cursor='ew-resize'
}
function expand(full){
  document.body.classList.toggle('theatre',full)
  $('focus').setAttribute('aria-pressed',full)
  $('focus').textContent=full?'Close':'Expand'
  if(full)stage.focus({preventScroll:true})
}
function stat(name,old,now){
  const box=document.createElement('div')
  const label=document.createElement('b')
  label.textContent=name
  const value=document.createElement('span')
  const arrow=document.createElement('em')
  arrow.textContent=' → '
  value.append(old.toLocaleString('en-US'),arrow,now.toLocaleString('en-US'))
  box.append(label,value)
  $('stats').append(box)
}
function build(group){
  $('place').textContent=group.name
  $('sequence').textContent='Island carvings  /  '+pad(site+1)+' of '+pad(atlas.length)
  sites.value=String(site)
  $('caption').textContent=group.notes
  strip.replaceChildren()
  group.views.forEach(([code,name],i)=>{
    const tile=document.createElement('button')
    const image=new Image()
    image.src='Carving/'+code+'.webp'
    image.alt=''
    const span=document.createElement('span')
    span.textContent=name
    tile.append(image,span)
    tile.onclick=()=>choose(site,i)
    strip.append(tile)
  })
  $('stats').replaceChildren()
  $('stats').hidden=group.geometry.length!==2
  if(group.geometry.length===2){
    const [a,b]=group.geometry
    stat('Triangles',a[0],b[0])
    stat('Edges flagged',a[1],b[1])
  }
}
async function choose(group,index,record=true){
  const next=(group+atlas.length)%atlas.length
  const subject=atlas[next]
  const total=subject.views.length
  if(site!==next){site=next;build(subject)}
  shot=(index+total)%total
  const [code,title]=subject.views[shot]
  if(record && location.hash!=='#'+code)history.replaceState(null,'','#'+code)
  $('count').textContent=pad(shot+1)+' / '+pad(total)
  $('title').textContent=title
  document.title=subject.name+' · '+title+' | PromptKnight'
  Array.from(strip.children).forEach((tile,i)=>tile.setAttribute('aria-current',shot===i))
  const selected=strip.children[shot]
  const a=selected.getBoundingClientRect(),b=strip.getBoundingClientRect()
  if(a.left<b.left||a.right>b.right)strip.scrollLeft+=a.left-b.left-(b.width-a.width)/2
  if(a.top<b.top||a.bottom>b.bottom)strip.scrollTop+=a.top-b.top-(b.height-a.height)/2
  scale(1)
  const token=++request
  stage.className='busy'
  stage.setAttribute('aria-label',subject.name+', '+title+' · portion of earlier view visible')
  try{
    const pair=await Promise.all(['a','b'].map(async side=>{
      const picture=new Image()
      picture.id=side
      picture.alt=''
      picture.draggable=false
      picture.src='Carving/'+code+'-'+side+'.webp'
      await picture.decode()
      return picture
    }))
    if(token!==request)return
    images().forEach((image,i)=>image.replaceWith(pair[i]))
    move()
    stage.className=''
  }catch(error){
    if(token===request)stage.className='failed'
  }
}
function jump(){
  const id=location.hash.slice(1)
  for (const [i,g] of atlas.entries()){
    const j=g.views.findIndex(([key])=>key===id)
    if(j>=0){choose(i,j,false);return}
  }
  choose(0,0,false)
}
function coordinate(event){
  const box=stage.getBoundingClientRect()
  return [(event.clientX-box.left)/box.width,(event.clientY-box.top)/box.height,box.width]
}
stage.addEventListener('pointerdown',e=>{
  if(!e.isPrimary||e.button!==0)return
  e.preventDefault()
  stage.focus({preventScroll:true})
  stage.setPointerCapture(e.pointerId)
  const [u,v,w]=coordinate(e)
  const pan=zoom>1&&Math.abs(u-cut/100)*w>30
  drag={u,v,x,y,pan,id:e.pointerId}
  if(!pan)divide(u*100)
})
stage.addEventListener('pointermove',e=>{
  if(!drag||drag.id!==e.pointerId)return
  const [u,v]=coordinate(e)
  if(drag.pan){
    x=drag.x+drag.u-u
    y=drag.y+drag.v-v
    move()
  }else divide(u*100)
})
for(const k of ['pointerup','pointercancel','lostpointercapture'])stage.addEventListener(k,e=>{
  if(drag&&drag.id===e.pointerId)drag=null
})
stage.addEventListener('dblclick',e=>{
  const [u,v]=coordinate(e)
  scale(zoom===1?2:1,u,v)
})
document.addEventListener('keydown',e=>{
  if(e.key==='Escape')expand(false)
  if(e.altKey||e.metaKey||e.ctrlKey||e.target===sites)return
  const d=e.shiftKey?1:5
  switch(e.key){
    case 'ArrowLeft':divide(cut-d);break
    case 'ArrowRight':divide(cut+d);break
    case 'Home':divide(0);break
    case 'End':divide(100);break
    case 'ArrowUp':choose(site,shot-1);break
    case 'ArrowDown':choose(site,shot+1);break
    case '1':case '2':case '3':scale(+e.key);break
    default:return
  }
  e.preventDefault()
})
for(const b of document.querySelectorAll('[data-cut]'))b.onclick=()=>divide(+b.dataset.cut)
for(const b of document.querySelectorAll('[data-scale]'))b.onclick=()=>scale(+b.dataset.scale)
function collection(g) {
  if(g.kind===-3) return 'Equipment'
  if(g.kind===-4) return 'Along the trails'
  if(g.kind===-5) return 'At the shore'
  if(g.kind===-2||g.kind>=20&&g.kind<30) return 'Camps'
  if(g.kind>=50) return 'Landmarks'
  if(g.kind>=40||g.kind===8||g.kind===9) return 'Forts'
  if(g.kind>=30) return 'Public buildings'
  if(g.kind>=10) return 'Districts'
  return 'Homes'
}
const sections=new Map()
atlas.forEach((g,i)=>{
  const name=collection(g)
  if(!sections.has(name)){
    const block=document.createElement('optgroup')
    block.label=name
    sections.set(name,block)
    sites.append(block)
  }
  sections.get(name).append(new Option(g.name,i))
})
sites.onchange=()=>{choose(Number(sites.value),0);stage.focus({preventScroll:true})}
$('prev').onclick=()=>choose(site-1,0)
$('next').onclick=()=>choose(site+1,0)
$('focus').onclick=()=>expand(!document.body.classList.contains('theatre'))
window.addEventListener('hashchange',jump)
jump()
divide(50)
