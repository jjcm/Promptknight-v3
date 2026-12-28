// Matching frame numbers correspond to the same clip phase on both rigs.
function readerScreen(studies){
 const film=$('gripMovie'),range=$('gripRuler'),buttons=[...$('gripCast').querySelectorAll('button')]
 let data,shot,frame=0,active=false,queued=false,token=0
 const cm=v=>v.toFixed(2)+' cm'
 const mark=(el,status)=>el.setAttribute('aria-pressed',String(status))
 function updateFrame(index){
   frame=Math.max(0,Math.min(shot.frames-1,index))
   range.value=frame
   const [r,l]=shot.track[frame]
   set('gripNow',(l>r?'Left':'Right')+' claw · '+cm(Math.max(r,l)))
   set('gripPosition','Frame '+(frame+1)+' / '+shot.frames)
   range.setAttribute('aria-valuetext','Frame '+(frame+1)+', maximum shift '+cm(Math.max(r,l)))
   $('gripCursor').setAttribute('d','M '+1000*frame/(shot.frames-1)+' 0 V68')
 }
 function go(index){
   updateFrame(index)
   if(film.readyState>=1)film.currentTime=(shot.frame+frame+.18)/60
   else queued=true
 }
 function stop(){
   token++
   active=false
   film.pause()
   set('gripPlay','Play')
 }
 function tick(version){
   if(!active||version!==token)return
   const here=Math.floor(film.currentTime*60+.001)-shot.frame
   if(here>=shot.frames||film.ended){
     go(0)
     if(film.paused)film.play().catch(stop)
   }else if(here>=0)updateFrame(here)
   requestAnimationFrame(()=>tick(version))
 }
 function toggle(){
   if(active){stop();go(frame);return}
   if(frame===shot.frames-1)go(0)
   active=true
   film.playbackRate=Number($('gripSpeed').value)
   set('gripPlay','Pause')
   const version=++token
   film.play().then(()=>tick(version)).catch(()=>{if(version===token)stop()})
 }
 function select(index){
   stop()
   shot=data.shots[index]
   for(const [i,b]of [...$('gripShots').children].entries())mark(b,i===index)
   range.max=shot.frames-1
   const scale=62/Math.max(shot.peak,1)
   const coords=shot.track.map(([r,l],i)=>[1000*i/(shot.frames-1),66-Math.max(r,l)*scale].join(' ')).join(' L ')
   $('gripLine').setAttribute('d','M '+coords)
   $('gripUnder').setAttribute('d','M 0 68 L '+coords+' L 1000 68 Z')
   $('gripPin').setAttribute('d','M '+1000*shot.crest/(shot.frames-1)+' 0 V68')
   set('gripJump','Peak · '+cm(shot.peak))
   set('gripNote',shot.title+' · The median difference across both claws is '+cm(shot.median)+'. The '+(shot.side==='L'?'left':'right')+' claw differs most at frame '+(shot.crest+1)+'.')
   go(shot.crest)
 }
 function loadBody(index){
   stop()
   data=studies[index]
   const a=data.design.reference,b=data.design.trial
   buttons.forEach((v,i)=>mark(v,i===index))
   set('gripSaving',Math.round(a.elapsed-b.elapsed)+' s saved in training')
   set('gripReference',a.passes+' passes · '+clock(a.elapsed))
   set('gripTrial',b.passes+' passes · '+clock(b.elapsed))
   $('gripFile').href='Validation/Timing/Readers/'+data.tag+'.json'
   if(film.getAttribute('src')!==data.file){
     queued=false
     film.src=data.file
     film.load()
   }
   select(index)
 }
 buttons.forEach((b,j)=>b.onclick=()=>loadBody(j))
 studies[0].shots.forEach((v,j)=>{
   const b=document.createElement('button')
   b.type='button';b.textContent=v.title;b.onclick=()=>select(j)
   $('gripShots').append(b)
 })
 film.addEventListener('loadedmetadata',()=>{if(queued){queued=false;go(frame)}})
 film.addEventListener('click',toggle)
 film.addEventListener('error',stop)
 film.addEventListener('pause',()=>{if(active&&!film.ended&&film.readyState>=2)stop()})
 $('gripSpeed').onchange=()=>film.playbackRate=Number($('gripSpeed').value)
 $('gripPlay').onclick=toggle
 range.oninput=()=>{stop();go(Number(range.value))}
 $('gripPrev').onclick=()=>{stop();go((frame+shot.frames-1)%shot.frames)}
 $('gripNext').onclick=()=>{stop();go((frame+1)%shot.frames)}
 $('gripJump').onclick=()=>{stop();go(shot.crest)}
 document.addEventListener('visibilitychange',()=>{if(document.hidden)stop()})
 loadBody(0)
}
readerScreen(grips)
