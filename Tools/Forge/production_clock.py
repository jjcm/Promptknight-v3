"""Measure bounded parallel work without multiplying overlapping wall times.

Only fixed phase names, elapsed seconds and completion flags go into receipts.
The caller owns the job lock, camera reservations and progress updates.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import time
from production_checkpoint import write


def parallel(phase, tasks, *, limit=3):
    """Run independent calls. Join all writers even when a sibling fails."""
    Path('Timing').mkdir(exist_ok=True,mode=0o700)
    started=time.monotonic()
    elapsed=lambda:round(time.monotonic()-started,4)
    rows={label:{} for label in tasks}

    def measure(label,work):
        entry=rows[label]
        entry.update(start=elapsed(),passed=False)
        try:
            work()
            entry['passed']=True
        finally:
            entry['end']=elapsed()
            entry['seconds']=round(entry['end']-entry['start'],4)

    try:
        with ThreadPoolExecutor(max_workers=limit) as pool:
            jobs=[pool.submit(measure,label,work) for label,work in tasks.items()]
            for job in jobs:job.result()
    finally:
        wall=elapsed()
        total=sum(x.get('seconds',0.) for x in rows.values())
        write(Path('Timing')/(phase+'.json'),
              dict(wall_s=wall,sum_s=round(total,4),overlap_s=round(max(0.,total-wall),4),tasks=rows))
