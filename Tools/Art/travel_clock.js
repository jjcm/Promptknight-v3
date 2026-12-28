// A second clock for the current 44-take schema. Earlier productions
// retain their own battery of cameras, retry rules and training logs.
;(()=>{
  let mode='cBatch', readers=1, eye='noEye', body='noBody'
  const u=course, t=u.timing
  const fmt=x=>x>=60?clock(x):x.toFixed(1)+' s'
  const hand=u.delivery
  const local=Math.ceil(1+hand.new.slowest_s)
  set('courseLocal',fmt(local))
  set('courseHeadline','Sabin to locker · '+hand.new.median_s.toFixed(2)+' s median')
  set('courseReceipt','In '+hand.new.runs.length+' paired transfers of the same '+(hand.bytes/1e6).toFixed(1)+' MB skin, the median time to equip changed from '+hand.old.median_s.toFixed(2)+' s to '+hand.new.median_s.toFixed(2)+' s. The slowest new arrival took '+hand.new.slowest_s.toFixed(2)+' s.')
  const eyeTime={noEye:0,warmEye:u.eyeCost.warm,coldEye:u.eyeCost.cold+u.eyeCost.cpu}
  for(const id of Object.keys(eyeTime))$(id).onclick=()=>{eye=id;update()}
  set('warmCost','+'+fmt(eyeTime.warmEye))
  set('coldCost','+'+fmt(eyeTime.coldEye))
  set('eyeHint','A retained worker took '+fmt(u.eyeCost.warm)+' including eye tracking. A cold start took '+fmt(u.eyeCost.cold)+' plus '+fmt(u.eyeCost.cpu)+' for setup and tracking.')
  const bodyModes=['noBody','splitBody','pairedBody']
  for(const id of bodyModes)$(id).onclick=()=>{body=id;update()}
  function dispatch(lanes,times){
    const jobs=Array(lanes).fill(0)
    for(const sec of times)jobs[jobs.indexOf(Math.min(...jobs))]+=sec
    return Math.max(...jobs)
  }
  function retryCost(lanes,r){
    return r.other+($('courseCold').checked?r.start:0)+
        r.waves.reduce((v,w)=>v+dispatch(lanes,w.map(key=>r.service[key])),0)
  }
  const keys=['cReal','cPool','cBatch']
  const caption={cReal:'Recorded through export',cPool:'Estimate to equip · Sabin rates',cBatch:'Estimate to equip · B300'}
  const taps=[]
  for(const r of u.bursts) {
    const btn=document.createElement('button')
    btn.innerHTML=r.readers+(r.readers===1?' reader':' readers')+'<b>'+r.median.toFixed(1)+' s</b>'
    btn.onclick=()=>{readers=r.readers;update()}
    $('courseReaders').append(btn);taps.push(btn)
  }
  function update(){
    const actual=mode==='cReal', bank=mode==='cPool'
    keys.forEach(k=>$(k).setAttribute('aria-pressed',String(k===mode)))
    $('courseOptions').hidden=actual
    $('courseMeasured').hidden=!actual
    $('courseLaneRow').hidden=$('courseStepsRow').hidden=!bank
    const trial=bank && $('courseSteps').checked
    $('courseWide').hidden=!trial
    for(const id of Object.keys(eyeTime))$(id).setAttribute('aria-pressed',String(eye===id))
    $('courseHardware').hidden=bank
    const score=u.bursts.find(r=>r.readers===readers)
    taps.forEach((b,i)=>b.setAttribute('aria-pressed',String(u.bursts[i]===score)))
    set('courseVariance','Observed range of '+score.low.toFixed(2)+'–'+score.high.toFixed(2)+' seconds. '+(actual?'The original run read each film as it arrived.':'The estimate uses the median of the three runs.'))
    const lanes=+$('courseLane').value
    const speed=bank?1:+$('courseSpeed').value
    const extra=+$('courseExtra').value
    const batch=dispatch(lanes,trial?u.trialTimes:u.clipTimes)
    const videos=bank?batch:+$('courseVideo').value
    $('bodyStart').hidden=body==='noBody'
    if(body==='noBody')$('courseCold').checked=false
    for(const id of bodyModes)$(id).setAttribute('aria-pressed',String(body===id))
    const costs={noBody:0,splitBody:retryCost(lanes,u.bodyCost.split),pairedBody:retryCost(lanes,u.bodyCost.paired)}
    set('splitCost','+'+fmt(costs.splitBody))
    set('pairedCost','+'+fmt(costs.pairedBody))
    set('bodyHint','Grouping the hammer with movement saves an estimated '+fmt(costs.splitBody-costs.pairedBody)+' here. Both schedules include the second right strafe.')
    set('courseVideoValue',fmt(videos))
    set('courseSpeedValue',speed.toFixed(1)+'×')
    set('courseLaneValue',lanes+' · '+fmt(batch))
    set('courseExtraValue',fmt(extra))
    const design=$('courseSketch').checked?10+u.sketch/speed+u.rank:t.design
    const mesh=t.sculpt-u.mesh+u.mesh/speed
    const training=t.labels+t.training-u.teach+u.teach/speed
    const stages=actual?[
        ['Queue and design',t.design+t.waiting],['Sculpt and rig',t.sculpt],['Labels and reader',t.labels+t.training],
        ['All video work',t.filming],['Face and review',t.review],['Polish and pack',t.polish+t.export]
    ]:[
        ['Brief and design',design],['Sculpt and rig',mesh],['Labels and reader',training,training<videos],
        [trial?'44 two-step films':'All 44 videos',videos,videos<=training],['Track and fit',score.median],
        ['Face and review',t.review],['Polish and pack',t.polish+t.export],['Deliver and equip',$('coursePickup').checked?local:15]
    ]
    if(trial&&costs[body])stages.splice(6,0,['Motion retries',costs[body]])
    if(trial&&eyeTime[eye])stages.splice(6,0,['Wider eye shot',eyeTime[eye]])
    if(!actual&&extra)stages.unshift(['Queue and retry',extra])
    const total=actual?u.total:stages.reduce((s,[,n,overlay])=>s+(overlay?0:n),0)
    set('courseClock',clock(total))
    set('courseWhich',caption[mode])
    set('courseBudget',clock(Math.abs(600-total))+(total<=600?' left':' over'))
    $('courseBudget').className=total<=600?'green':'red'
    set('courseLive','Estimate to equip · '+clock(total)+' · '+$('courseBudget').textContent)
    $('courseLive').className=$('courseBudget').className
    const root=$('courseRows'), max=Math.max(...stages.map(r=>r[1]))
    root.replaceChildren()
    for(const [name,value,overlap] of stages){
      const row=document.createElement('div')
      row.className='minirow'
      const style=overlap?'other':max===value?'choice':''
      row.innerHTML='<span>'+name+'</span><i><em class="'+style+'" style="width:'+Math.max(1,100*value/max)+'%"></em></i><b>'+fmt(value)+'</b>'
      root.append(row)
    }
    const gate=videos>training?'filming':'reader training'
    set('courseBound',actual?'The renders took '+clock(u.original)+' in total. The filming stage includes model setup and handoffs.':
        'Purple overlaps the other branch. The next step waits for '+gate+'. Both branches are ready after '+clock(Math.max(training,videos))+'.'+(trial?' The first pass keeps four-step processing times. Selected retries add their own review time.':''))
  }
  keys.forEach(k=>$(k).onclick=()=>{mode=k;update()})
  document.querySelectorAll('#courseOptions input').forEach(input=>input.oninput=update)
  function openSchedule(){
    if(location.hash==='#retries'){
      mode='cPool';body='pairedBody';eye='noEye';readers=1
      $('courseLane').value=8
      $('courseSteps').checked=$('courseSketch').checked=true
      $('courseCold').checked=$('coursePickup').checked=false
      $('courseExtra').value=0
    }
    update()
  }
  window.addEventListener('hashchange',openSchedule)
  openSchedule()
})()
