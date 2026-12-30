"""Stage only the public rig exhibit, its example movie and the checked skill ZIP."""
from pathlib import Path
import argparse
import io
import hashlib
import json
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
FILES = ('page.js', 'scene.js', 'manta.js', 'porter.js', 'manta.mp4',
         'porter.mp4', 'grip.mp4', 'swap.mp4', 'swap.jpg', 'feathers.mp4', 'feathers.jpg',
         'dip.mp4', 'dip.jpg', 'hinge.mp4', 'hinge.jpg', 'shins.mp4', 'shins.jpg',
         'stride.mp4', 'stride.jpg', 'reference.jpg', 'grip.jpg', 'share.png')


def still_frames(body, css, js, stats):
    """Give visitors the measured peak pair before the full film arrives."""
    data = json.loads(js.split('const data=', 1)[1].splitlines()[0])
    report = json.loads(stats)
    frames = data['frames']
    if (report['p99_by_frame'] != [f['p99'] for f in frames] or
            report['shared_joints'] != data['shared'] or report['measured_edges'] != data['edges']):
        raise ValueError('Mismatched study measurements')
    peak = max(frames, key=lambda f: f['p99'][0])
    for k, name in enumerate(('before', 'after')):
        value = 'right' if k else 'left'
        body = body.replace(f'<img id="{name}"', f'<img id="{name}" src="data:image/webp;base64,{peak["stress"][k]}"')
        body = body.replace(f'id="{value}"></span>', f'id="{value}">{peak["p99"][k]:.2f}×</span>')
    for name, num in [('edges', data['edges']), ('joints', data['shared'])]:
        body = body.replace(f'id="{name}"></span>', f'id="{name}">{num:,}</span>')
    # Playback is optional. Keep the two images, their numbers and the article
    # usable with scripts disabled, or if the multi-megabyte frame set fails.
    body = (body.replace('PROMPT TO RIG &nbsp; / &nbsp; FIT TEST',
                         '<a href="/rigging#repair">← PROMPT TO RIG</a>')
                .replace('See recovery.json for the complete measurements.',
                         '<a href="recovery.json" download>Download measurements for all 37 poses</a>.')
                .replace('Use the arrow keys to step through individual frames.', '')
                .replace('class="controls"', 'class="controls" hidden')
                .replace('class="mode"', 'class="mode" hidden')
                .replace('Scrub to see the difference.', 'Compare the same pose before and after the repair.'))
    css += ('\n[hidden]{display:none!important} a{color:var(--aqua);text-underline-offset:3px}'
            'header a{text-decoration:none}header a:hover{text-decoration:underline}\n')
    js += "\nfor (const el of document.querySelectorAll('.controls, .mode')) el.hidden = false\n"
    return body, css, js


def public_parts(root=ROOT):
    def read(name):
        path = root/name
        if not path.is_file() or path.resolve()!=path or not 0 < path.stat().st_size < 25_000_000:
            raise ValueError('Unexpected public file '+name)
        return path.read_bytes()

    page = read('Proof/FromPrompt.html').decode()
    page = (page.replace('../Server/site/assets/', '/assets/')
            .replace('../Skills/prompt-to-rig/assets/fin-stroke.mp4', '/assets/rigging/fin-stroke.mp4')
            .replace('../Skills/prompt-to-rig.zip', '/assets/rigging/prompt-to-rig.zip')
            .replace('"FromPrompt/', '"/assets/rigging/'))
    style = read('Proof/FromPrompt/layout.css').decode().replace('../../Server/site/assets/', '/assets/')
    if '../' in page or '../' in style or ' onerror=' in page:
        raise ValueError('Unresolved story dependency')
    yield 'rigging.html', page.encode()
    yield 'assets/rigging/layout.css', style.encode()
    for name in FILES:
        yield 'assets/rigging/'+name, read('Proof/FromPrompt/'+name)
    # The skill's offline report is one portable file. On the site, serve
    # the same assets separately under the site's strict same-origin policy.
    report = read('Proof/FromPrompt/recovery.html')
    if hashlib.sha256(report).hexdigest() != '124c436398db5495f80090b6f6ca374d62a4be59b5b7ebaedd97c71ee9f7d622':
        raise ValueError('Check the public stationmaster replay before publishing')
    start, rest = report.decode().split('<style>')
    css, rest = rest.split('</style>')
    body, rest = rest.split('<script>')
    js, end = rest.split('</script>')
    stats = read('Proof/FromPrompt/recovery.json')
    if hashlib.sha256(stats).hexdigest() != 'f66870451ac1f541583da1d5b12729077d46dc79c1ca0b10a8d82ca4a1be1548':
        raise ValueError('Check the public stationmaster metrics before publishing')
    body, css, js = still_frames(body, css, js, stats)
    yield 'assets/rigging/recovery.json', stats
    standalone = (start.replace("'unsafe-inline'", "'self'") +
        '<link rel="stylesheet" href="recovery.css?poster">' + body +
        '<script src="recovery.js?poster"></script>' + end)
    yield 'assets/rigging/recovery.html', standalone.encode()
    yield 'assets/rigging/recovery.css', css.encode()
    yield 'assets/rigging/recovery.js', js.encode()
    film = read('Skills/prompt-to-rig/assets/fin-stroke.mp4')
    archive = read('Skills/prompt-to-rig.zip')
    with zipfile.ZipFile(io.BytesIO(archive)) as kit:
        if kit.read('prompt-to-rig/assets/fin-stroke.mp4') != film or kit.testzip():
            raise ValueError('The workshop and exhibit must use the same film')
    yield 'assets/rigging/fin-stroke.mp4', film
    yield 'assets/rigging/prompt-to-rig.zip', archive


def include(archive):
    for name, data in public_parts():
        info = tarfile.TarInfo('site/'+name)
        info.size = len(data)
        info.mode = 0o644
        archive.addfile(info, io.BytesIO(data))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Build a disposable local copy of the rigging page')
    parser.add_argument('folder', type=Path)
    dest = parser.parse_args().folder
    dest.mkdir(exist_ok=False)
    for name, data in public_parts():
        path = dest/name
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
    for name in ('Brand.png', 'BarlowCondensed-ExtraBold.ttf', 'Reef-Medium.ttf', 'Reef-Bold.ttf'):
        (dest/'assets'/name).write_bytes((ROOT/'Server/site/assets'/name).read_bytes())
