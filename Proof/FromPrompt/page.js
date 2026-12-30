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
  const stride=document.querySelector('#stride video')
  if(stride){
    const bar=document.querySelector('#stride .timeline')
    const slider=bar.querySelector('input')
    const play=bar.querySelector('.transport')
    const number=bar.querySelector('.frame')
    const fps=24
    const end=Number(slider.max)
    let animation=0
    const update=()=>{
      const f=Math.min(end,Math.floor(stride.currentTime*fps+.001))
      slider.value=f
      slider.style.setProperty('--at',100*f/end+'%')
      slider.setAttribute('aria-valuetext','Frame '+(f+1)+' of '+(end+1))
      number.textContent=String(f+1).padStart(2,'0')+' / '+(end+1)
    }
    const tick=()=>{
      update()
      if(!stride.paused)animation=requestAnimationFrame(tick)
    }
    const state=()=>{
      cancelAnimationFrame(animation)
      bar.classList.toggle('playing',!stride.paused)
      play.setAttribute('aria-label',stride.paused?'Play stride':'Pause stride')
      tick()
    }
    const seek=f=>{
      stride.pause()
      stride.currentTime=(f+.35)/fps
      update()
    }
    const fallback=()=>{
      bar.hidden=true
      stride.controls=true
    }
    stride.addEventListener('play',state)
    stride.addEventListener('pause',state)
    stride.addEventListener('seeked',update)
    stride.addEventListener('error',fallback)
    play.addEventListener('click',()=>{
      if(stride.paused)stride.play().catch(fallback)
      else stride.pause()
    })
    slider.addEventListener('input',()=>seek(Number(slider.value)))
    bar.querySelector('.jump').addEventListener('click',()=>{
      seek(31)
      slider.focus({preventScroll:true})
    })
    if(!stride.error){
      state()
      stride.controls=false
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
