// All clocks here come from the completed trial. The estimates for the
// other characters are intentionally kept out of this comparison.
function spikeComparison(batch) {
  const {latestSeconds:last,selected,pieces,fps}=batch
  const cards=Object.entries(batch.takes).map(([name,clock],i)=>{
    const tile=document.createElement('span')
    tile.title=labelCase(name)+' · '+clock.downloaded.toFixed(2)+' s'
    tile.textContent=String(i+1).padStart(2,'0')
    $('sTiles').append(tile)
    return {clock,tile}
  })
  const time=$('sRange')
  time.max=(Math.ceil(last.downloaded*100)/100).toFixed(2)
  time.value=Number(last.done).toFixed(2)
  function scrub(){
    const t=+time.value
    let completed=0,downloaded=0
    cards.forEach(({clock,tile})=>{
      const done=t>=clock.done, here=t>=clock.downloaded
      tile.dataset.state=here?'2':done?'1':'0'
      completed+=Number(done)
      downloaded+=Number(here)
    })
    set('sTime',t.toFixed(2)+' s')
    const text=[cards.length-completed+' pending',completed-downloaded+' downloading',downloaded+' received']
    $('sStatus').replaceChildren(...text.map(v=>Object.assign(document.createElement('span'),{textContent:v})))
    time.setAttribute('aria-valuetext', t.toFixed(2)+' seconds, '+text.join(', '))
  }
  time.addEventListener('input',scrub)
  scrub()
  set('sElapsed',last.downloaded.toFixed(2)+' s')
  const stats=[[last.ack.toFixed(2)+' s','All accepted'],[last.done.toFixed(2)+' s','All finished'],['$'+batch.nominalUSD.toFixed(2),'Estimated cost']]
  for(const [n,k] of stats){
    const p=document.createElement('span')
    p.append(Object.assign(document.createElement('b'),{textContent:n}),k)
    $('sStats').append(p)
  }
  const film=$('sFilm')
  const buttons=pieces.map((ch,i)=>{
    const b=document.createElement('button')
    b.textContent=ch.title
    b.type='button'
    b.addEventListener('click',()=>{
      film.currentTime=ch.start/fps+.005
      highlight(i)
      film.play().catch(()=>{})
    })
    $('sStep').append(b)
    return b
  })
  function highlight(which){
    buttons.forEach((b,i)=>b.setAttribute('aria-pressed',String(which===i)))
  }
  film.addEventListener('timeupdate',()=>highlight(pieces.filter(k=>k.start<=film.currentTime*fps+.01).length-1))
  highlight(0)
  const a=selected.original,b=selected.trial
  set('sRead','Both versions exported '+b.tracks+' tracks. Sabin’s local films on the left needed one retake. The fal set on the right passed on the first batch.')
  set('sFit','Median weighted tracking error was '+a.weightedMedianPx.toFixed(2)+' px on the left and '+b.weightedMedianPx.toFixed(2)+' px on the right. The measurement covers camera alignment. Check the grip and contact in motion.')
  const post=Object.values(batch.postSeconds).reduce((s,x)=>s+x,0)
  set('sBudget','The parallel films plus '+post.toFixed(2)+' s of work on Sabin took '+batch.activeSeconds.toFixed(2)+' s of active processing. This starts with a rigged character and a trained tracker. Design, sculpting, rigging, transfer to Sabin, GPU waits and equipping the skin take additional time.')
}
spikeComparison(spike)
