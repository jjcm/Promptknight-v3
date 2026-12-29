// Convert only the numeric frame summaries from Tools/Network/linux_drop.sh.
// Keep test profile paths, process IDs, wall-clock times and user logs private.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { basename } from 'node:path'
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

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  console.log(JSON.stringify(report(process.argv.slice(2)), null, 2))
}
