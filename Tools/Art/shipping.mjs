// Convert only the numeric frame summaries from Tools/Network/linux_drop.sh.
// Keep test profile paths, process IDs, wall-clock times and user logs private.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { basename, join } from 'node:path'
import { pathToFileURL } from 'node:url'
import readPacing from './read_pacing.js'

export function intervals(raw) {
  const [game, ...others] = readPacing(raw)
  assert.ok(game && !others.length && /^Linux \d+\.\d+\.\d+$/.test(game.label), 'Expected one Linux session')
  assert.match(raw, /=== PromptKnight \d+\.\d+\.\d+ Linux Shipping image=0x0 ===/)
  assert.equal(game.rows.length, raw.trim().split('\n').length - 1, 'Missing or rejected period')
  const rows = game.rows.map(({phase, n, a, b, total, p95, p99, peak, at, slow, late, stall}) => {
    assert.ok([p95, p99, total, peak].every(Number.isFinite), 'Inspect the full log for long delays')
    return {phase, n, a, b, total, p95, p99, peak, at, slow, late, stall}
  })
  const phases = rows.map(r => r.phase).join(' ')
  assert.equal(phases, 'countdown drop drop battle battle', 'Expected five matching test intervals')
  for (const [i, row] of rows.entries()) {
    if (i) assert.equal(row.a, rows[i-1].b, 'Gap between periods')
    assert.ok(Math.abs(row.total - 1000 * (row.b - row.a)) <= .2 + .00051 * row.n)
    if (i === 1 || row.phase === 'battle') assert.ok(row.total >= 14999, 'Short glide or combat sample')
    for (const [threshold, count] of [[25, row.slow], [50, row.late], [100, row.stall]]) {
      // The peak is rounded to the nearest microsecond in the crash log.
      if (row.peak !== threshold) assert.equal(count > 0, row.peak > threshold, 'Frame count disagrees with peak')
    }
  }
  return {version:game.label.split(' ')[1], rows}
}

export function report(paths) {
  assert.ok(paths.length >= 2 && !(paths.length % 2), 'Supply one cold.txt warm.txt pair per test')
  const launches = new Set(), pairs = []
  let version
  for (const [i, path] of paths.entries()) {
    const key = i % 2 ? 'warm' : 'cold'
    assert.equal(basename(path), key + '.txt', 'Use the measurement runs in launch order')
    const run = intervals(readFileSync(path, 'utf8'))
    version ??= run.version
    assert.equal(run.version, version, 'Cannot mix releases')
    const signature = JSON.stringify(run.rows)
    assert.ok(!launches.has(signature), 'Duplicate timing series')
    launches.add(signature)
    if (!(i % 2)) pairs.push({})
    pairs.at(-1)[key] = run.rows
  }
  return {version, platform:'Linux Shipping', resolution:[1600,900], roster:100,
    location:'Tea Terraces', mapClick:[659,467], combatSeconds:30,
    scope:'New offline profiles with the same landing point and inputs. The second profile keeps only the first NVIDIA shader cache. Characters, simulation and weather can differ.',
    pairs}
}

export function overlap(paths) {
  assert.ok(paths.length && paths.length % 3 === 0, 'Supply a solo warm launch and two paired tests per group')
  const groups = [], launches = new Set()
  let foreground
  function active(dir) {
    const {version, rows} = intervals(readFileSync(join(dir, 'warm.txt'), 'utf8'))
    foreground ??= version
    assert.equal(version, foreground, 'The active player must stay on the same build')
    const signature = JSON.stringify(rows)
    assert.ok(!launches.has(signature), 'Duplicate timing series')
    launches.add(signature)
    return rows
  }
  function shared(dir) {
    const rows = active(join(dir, 'match'))
    const idle = JSON.parse(readFileSync(join(dir, 'lobby', 'idle.json'), 'utf8'))
    assert.match(idle.version, /^\d+\.\d+\.\d+$/)
    let count = 0, elapsed = 0
    const samples = idle.samples.map(({frames, seconds, fps}) => {
      assert.ok(Number.isInteger(frames) && frames > 0 && Number.isFinite(seconds) && seconds >= 3 && seconds < 4)
      assert.ok(Number.isFinite(fps) && Math.abs(frames / seconds - fps) <= .01, 'Invalid background FPS')
      count += frames
      elapsed += seconds
      return {frames, seconds, fps}
    })
    assert.ok(elapsed * 1000 >= rows.reduce((sum,r)=>sum+r.total,0), 'Short background session')
    return {version:idle.version, lobbyFPS:+(count / elapsed).toFixed(2), foreground:rows, samples}
  }
  for (let i=0; i<paths.length; i+=3) {
    const alone = active(paths[i]), together = paths.slice(i+1,i+3).map(shared)
    assert.ok(together.some(r=>r.version===foreground) && together.some(r=>r.version!==foreground),
      'Compare a previous lobby with the current lobby')
    groups.push({alone,together})
  }
  return {platform:'Linux Shipping', foreground, resolution:[1600,900], cap:120, groups}
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const paired = process.argv[2] === '--overlap'
  const result = paired ? overlap(process.argv.slice(3)) : report(process.argv.slice(2))
  console.log(JSON.stringify(result, null, 2))
}
