"""Finite, validated batches of camera work. Each front/side pair stays in one film."""
import hashlib
import json
import os
from pathlib import Path
import re
import time

import direct
import filmwire


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream,'sha256').hexdigest()


def take_name(cue):
    if not re.fullmatch(r'runs/[a-z0-9_]+/cues/[a-z0-9_]+\.json',str(cue)):
        raise ValueError(f'Invalid camera path {cue}')
    data=json.loads(cue.read_bytes())
    if data['role']!=cue.parts[1] or data['name']!=cue.stem:
        raise ValueError('Wrong subject or shot')
    if not re.fullmatch(r'[a-zA-Z0-9_-]+\.png',data['ref']):
        raise ValueError('Unexpected reference')
    return data


def priority(action):
    # Long solves and shots prone to camera drift get an early reading.
    # Keep the face close-ups in the first wave for the wide-angle check.
    action=action.partition('_v')[0]
    if action in {'blink','glance','watch','cheer','breath'}:return 0
    if action in direct.GUNS or action in {'swap','reload','swing'}:return 1
    if action.startswith('reload_'):return 2
    if action.startswith('carry_'):return 3
    if action in {'glide','turn','win','down','roll','jump','run'}:return 4
    return 5


def unique(cues):
    if not cues or len(set(cues))!=len(cues):
        raise ValueError('Empty or repeated camera list')
    return sorted(cues,key=lambda c:priority(c.stem))


LOCAL_SWINGS={'swing_v3':'mallet_side','swing_v4':'mallet_arc'}


def calibration(name):
    return LOCAL_SWINGS.get(name,'mallet')


def delivered(cue):
    """Allow the instant between the movie rename and the receipt closing.
    Never accept a mismatching receipt, a temporary file or a previous seed.
    """
    movie=cue.parent.parent/'films'/cue.with_suffix('.mp4').name
    receipt=movie.with_suffix('.json')
    if not receipt.is_file() or not movie.is_file():return False
    try:
        out=json.loads(receipt.read_bytes())
    except (ValueError,FileNotFoundError):return False
    spec=take_name(cue)
    # An explicit manifest pins a private third-party film trial to the exact
    # plates, prompts and transcoded movies reviewed on this host. Never mix
    # these receipts into a local camera job or mislabel its diffusion recipe.
    manifest = os.environ.get("NIGHT_IMPORTED_PLATES")
    if cue.stem in LOCAL_SWINGS:
        if spec.get('action')!='swing' or spec['ref']!=calibration(cue.stem)+'.png':
            raise ValueError('Mismatched repair calibration')
        # Older pinned releases filmed the two named strikes locally.
        # Their development replays still verify, but a rapid worker must
        # always produce a provider receipt, including on a repair.
        if not os.environ.get("NIGHT_RAPID")=="1":
            if 'imported' in out or (manifest and str(cue) in json.loads(Path(manifest).read_bytes())):
                raise ValueError("Mismatched repair camera")
            manifest=None
        elif not manifest:
            raise ValueError("Missing rapid manifest")
    if manifest:
        record = json.loads(Path(manifest).read_bytes()).get(str(cue))
        if (not record or "steps" in spec or "steps" in out or out != {**spec, "imported":record}
            or record.get("provider") != "minimax/h3-max-turbo/image-to-video"
            or record.get("cue") != digest(cue) or record.get("movie") != digest(movie)
            or record.get("reference") != digest(cue.parent.parent/'ref'/spec['ref'])):
            raise ValueError("Unmatched imported film "+str(cue))
        return movie.stat().st_size>=8192
    if ('steps' in spec or type(out.get('steps')) is not int or out['steps']!=filmwire.steps()
            or any(out.get(k)!=v for k,v in spec.items())):
        raise ValueError('Film does not match camera, reference or seed '+str(cue))
    return movie.stat().st_size>=8192


def deliveries(cues,timeout):
    pending=unique(cues)
    stop=time.monotonic()+timeout
    while pending:
        found=next((cue for cue in pending if delivered(cue)),None)
        if found:
            pending.remove(found)
            yield found
        elif time.monotonic()>=stop:
            raise TimeoutError('Waiting for '+str(pending[0]))
        else:
            time.sleep(.12)
