// Only retain version, timings and simultaneous activity. Never use a log
// line as markup. A rotated file can begin after the session header.
function readPacing(raw){
 const sessions=[],running=new Map(),activity=[]
 const prefix=/^(20\d\d-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z) \+(\d{1,10}\.\d{2})s pid=(\d{1,10}) (.*)$/
 const header=/^=== PromptKnight (\d{1,4}\.\d{1,4}\.\d{1,4}) (Mac|Windows|Linux|Win64) (Development|Shipping) image=0x[0-9a-fA-F]+ ===$/
 const pacing=/^pacing (countdown|drop|battle) n=(\d+) from=(\d+\.\d+) to=(\d+\.\d+) ms=(\d+\.\d+) p95=(>250|\d+\.\d+) p99=(>250|\d+\.\d+) peak=(\d+\.\d+) at=(\d+\.\d+) over25=(\d+) over50=(\d+) over100=(\d+)$/
 for(const line of raw.split(/\r?\n/)){
  if(line.length>512 || !line.startsWith('20'))continue
  const m=prefix.exec(line)
  if(!m)continue
  const [,stamp,age,id,body]=m, t=Date.parse(stamp), boot=t-Number(age)*1000
  if(!Number.isFinite(t) || id==='0')continue
  const h=header.exec(body),p=pacing.exec(body)
  if(!h && !p && !/^(?:phase=(?:lobby|room|countdown|drop|battle|results)\b|=== clean exit ===$|relay (?:connected|ready|closed)\b)/.test(body))continue
  let s=running.get(id)
  if(h || !s || Math.abs(s.start-boot)>1000){
   s={start:boot,label:h?h[2]+' '+h[1]:'Partial session',rows:[]}
   sessions.push(s)
   running.set(id,s)
  }
  activity.push({time:t,id})
  if(!p)continue
  const [n,a,b,total,p95,p99,peak,at,slow,late,stall]=p.slice(2).map(v=>v==='>250'?Infinity:Number(v))
  if(!(n>=1 && n<=1e7 && a<b && b<1e9 && b<=Number(age)+.02 && a<=at && at<=b &&
       total>=peak && total<=(b-a)*1000+.2+.00051*n && peak>0 && p95<=p99 &&
       (p99<=250 || (p99===Infinity && peak>250)) && stall<=late && late<=slow && slow<=n &&
       (s.rows.length===0 || s.rows.at(-1).b<=a)))continue
  s.rows.push({id,phase:p[1],n,a,b,total,p95,p99,peak,at,slow,late,stall,utc:boot+at*1000})
 }
 // Require a positive timestamp inside a window. Never infer overlap
 // from a missing clean-exit line, PID count or a prior crash.
 activity.sort((a,b)=>a.time-b.time)
 for(const s of sessions)for(const r of s.rows){
  let lo=0,hi=activity.length
  while(lo<hi){
   const i=(lo+hi)>>1
   if(activity[i].time<s.start+r.a*1000)lo=i+1
   else hi=i
  }
  r.overlap=false
  for(let i=lo;i<activity.length && activity[i].time<=s.start+r.b*1000;i++){
   if(activity[i].id!==r.id){r.overlap=true;break}
  }
 }
 return sessions.filter(s=>s.rows.length).reverse()
}
if(typeof module!=='undefined')module.exports=readPacing
