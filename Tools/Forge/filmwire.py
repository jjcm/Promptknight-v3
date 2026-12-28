"""Bounded records for one H3 camera on an already authenticated byte stream.

Send one complete two-view take as a unit. No shell fragments, absolute paths,
Python objects, model code or credentials cross this interface.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess

VERSION = 1
HEADER = struct.Struct('!4sII')
MARK = b'PNF1'
LIMIT = 32 << 10
POSTER = 12 << 20
FILM = 32 << 20
NAMES = re.compile('[a-z0-9_]{1,72}')
CUE_FIELDS = frozenset(('role', 'name', 'action', 'ref', 'prompt', 'loop_pose', 'frames',
                        'width', 'height', 'seed'))


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def pack(obj):
    return json.dumps(obj, sort_keys=True, separators=(',', ':'), allow_nan=False).encode()


def check(cue, image):
    require(isinstance(cue, dict) and cue.keys() == CUE_FIELDS, 'Unexpected cue fields')
    for key in ('role', 'name', 'action'):
        require(isinstance(cue[key], str) and NAMES.fullmatch(cue[key]), 'Invalid '+key)
    require(isinstance(cue['ref'], str) and re.fullmatch(r'[a-z0-9_]{1,48}\.png', cue['ref']), 'Invalid view')
    require(isinstance(cue['prompt'], str) and 4 <= len(cue['prompt']) <= 8192, 'Invalid prompt')
    require(type(cue['seed']) is int and 0 <= cue['seed'] < 2**63, 'Invalid seed')
    require(type(cue['loop_pose']) is bool, 'Invalid loop')
    for key, value in (('width', 1024), ('height', 576), ('frames', 124)):
        require(type(cue[key]) is int and cue[key] == value, 'Unbudgeted H3 resolution or duration')
    require(32 < len(image) <= POSTER and image.startswith(b'\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR'),
            'Missing reference plate')
    w, h = struct.unpack('!II', image[16:24])
    require(64 <= w <= 3072 and 64 <= h <= 2048, 'Reference dimensions outside budget')
    return cue


def identity(cue, image, recipe):
    check(cue, image)
    return digest(pack(dict(version=VERSION, cue=cue, reference=digest(image), recipe=recipe)))


def steps():
    """One operator-selected recipe for the stage, including retakes.

    The model's own H3_STEPS variable is output only. Never infer the
    recipe from a cue, a receipt or partial results already on disk.
    """
    configured = os.environ.get('NIGHT_H3_STEPS', '4')
    require(configured in ('4', '2'), 'NIGHT_H3_STEPS must be 4 or 2')
    return int(configured)


def description(stage):
    return dict(engine='H3-Pruned', steps=steps(), rate=24, stage=digest(Path(stage).read_bytes()))


def cue_path(cue):
    return Path('runs') / cue['role'] / 'cues' / (cue['name']+'.json')


def receipt(cue):
    require('steps' not in cue, 'A take cannot choose its own recipe')
    return dict(cue, steps=steps())


def send(pipe, fields, payload=b''):
    raw = pack(fields)
    require(0 < len(raw) <= LIMIT and len(payload) <= FILM, 'Oversized message')
    pipe.write(HEADER.pack(MARK, len(raw), len(payload)))
    pipe.write(raw)
    if payload:
        pipe.write(payload)
    pipe.flush()


def receive(pipe, ceiling):
    head = pipe.read(HEADER.size)
    if not head:
        return None
    require(len(head) == HEADER.size, 'Interrupted message')
    mark, n, size = HEADER.unpack(head)
    require(mark == MARK and 0 < n <= LIMIT and size <= ceiling, 'Invalid message lengths')
    raw = pipe.read(n)
    require(len(raw) == n, 'Interrupted header')
    fields = json.loads(raw)
    require(isinstance(fields, dict), 'Invalid header')
    body = pipe.read(size)
    require(len(body) == size, 'Interrupted payload')
    return fields, body


def verify(path, cue):
    # Count decoded frames, not container metadata. This catches truncated
    # fast-start files before any reader sees a receipt.
    cmd = ['ffprobe', '-v', 'error', '-protocol_whitelist', 'file', '-f', 'mov', '-count_frames', '-show_entries',
           'stream=codec_type,codec_name,width,height,r_frame_rate,nb_read_frames',
           '-of', 'json', str(path)]
    result = subprocess.run(cmd, stdin=subprocess.DEVNULL, capture_output=True, check=True, timeout=24)
    require(not result.stderr, 'Movie did not decode cleanly')
    streams = json.loads(result.stdout)['streams']
    require(len(streams) == 1, 'Unexpected extra tracks')
    v = streams[0]
    require(v['codec_type'] == 'video' and v['codec_name'] == 'h264'
            and v['width'] == cue['width'] and v['height'] == cue['height']
            and v['r_frame_rate'] == '24/1' and int(v['nb_read_frames']) == cue['frames'],
            'Movie and shot list disagree')
