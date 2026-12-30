import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { test } from 'node:test'
import { runInNewContext } from 'node:vm'

const html = readFileSync(new URL('hitches.html', import.meta.url), 'utf8')
const [reader, ui] = [...html.matchAll(/<script[^>]*>([\s\S]*?)<\/script>/g)].map(m=>m[1])
const { launches, summary } = runInNewContext(reader+'\n;({launches,summary})')
function line(age, body, pid=45789, offset=0) {
  const stamp = new Date(Date.UTC(2026,11,23)+Math.round(1000*(offset+age))).toISOString()
  return stamp+' +'+age.toFixed(2)+'s pid='+pid+' '+body
}
const head = '=== PromptKnight 0.7.9 Windows Shipping image=0xabcdef ==='
const ride = 'phase=battle screen=field panel=0 net=guest player=riding alive=15/100 crew=2'
const one = 'pacing battle n=1000 from=20.0000 to=35.0000 ms=15000.000 p95=15.00 p99=15.00 peak=83.713 at=26.5249 over25=1 over50=1 over100=0'
const several = 'pacing battle n=1000 from=35.0000 to=50.0000 ms=15000.000 p95=15.00 p99=15.00 peak=103.544 at=36.5249 over25=2 over50=2 over100=1'
const capped = 'pacing countdown n=30 from=10.0000 to=11.0000 ms=1000.000 p95=33.50 p99=33.50 peak=33.334 at=10.1000 over25=30 over50=0 over100=0'
const long = 'pacing drop n=1 from=15.0000 to=15.5000 ms=500.000 p95=>250 p99=>250 peak=500.000 at=15.5000 over25=1 over50=1 over100=1'
const log = (...lines)=>lines.join('\r\n')

test('only prior phase-matched snapshots can describe a peak', ()=>{
  const [rows] = launches(log(line(0,head),line(20,ride),line(26.5,ride.replace('riding','on-foot')),
    line(35,one),line(50,several)))
  assert.equal(rows[0].context,'guest / riding')
  assert.equal(rows[1].context,'guest / on-foot')
  for(const marker of [line(3,ride),line(20,ride.replace('battle','drop')),line(26.44,ride)]) {
    assert.equal(launches(log(marker,line(35,one)))[0][0].context,'snapshot unavailable')
  }
})

test('separates interleaving processes, relaunch, clock reset and rotated files', ()=>{
  const sessions = launches(log(line(35,one),line(30,ride,12),line(50,several,12),
    line(0,head),line(11,capped),line(15.5,long,45789,80),line(16,'=== clean exit ===',45789,80),line(35,one,45789,80)))
  assert.equal(sessions.length,5)
  assert.equal(sessions.map(rows=>rows[0].peak).join(','),'83.713,500,33.334,103.544,83.713')
  assert.equal(sessions[3][0].context,'guest / riding')
  assert.equal(sessions[4][0].context,'snapshot unavailable')
})

test('ranks by true peak, distinguishes capped play and counts thresholds per phase', ()=>{
  const [rows] = launches(log(line(11,capped),line(15.5,long),line(35,one),line(50,several)))
  const text = summary(rows)
  assert.match(text,/battle \| 2000 frames \| 66\.7 FPS\n  >25 ms 3   >50 ms 3   >100 ms 1/)
  assert.match(text,/p95 >250 ms \| p99 >250 ms/)
  assert.match(text,/no frames over 50 ms/)
  assert.match(text,/one frame over 50 ms/)
  assert.match(text,/repeated .*2 frames over 50 ms/)
  const frequent = 'pacing drop n=20 from=15.0000 to=16.2000 ms=1200.000 p95=60.00 p99=60.00 peak=60.000 at=15.0600 over25=20 over50=20 over100=0'
  assert.match(summary(launches(line(16.2,frequent))[0]),/frequent .*20 frames over 50 ms/)
  assert.ok(text.indexOf('500.000 ms') < text.indexOf('103.544 ms'))
  assert.match(text,/83\.713 ms ending \+26\.5249 s/)
})

test('rejects corrupt, impossible, duplicate or overlapping periods and unrelated text', ()=>{
  for(const bad of ['n=0','ms=91000.000','p99=>250','p95=45.00','at=20.0000','over50=3','over100=1']) {
    const invalid = one.replace(new RegExp(bad.split('=')[0]+'=\\S+'),bad)
    assert.equal(launches(line(35,invalid)).length,0,bad)
  }
  assert.equal(launches(line(25,one)).length,0)
  assert.equal(launches(log(line(35,one),line(35,one),line(35,one.replace('20.0000','19.0000'))))[0].length,1)
  const text = summary(launches(log(line(0,head),line(20,ride.replace('guest','secret')),
    '*** CRASH - Unreal system error ***', 'C:\\Users\\secret',line(35,one+' <img src=secret>'),line(35,one)))[0])
  assert.doesNotMatch(text,/secret|45789|abcdef|2026|<img|Users|pid=|0\.7\.9/)
  assert.match(html,/default-src 'none'/)
})

test('file selection clears prior output, rejects oversized logs and ignores late reads', async ()=>{
  const elements = new Map()
  const document = {getElementById(id) {
    if (!elements.has(id)) elements.set(id,{replaceChildren(){},add(){},selectedIndex:0,focus(){}})
    return elements.get(id)
  }}
  runInNewContext(reader+'\n'+ui,{document,Option:class {}})
  const input = elements.get('log'), report = elements.get('report')
  const load = (text,size=200)=>{input.files=[{text,size}];return input.onchange()}
  let release
  const pending = load(()=>new Promise(resolve=>release=resolve))
  await load(()=>line(15.5,long))
  release(line(35,one))
  await pending
  assert.match(report.value,/500\.000 ms/)
  elements.get('clear').onclick()
  assert.equal(report.value,'')
  assert.equal(elements.get('results').hidden,true)
  await load(()=>assert.fail(),5*1024*1024)
  assert.match(elements.get('message').textContent,/4 MB/)
  await load(()=>'')
  assert.match(elements.get('message').textContent,/No complete/)
})

test('replays rounded boundaries and strict thresholds from NightPacing.h', ()=>{
  const frames = [25000,25001,50000,50001,100000,100001,250000,250001]
  const percentile = (p) => {
    const us = frames[Math.ceil(frames.length*p/100)-1]
    return us > 250000 ? '>250' : (Math.ceil(us/250)/4).toFixed(2)
  }
  const over = ms => frames.filter(us=>us>1000*ms).length
  const ms = frames.reduce((a,b)=>a+b,0)/1000
  const start = 8.000049, end = start+ms/1000
  const body = 'pacing drop n='+frames.length+' from='+start.toFixed(4)+' to='+end.toFixed(4)+
    ' ms='+ms.toFixed(3)+' p95='+percentile(95)+' p99='+percentile(99)+
    ' peak=250.001 at='+end.toFixed(4)+' over25='+over(25)+' over50='+over(50)+' over100='+over(100)
  const [[row]] = launches(line(end,body))
  assert.deepEqual([row.over25,row.over50,row.over100],[7,5,3])
  assert.equal(row.p99,Infinity)
  assert.equal(row.peak,250.001)
})
