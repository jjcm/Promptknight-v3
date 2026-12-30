(() => {
  const btn=document.getElementById('copy')
  btn.addEventListener('click',async()=>{
    const block=document.getElementById('command')
    try {
      await navigator.clipboard.writeText(block.textContent)
      btn.textContent='Copied'
    } catch {
      const selection=window.getSelection()
      selection.removeAllRanges()
      const target=document.createRange()
      target.selectNodeContents(block)
      selection.addRange(target)
      btn.textContent='Selected'
    }
    setTimeout(()=>{btn.textContent='Copy'},1800)
  })
  // Deferred scripts execute in order. A missing model should leave
  // its own movie available while the other viewer stays interactive.
  for(const id of ['porter','manta']){
    const root=document.getElementById(id)
    if(root.dataset.started)continue
    if(window.rigMissing)window.rigMissing(id)
    else{
      root.dataset.state='fallback'
      root.querySelector('.alternate').controls=true
      for(const button of root.querySelectorAll('[data-replay]'))button.hidden=true
      if(id==='manta')document.getElementById('pair').controls=true
    }
  }
  const tabs=document.querySelector('#grip [role="tablist"]')
  if(tabs){
    const choices=[...tabs.querySelectorAll('[role="tab"]')]
    const panels=choices.map(tab=>document.getElementById(tab.getAttribute('aria-controls')))
    const select=(index,focus=false)=>{
      for(const [i,panel] of panels.entries()){
        const active=i===index
        panel.hidden=!active
        panel.setAttribute('role','tabpanel')
        panel.setAttribute('aria-labelledby',choices[i].id)
        if(!active)panel.querySelector('video').pause()
        choices[i].setAttribute('aria-selected',String(active))
        choices[i].tabIndex=active?0:-1
      }
      if(focus){
        choices[index].focus({preventScroll:true})
        try{history.replaceState(history.state,'','#'+panels[index].id)}catch{}
      }
    }
    const readHash=()=>{
      const index=panels.findIndex(el=>'#'+el.id===location.hash)
      select(Math.max(0,index))
      if(index>=0)tabs.closest('section').scrollIntoView({behavior:'instant'})
    }
    choices.forEach((tab,i)=>{
      tab.addEventListener('click',()=>select(i,true))
      tab.addEventListener('keydown',evt=>{
        const at={ArrowLeft:(i+choices.length-1)%choices.length,ArrowRight:(i+1)%choices.length,
          Home:0,End:choices.length-1}[evt.key]
        if(typeof at!=='number')return
        evt.preventDefault()
        select(at,true)
      })
    })
    tabs.hidden=false
    readHash()
    window.addEventListener('hashchange',()=>{
      if(location.hash==='#grip'||panels.some(el=>'#'+el.id===location.hash))readHash()
    })
  }
  for(const bar of document.querySelectorAll('.swings .timeline[data-fps]')){
    const video=bar.parentElement.querySelector('video')
    const slider=bar.querySelector('input')
    const play=bar.querySelector('.transport')
    const label=play.getAttribute('aria-label').slice(5)
    const number=bar.querySelector('.frame')
    const fps=Number(bar.dataset.fps)
    const start=Number(bar.dataset.start||0)
    const end=Number(slider.max)
    const digits=String(end+1).length
    let animation=0,pending=null
    const update=()=>{
      const f=pending??Math.min(end,Math.floor(video.currentTime*fps+.001))
      slider.value=f
      slider.style.setProperty('--at',100*f/end+'%')
      slider.setAttribute('aria-valuetext',start?'Tick '+(f+start):'Frame '+(f+1)+' of '+(end+1))
      number.textContent=start?'Tick '+(f+start):String(f+1).padStart(digits,'0')+' / '+(end+1)
    }
    const tick=()=>{
      update()
      if(!video.paused)animation=requestAnimationFrame(tick)
    }
    const state=()=>{
      cancelAnimationFrame(animation)
      bar.classList.toggle('playing',!video.paused)
      play.setAttribute('aria-label',(video.paused?'Play ':'Pause ')+label)
      tick()
    }
    const move=()=>{
      if(pending!==null&&video.readyState>=1){
        video.currentTime=(pending+.35)/fps
        pending=null
      }
      update()
    }
    const seek=f=>{
      video.pause()
      pending=f
      if(video.readyState===0)video.preload='auto'
      move()
    }
    const fallback=()=>{
      cancelAnimationFrame(animation)
      bar.hidden=true
      video.controls=true
    }
    video.addEventListener('play',state)
    video.addEventListener('pause',state)
    video.addEventListener('loadedmetadata',move)
    video.addEventListener('seeked',update)
    video.addEventListener('error',fallback)
    play.addEventListener('click',()=>{
      if(video.paused){
        video.play().catch(e=>{if(e.name!=='AbortError')fallback()})
      }else video.pause()
    })
    slider.addEventListener('input',()=>seek(Number(slider.value)))
    bar.querySelector('.jump').addEventListener('click',()=>{
      seek(Number(bar.dataset.mark))
      slider.focus({preventScroll:true})
    })
    if(!video.error){
      state()
      video.controls=false
      bar.hidden=false
    }
  }
  if(!matchMedia('(prefers-reduced-motion: reduce)').matches && 'IntersectionObserver' in window){
    for(const clip of document.querySelectorAll('.swings video')){
      let follow=true
      const stop=()=>{follow=false;observe.disconnect()}
      const observe=new IntersectionObserver(([event])=>{
        if(!follow)return
        if(event.isIntersecting)clip.play().catch(stop)
        else clip.pause()
      },{threshold:.3})
      observe.observe(clip)
      for(const key of ['pointerdown','keydown','click','input'])
        clip.parentElement.addEventListener(key,stop,{capture:true,once:true})
    }
  }
})()
