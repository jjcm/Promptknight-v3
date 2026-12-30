// Accept only the game's timestamp and named events with bounded numeric
// arguments. Never retain raw lines, credentials or user-provided strings.
function readJoins(raw){
 const processes=new Map(),joins=[]
 const prefix=/^(20\d\d-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z) \+(\d{1,10}\.\d{2})s pid=(\d{1,10}) (.*)$/
 const header=/^=== PromptKnight (\d{1,4}\.\d{1,4}\.\d{1,4}) (Mac|Windows|Linux|Win64) (Development|Shipping) image=0x[0-9a-fA-F]+ ===$/
 const pair=/^([a-zA-Z (),]+) (\d{1,10}) (\d{1,10})$/
 for(const line of raw.split(/\r?\n/)){
  if(line.length>512 || !line.startsWith('20'))continue
  const parsed=prefix.exec(line)
  if(!parsed)continue
  const [,stamp,age,pid,body]=parsed,t=Date.parse(stamp),boot=t-Number(age)*1000
  if(!Number.isFinite(t)||pid==='0')continue
  const h=header.exec(body)
  let s=processes.get(pid)
  if(h||!s||Math.abs(s.boot-boot)>1000){
   s={boot,build:h?h[2]+' '+h[1]:'Partial session'}
   processes.set(pid,s)
  }
  if(body==='=== clean exit ==='){processes.delete(pid);continue}
  if(/^match trace [1-9]\d{8}$/.test(body)){s.trace=body.slice(-9);continue}
  const p=pair.exec(body),name=p?p[1]:body,a=p?Number(p[2]):null,b=p?Number(p[3]):null
  let j=s.current
  const reserve=name==='match reserved (slot, seats)',dial=name==='relay connecting (slot, seats)'
  if(reserve||dial){
   if(!p||a>=b||b>100)continue
   if(reserve||!j||j.dial||j.closed||j.failed||j.slot!==a||j.seats!==b){
    j=s.current={start:t,label:s.build,slot:a,seats:b,trace:s.trace,events:[]}
    delete s.trace
    joins.push(j)
   }
  }
  if(!j || j.closed || t<j.start)continue
  const add=(label,value='',kind='')=>{
   if(j.events.length<128)j.events.push({ms:t-j.start,label,value,kind})
  }
  const fail=(title,reason)=>{
   if(!j.failed){j.failure=title;j.reason=reason;j.failed=true;add(title,reason,'bad')}
  }
  if(reserve){j.reserved=true;add('Seats reserved',b+' players')}
  else if(dial){j.dial=true;add('Connecting',a===0?'Host':'Guest '+a)}
  else if(p && name==='player skins verified (ready, seats)'){
   j.skins=a
   if(a===b || !a)add('Skins checked',a+' of '+b)
  }
  else if(body==='relay connected'){j.connected=true;add('WebSocket open')}
  else if(body==='relay ready'){j.ready=true;add('Relay accepted','', 'ok')}
  else if(p && name==='Linux relay elapsed ms (DNS, TCP)'){j.dns=a;j.tcp=b}
  else if(p && name==='Linux relay elapsed ms (TLS, upgrade)'){j.tls=a;j.upgrade=b}
  else if(/^Linux relay HTTP status \d{1,3}(?: 0)?$/.test(body)){
   j.http=Number(body.split(' ')[4])
   add('WebSocket upgrade',j.http?'HTTP '+j.http:'No HTTP response')
  }
  else if(p && name==='Linux relay failed (stage, curl)'){
   const step=['','Setup','WebSocket upgrade','Send','Receive','Authorization','Traffic delivery','Socket connection'][a]||'Transport'
   const detail=({5:'Proxy lookup failed',6:'Host lookup failed',7:'TCP connection failed',28:'Timeout',35:'TLS handshake failed',60:'TLS verification failed',77:'Certificate store unavailable'})[b]
   fail(step+' failed',detail?detail+' · curl '+b:'Stage '+a+' · curl '+b)
  }
  else if(body==='relay handshake timed out'||(p&&name==='relay handshake timed out (connected, seat)'))
   fail('Handshake timed out',j.connected||a===1?'Socket open. The ready message was missing.':'No open socket recorded. Check whether the server received a connection.')
  else if(body==='relay connection error'||body==='local relay initialization failed'||body==='relay send queue full')
   fail('Connection failed',body==='relay send queue full'?'Send queue full':body==='relay connection error'?'WebSocket error':'Local initialization failed')
  else if(p&&name==='relay first inbound (seat, bytes)'){j.rx=true;add('First packet in',b+' bytes')}
  else if(p&&name==='relay first outbound (seat, bytes)'){j.tx=true;add('First packet out',b+' bytes')}
  else if(p&&name==='island travel (slot, ms after reservation)'){j.travel=true;add('Opening island')}
  else if(p&&name==='net driver ready (slot, travel ms)'){j.driver=true;add('Game network ready',b+' ms')}
  else if(p&&name==='island joined (crew, seats)'){j.crew=a;if(a===1||a===b)add('Island roster',a+' of '+b)}
  else if(p&&name==='host registration (HTTP, accepted)')add('Host registration','HTTP '+a,b?'ok':'bad')
  else if(p&&name==='social poll failed (HTTP, matched)'&&b===1)add('Party refresh failed',a?'HTTP '+a:'No response','bad')
  else if(p&&name==='relay quiet (sent, received)'){
   if(!j.quiet)add('Traffic slowed',a+' out · '+b+' in','warn')
   j.quiet=true
  }
  else if(p&&name==='relay flowing (sent, received)'){
   if(j.quiet)add('Traffic resumed',a+' out · '+b+' in','ok')
   j.quiet=false
  }
  else if(p&&name==='match formation timed out (seconds, crew)')fail('Island setup timed out',b+' players after '+a+' s')
  else if((p&&name==='match launched (seats, setup ms)')||/^phase=(countdown|drop|battle) screen=\w+ panel=\d+ net=(host|guest) /.test(body)){
   if(!j.launched){j.launched=true;add('Match started','','ok')}
  }
  else if(p&&name==='match failed (slot, ms after reservation)')fail('Match failed','After '+b+' ms')
  else if(p&&name==='relay disconnected (code, clean)')add('Relay disconnected','Code '+a+(b?' · clean':''))
  else if(p&&name==='relay closed (sent, received)'){
   j.closed=true;j.sent=a;j.received=b
   add('Relay closed',a+' out · '+b+' in')
  }
 }
 return joins.sort((a,b)=>b.start-a.start)
}
if(typeof module!=='undefined')module.exports=readJoins
