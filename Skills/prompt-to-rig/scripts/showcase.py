"""Render the exported skinned mesh from several angles using its own glTF data."""
from pathlib import Path
import io
import subprocess

import numpy as np
from PIL import Image, ImageDraw, ImageFont


def samples(player, name, action):
    clock, matrices = player.clips[name]
    if action == 'sheet':
        return np.unique(np.rint(np.linspace(0, len(clock)-1, 5)).astype(int))
    return range(len(clock))


def frames(player, name, size, action='sheet'):
    import studio
    width, height = size
    _, matrices = player.clips[name]
    tex = np.array(Image.open(io.BytesIO(player.texture)).convert('RGB'))
    select = samples(player, name, action)
    # Use a single camera volume, calculated from all poses. Recentring on
    # each key makes changing scale and horizontal skating hard to notice.
    basis = np.array([1., -1., 1.])
    conv = lambda v: v[:, [2, 0, 1]] * basis
    views = [studio.camera(a, b) for a, b in ((-26, 11), (78, 5), (145, 29))]
    low, high = np.full(3, np.inf), np.full(3, -np.inf)
    for i in select:
        v = conv(player.skin(matrices[i]))
        low = np.minimum(low, v.min(0))
        high = np.maximum(high, v.max(0))
    center = (high + low) * .5
    # Project the 8 corners to accommodate the complete 3D silhouette.
    corners = np.array([[x, y, z] for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)])*(high-low)*.5
    scale = [1.09 * np.max(np.ptp(corners@v, axis=0)[:2]/[width, height]) for v in views]
    grad = np.linspace([17, 26, 53], [40, 73, 101], height)[:, None, :]
    mesh = dict(tex=tex, f=player.f, uv=player.uv)
    for i in select:
        v, n = player.skin(matrices[i], normals=True)
        mesh.update(v=conv(v), n=studio.normalize(conv(n)))
        panels = []
        for k, view in enumerate(views):
            im, _ = studio.project(mesh, width, height, view, scale[k], height*.5, center)
            rgb = np.where(im[:, :, 3:] > 0, im[:, :, :3], grad).astype(np.uint8)
            panels.append(rgb)
        yield i, panels


def sheet(player, name, path):
    from PIL import Image
    w, h, sep = 342, 244, 6
    clock = player.clips[name][0]
    font = ImageFont.load_default(size=17)
    cells = list(frames(player, name, (w, h)))
    canvas = Image.new('RGB', ((w+sep)*len(cells)+sep, (h+sep)*3+61), '#0c1428')
    d = ImageDraw.Draw(canvas)
    for j, (i, panels) in enumerate(cells):
        x = sep+j*(w+sep)
        d.text((x+6, 17), f'{name}    /    {i+1:03}     {clock[i]:.2f}s', fill='#aee9f5', font=font)
        for k, rgb in enumerate(panels):
            canvas.paste(Image.fromarray(rgb), (x, 55+k*(h+sep)))
    canvas.save(path)


def movie(player, name, path):
    clock = player.clips[name][0]
    fps = (len(clock)-1)/clock[-1]
    proc = subprocess.Popen(['ffmpeg', '-v', 'error', '-nostdin', '-n', '-f', 'rawvideo',
        '-pixel_format', 'rgb24', '-video_size', '1536x464', '-framerate', f'{fps:.7f}', '-i', '-',
        '-an', '-threads', '3', '-c:v', 'libx264', '-crf', '15', '-pix_fmt', 'yuv420p',
        '-movflags', '+faststart', str(path)], stdin=subprocess.PIPE)
    try:
        for _, panels in frames(player, name, (512, 464), 'movie'):
            proc.stdin.write(np.hstack(panels).tobytes())
        proc.stdin.close()
        if proc.wait(timeout=45):
            raise ValueError('MP4 encoding failed')
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
