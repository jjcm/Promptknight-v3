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
  const grip=document.querySelector('.swings video')
  let auto=!matchMedia('(prefers-reduced-motion: reduce)').matches
  if(auto){
    const observe=new IntersectionObserver(([event])=>{
      if(!auto)return
      if(event.isIntersecting)grip.play().catch(()=>{auto=false})
      else grip.pause()
    },{threshold:.3})
    observe.observe(grip)
    for(const key of ['pointerdown','keydown'])grip.addEventListener(key,()=>{auto=false;observe.disconnect()})
  }
})()
