import {test} from 'node:test'
import {strict as assert} from 'node:assert'
import {mkdirSync, mkdtempSync, rmSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import {intervals, overlap, report} from './shipping.mjs'

function record(ms = 95, version = '0.7.9') {
  function at(t) {
    const time = new Date(Date.UTC(2026, 11, 1) + t * 1000)
    return time.toISOString() + ' +' + t.toFixed(2) + 's pid=413072 '
  }
  function interval(phase, a, b, spike = 17) {
    const n = (b-a)*60
    return at(b)+'pacing '+phase+' n='+n+' from='+a+'.0000 to='+b+'.0000 ms='+(b-a)*1000+'.000 '+
      'p95=16.75 p99=17.00 peak='+spike.toFixed(3)+' at='+a+'.8000 over25='+Number(spike>25)+
      ' over50='+Number(spike>50)+' over100='+Number(spike>100)
  }
  return [
    at(0)+'=== PromptKnight '+version+' Linux Shipping image=0x0 ===',
    interval('countdown', 5, 17, ms), interval('drop', 17, 32), interval('drop', 32, 36),
    interval('battle', 36, 51), interval('battle', 51, 66),
  ].join('\n')+'\n'
}

function pair(t) {
  const dir = mkdtempSync(join(tmpdir(), 'night-shipping-'))
  t.after(() => rmSync(dir, {recursive:true, force:true}))
  return [true, false].map(cold => {
    const dirSide = join(dir, cold ? 'one' : 'two')
    mkdirSync(dirSide)
    const path = join(dirSide, cold ? 'cold.txt' : 'warm.txt')
    writeFileSync(path, record(cold ? 105 : 29))
    return path
  })
}

test('exports numeric intervals without paths, process IDs or wall times', t => {
  const data = report(pair(t))
  assert.equal(data.version, '0.7.9')
  assert.equal(data.pairs.length, 1)
  const [{cold, warm}] = data.pairs
  assert.deepEqual(cold.map(x => x.phase), ['countdown','drop','drop','battle','battle'])
  assert.equal(cold[0].stall, 1)
  assert.equal(warm[0].peak, 29)
  assert.equal(warm[0].n, 720)
  assert.doesNotMatch(JSON.stringify(data), /2026|413072|night-shipping|\.txt/)
})

test('rejects truncated, inconsistent or unrelated periods', () => {
  const raw = record()
  for (const bad of [
    raw.replace('Shipping','Development'), raw.replace('Linux','Mac'),
    raw.replace('image=0x0','image=0xcafe'), raw.replace('drop','battle'),
    raw.replace('from=32.', 'from=33.'), raw.replace('from=17.', 'from=16.'),
    raw.replace('peak=95.', 'peak=105.'), raw.replace('ms=12000.', 'ms=11000.'),
    raw.replace('p99=17.00','p99=>250'), raw.trim().split('\n').slice(0, -1).join('\n'),
    raw + '/private/path\n', raw + raw,
  ]) assert.throws(() => intervals(bad))
})

test('requires independent, ordered pairs from the same release', t => {
  const [a,b] = pair(t)
  assert.throws(() => report([b,a]))
  assert.throws(() => report([a]))
  assert.throws(() => report([a,b,a,b]), /Duplicate/)
  writeFileSync(b, record(27, '0.7.8'))
  assert.throws(() => report([a,b]), /Cannot mix releases/)
})

test('compares the same release across two different lobbies and an offline control', t => {
  const root = mkdtempSync(join(tmpdir(), 'night-overlap-'))
  t.after(() => rmSync(root, {recursive:true, force:true}))
  const dirs = ['alone','first','second'].map(s => join(root,s))
  mkdirSync(dirs[0])
  writeFileSync(join(dirs[0],'warm.txt'),record(28))
  const background = (i, version, n = 24) => {
    const fps = i===1 ? 120 : 15
    const samples = Array.from({length:n},()=>({seconds:3,frames:fps*3,fps,private:'unused'}))
    writeFileSync(join(dirs[i],'lobby','idle.json'),JSON.stringify({samples,version}))
  }
  for (const i of [1,2]) {
    mkdirSync(join(dirs[i],'lobby'),{recursive:true})
    mkdirSync(join(dirs[i],'match'))
    writeFileSync(join(dirs[i],'match','warm.txt'),record(27+i*2))
    background(i,i===1?'0.7.8':'0.7.9')
  }
  const first = overlap(dirs)
  assert.equal(first.foreground,'0.7.9')
  assert.deepEqual(first.groups[0].together.map(r=>r.lobbyFPS), [120,15])
  assert.doesNotMatch(JSON.stringify(first), /unused|private|413072|night-overlap|\.txt/)
  assert.throws(()=>overlap(dirs.concat(dirs)), /Duplicate/)
  background(2,'0.7.9',5)
  assert.throws(()=>overlap(dirs), /Short background/)
  background(2,'0.7.8')
  assert.throws(()=>overlap(dirs), /Compare/)
})
