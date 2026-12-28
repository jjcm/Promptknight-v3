// A discrete-event projection. The input log always stays separate from
// scenario assumptions so that a forecast can never appear as a measurement.
const Timing = (() => {
  const sum = values => values.reduce((a,b)=>a+b,0)
  const median = values => {
    const s=values.slice().sort((a,b)=>a-b)
    return (s[Math.floor(s.length/2)]+s[Math.ceil(s.length/2)-1])/2
  }
  function schedule(takes,count) {
    if(!Number.isInteger(count)||count<1||count>64) throw RangeError('Invalid pool size')
    const end=Array(count).fill(0), jobs=[]
    for(const t of takes){
      if(!(t.seconds>0)) throw RangeError('Invalid take duration')
      const lane=end.indexOf(Math.min(...end))
      const start=end[lane]
      end[lane]+=t.seconds
      jobs.push({...t,lane,start,end:end[lane]})
    }
    return {jobs,elapsed:Math.max(...end),busy:sum(end),end}
  }
  function original(run){
    let start=0
    const rows=[]
    for(const [key,label] of [
      ['waiting','Queue'],['design','Draw & select'],['build','Sculpt & fit'],
      ['teach','Train reader'],['capture','Film takes'],['solve','Fit & review'],['finish','Polish & export']]){
      if(run[key]>.05) rows.push({key,label,start,duration:run[key]})
      start+=run[key]
    }
    return {rows,total:run.total,margin:null,measured:true,gate:'capture',
      video:run.capture,teacher:run.teach,retries:run.takes.length-run.first}
  }
  function project(run,replays,options) {
    const {mode,workers,delay,retake,extraShape}=options
    if(mode==='solo')return original(run)
    const batch=mode==='batch'
    const factor=batch?options.speed:1
    const takes=run.takes.slice(0,run.first)
    if(options.tool) takes.push({shot:'swing',seconds:median(takes.filter(t=>!t.face).map(t=>t.seconds))})
    const rows=[]
    const add=(key,label,start,duration)=>{
      if(duration<0||!Number.isFinite(duration+start))throw Error('Invalid stage duration')
      if(duration>.01) rows.push({key,label,start,duration})
      return start+duration
    }
    // Parallel designs still need a shared brief and a final ranking.
    let t=add('waiting','Admission queue',0,delay)
    const design=10+Math.max(...run.plates)/factor
    t=add('design','Draw & select',t,design)
    // The skill reports reconstruction and lighting separately. Allow 24s
    // for the successful bind and facial check, with warm vision models.
    const work=run.attempts.map(a=>((a.inferenceAndBake??a.seconds)+(a.lighting??0))/factor)
    const waves=[]
    for(let i=0;i<=run.chosen;i+=2)waves.push(Math.max(...work.slice(i,i+2))+24)
    if(extraShape)waves.push(Math.max(...work)+24)
    t=add('build','Sculpt & fit',t,sum(waves))
    const start=t
    const teacher=run.stages.samples+(options.rehearsal||run.stages.training)/factor
    const trained=add('teach',options.rehearsal?'Short reader pass':run.training==='fresh'?'Train new reader':'Adapt reader',start,teacher)
    const pool=schedule(takes,workers)
    const video=batch?options.video:pool.elapsed
    const filmed=add('capture',takes.length+' videos',start,video)
    // Keep detection order by the instant each pair arrives. CPU post-
    // processing has its own lane. Never convert GPU specs into CPU speed.
    const exact=replays.find(r=>r.name===run.name)
    const family=replays.filter(r=>r.form===run.rig)
    const group=exact?[exact]:(family.length?family:replays)
    const measured=median(group.map(r=>r.solver))
    const detection=median(group.map(r=>r.lastDetection))
    const tail=Math.max(0,measured-detection)
    const count=options.tool?37:36
    const arrivals=batch?Array(count).fill(video):pool.jobs.filter(j=>!j.face).map(j=>j.end).sort((a,b)=>a-b)
    let readerDone=trained
    if(arrivals.length!==count)throw Error('Incomplete body film record')
    const perTake=detection*(.54+.46/factor)/36
    const reading=Math.max(trained,start+arrivals[0])
    for(const at of arrivals)readerDone=Math.max(readerDone,start+at)+perTake
    const fitted=add('read','Read & fit joints',reading,readerDone+tail-reading)
    // The render farm reserves one corrective wave for a failed camera.
    const repeats=run.takes.slice(run.first)
    if(retake)repeats.push({seconds:median(takes.map(t=>t.seconds))})
    let checked=add('solve','Face & camera QA',Math.max(fitted,filmed),14)
    if(repeats.length){
      // Later versions depend on the prior result. Group them by wave.
      const rounds=[...new Set(repeats.map(r=>(r.shot||'').match(/_v(\d+)/)?.[1]||'21'))]
      let retries=0
      for(const n of rounds){
        const group=repeats.filter(r=>((r.shot||'').match(/_v(\d+)/)?.[1]||'21')===n)
        retries+=(batch?options.video:schedule(group,workers).elapsed)+8+perTake*group.length
      }
      checked=add('retry','Retake & refit',checked,retries)
    }
    const polish=median(group.filter(r=>r.polish!==null).map(r=>r.polish))
    const finishing=run.finish-run.stages.edit+polish
    if(options.tool)checked=add('tool','Hammer clearance',checked,10)
    const packed=add('finish','Polish & export',checked,finishing)
    const total=add('delivery','Deliver to player',packed,15)
    return {rows,total,margin:600-total,measured:false,gate:trained>=filmed?'teach':'capture',
      teacher,video,retries:repeats.length,exact:!!exact,overlap:Math.min(teacher,video),first:start,
      pose:fitted-Math.max(trained,filmed),branch:Math.max(filmed,trained)-start,parallel:Math.max(trained,filmed)}
  }
  return {schedule,project,median}
})()
if(typeof module!=='undefined')module.exports=Timing
