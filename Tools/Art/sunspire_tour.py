"""An in-engine Grand Sunspire location scout, using only sandbox camera cues.

Run from the project root on a Mac with a built editor and FFmpeg.
.venv/bin/python Tools/Art/sunspire_tour.py --name sun01 --rushes
.venv/bin/python Tools/Art/sunspire_tour.py --name sun02
All captures stay in the new session's own folder under Saved/Tests/Sunspire.
"""
import argparse
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'Tools'))
import plates


# Local cm. First a lens and the dolly rail, then a separate rail for what
# the operator follows. No interpolation of rendered pixels.
ORIGIN = (91500., 40125., 7859.)
TAKES = [
    ('Arrival', 3.8, 58,
     [(3600, -12050, 6120), (6850, -10230, 4585), (9210, -7080, 3034), (9740, -1840, 1610)],
     [(0, 0, 2540), (0, 0, 2620), (0, 0, 2370)]),
    ('The turnoff', 2.8, 67,
     [(11055, 1011, -2120), (10572, 517, -2117), (10023, -113, -2090), (9487, -278, -2008)],
     [(9002, -324, -1564), (8921, -327, -1690), (8480, -542, -1557)]),
    ('Check in', 2.7, 74,
     [(7110, 626, 172), (6471, 309, 184), (5550, -168, 178)],
     [(2635, 115, 1644), (2635, 20, 2090), (2628, 0, 2320)]),
    ('Camellias', 2.1, 56,
     [(3740, 426, 152), (3556, 444, 178), (3463, 347, 200)],
     [(3195, 230, 151), (3198, 223, 173), (3198, 227, 206)]),
    ('Valet', 2.9, 71,
     [(4515, 1210, 165), (4030, 1000, 177), (3435, 702, 167), (3138, 757, 146)],
     [(2780, 703, 206), (2381, 775, 188), (1960, 780, 220)]),
    ('Portico', 2.3, 77,
     [(2490, 770, 56), (2320, 740, 79), (2106, 720, 137), (1962, 713, 161)],
     [(2118, 763, 39), (1686, 798, 102), (1500, 912, 209)]),
    ('Reception', 2.5, 73,
     [(1870, 659, 154), (1518, 567, 160), (1416, 693, 155)],
     [(1561, 1012, 147), (1510, 1064, 160), (1481, 1059, 158)]),
    ('Guest book', 1.8, 53,
     [(1667, 899, 192), (1562, 922, 180), (1447, 952, 186)],
     [(1585, 1040, 128), (1554, 1050, 119), (1483, 1065, 117)]),
    ('Two herons', 3.0, 74,
     [(1422, -574, 137), (1771, -371, 107), (2030, -563, 142), (2139, -745, 167)],
     [(1853, -1090, 119), (2007, -1074, 121), (2188, -1074, 155)]),
    ('A quiet corner', 2.4, 61,
     [(2083, -878, 131), (1986, -891, 115), (1907, -887, 91)],
     [(2028, -1086, 73), (1988, -1090, 68)]),
    ('Stair hall', 2.2, 78,
     [(1463, -111, 138), (1853, -196, 174), (2195, -141, 348)],
     [(2314, -156, 220), (2475, -79, 291), (2401, 70, 338)]),
    ('The return', 2.1, 76,
     [(2403, 148, 343), (2137, 180, 358), (1886, 203, 458), (1649, 157, 522)],
     [(1820, 119, 401), (1263, 202, 502), (827, 114, 493)]),
    ('Upstairs garden', 2.0, 68,
     [(1832, -861, 535), (1629, -783, 512), (1500, -644, 496)],
     [(1996, -1096, 531), (1846, -1090, 510), (1810, -1092, 496)]),
    ('Tea Terraces', 2.5, 73,
     [(1514, -174, 535), (1790, -170, 553), (2056, -138, 654), (2193, -17, 742)],
     [(2527, -159, 639), (2521, -89, 808), (2530, 0, 789)]),
    ('The gallery', 1.9, 77,
     [(1358, 78, 532), (932, 40, 535), (520, -37, 540)],
     [(-400, -40, 526), (-657, 125, 535)]),
    ('Lodgings', 2.7, 88,
     [(-876, -391, 165), (-679, -434, 149), (-625, -635, 150)],
     [(-886, -884, 128), (-1084, -926, 141), (-1095, -988, 81)]),
    ("The porter's bell", 1.9, 60,
     [(17, -461, 163), (87, -499, 147), (119, -562, 136)],
     [(248, -672, 121), (244, -674, 114)]),
    ('Stacks', 2.4, 69,
     [(-918, 437, 151), (-831, 635, 143), (-790, 887, 144)],
     [(-603, 776, 115), (-595, 968, 133), (-677, 1124, 109)]),
    ('The galley', 2.9, 74,
     [(-40, 418, 150), (-97, 602, 160), (-115, 759, 161), (-95, 908, 159)],
     [(-325, 752, 129), (-378, 870, 142), (-275, 1006, 99)]),
    ('Breakfast', 2.1, 63,
     [(69, 645, 167), (153, 702, 162), (190, 772, 145)],
     [(275, 891, 103), (260, 844, 98)]),
    ('Sun Café', 3.4, 67,
     [(751, -837, 213), (743, -749, 175), (698, -863, 154), (645, -963, 149)],
     [(436, -855, 190), (532, -1025, 133), (567, -1090, 119), (593, -1092, 127)]),
    ('Overture', 2.3, 79,
     [(910, 673, 127), (767, 508, 132), (847, 341, 153)],
     [(863, 910, 352), (809, 923, 282), (630, 923, 135)]),
    ('The salon', 2.8, 65,
     [(939, 500, 143), (866, 714, 147), (753, 697, 168), (665, 677, 128)],
     [(632, 953, 116), (575, 919, 109), (582, 913, 86)]),
    ('A record', 1.9, 54,
     [(914, 432, 146), (895, 550, 150), (922, 649, 163)],
     [(1138, 644, 119), (1112, 642, 126), (1138, 612, 142)]),
    ('Hot stones', 1.9, 67,
     [(-868, 572, 519), (-837, 823, 533), (-762, 981, 505)],
     [(-578, 820, 508), (-588, 802, 456), (-568, 764, 450)]),
    ('Spring', 2.7, 69,
     [(-988, 783, 543), (-932, 859, 572), (-973, 970, 548), (-1044, 1011, 517)],
     [(-1184, 1015, 524), (-1212, 1053, 458), (-1136, 1050, 444)]),
    ('Veranda', 2.6, 76,
     [(-875, 674, 537), (-855, 991, 591), (-856, 1248, 531)],
     [(-861, 1283, 512), (-890, 1425, 381), (-770, 1435, 406)]),
    ('In bloom', 2.0, 61,
     [(-864, 1323, 512), (-790, 1344, 484), (-726, 1348, 471)],
     [(-632, 1438, 417), (-609, 1447, 426)]),
    ('On the street', 2.1, 72,
     [(-1514, 1472, 246), (-1335, 1609, 276), (-950, 1730, 302)],
     [(-868, 1395, 328), (-865, 1399, 364), (-699, 1428, 395)]),
    ('Wings', 2.6, 78,
     [(906, 2180, 862), (379, 2066, 1038), (-132, 1846, 1305)],
     [(488, 1280, 1022), (50, 1296, 1220), (107, 1319, 1282)]),
    ('Sunfish', 2.7, 66,
     [(-810, 3015, 488), (-403, 2960, 247), (16, 2900, 154), (223, 2814, 165)],
     [(-30, 2426, 126), (-56, 2440, 194), (-15, 2440, 275)]),
    ('Petals', 2.0, 57,
     [(450, 2582, 159), (419, 2582, 139), (396, 2582, 127)],
     [(245, 2494, 55), (240, 2494, 70)]),
    ('White to move', 2.8, 68,
     [(507, -2958, 137), (312, -3069, 238), (-46, -3327, 671), (-606, -3440, 766)],
     [(619, -2745, 102), (548, -2690, 96), (127, -2480, 59), (-72, -2173, 47)]),
    ('The blade', 2.8, 76,
     [(3121, -339, 516), (3299, -147, 669), (3475, 177, 934), (3590, 579, 1366)],
     [(2614, -36, 687), (2618, -11, 730), (2618, 115, 1020), (2602, 410, 1453)]),
    ('Cabana', 2.1, 66,
     [(3485, 2125, 1710), (3062, 1718, 1585), (2925, 1613, 1402)],
     [(2063, 789, 1304), (2190, 840, 1270), (2322, 900, 1249)]),
    ('Tea for two', 2.0, 64,
     [(-1965, 769, 1284), (-2130, 816, 1254), (-2241, 899, 1230)],
     [(-2290, 960, 1197), (-2292, 956, 1190), (-2282, 955, 1190)]),
    ('Card room', 1.8, 63,
     [(-2185, -779, 1285), (-2252, -802, 1279), (-2340, -813, 1270)],
     [(-2312, -955, 1214), (-2312, -955, 1219)]),
    ('Mirror Flats', 2.1, 73,
     [(-2212, -120, 2248), (-2204, 36, 2270), (-2222, 120, 2297)],
     [(-2532, -41, 2300), (-2532, 0, 2312), (-2532, 36, 2310)]),
    ('Climb', 2.4, 77,
     [(4800, -3210, 1784), (4620, -1550, 2800), (5080, 854, 3808)],
     [(1550, 57, 1749), (1750, 357, 2940)]),
    ('Sunrise', 2.8, 75,
     [(3465, -356, 2525), (3317, -170, 3042), (3228, 126, 3504), (3405, 306, 3777)],
     [(2617, 0, 2746), (2617, 0, 3160), (2617, 0, 3530), (2617, 8, 3604)]),
    ('Which way', 2.3, 70,
     [(-1157, 207, 4322), (-895, 103, 4338), (-745, -31, 4338)],
     [(-248, 109, 4368), (-246, -14, 4346), (-246, -72, 4347)]),
    ('Meridian', 2.6, 73,
     [(1186, 262, 4431), (902, 158, 4391), (784, -207, 4395), (685, -389, 4380)],
     [(639, 135, 4184), (485, -26, 4193), (473, -302, 4186), (225, -526, 4218)]),
    ('High water', 2.3, 78,
     [(-682, -685, 4395), (-465, -456, 4348), (-37, -507, 4334)],
     [(40, -945, 4218), (426, -889, 4241)]),
    ('The ring', 2.3, 58,
     [(26, -1042, 4586), (-6, -762, 4357), (-217, -797, 4280)],
     [(-106, -960, 4211), (-118, -965, 4212), (-110, -960, 4201)]),
    ('Last orders', 2.7, 74,
     [(-542, 481, 4389), (-333, 524, 4353), (31, 471, 4345), (279, 476, 4319)],
     [(-73, 908, 4338), (60, 901, 4328), (38, 928, 4331)]),
    ('With lime', 1.9, 56,
     [(-249, 603, 4342), (-177, 692, 4341), (-121, 756, 4338)],
     [(-165, 911, 4343), (-163, 836, 4317)]),
    ('Ten past ten', 2.6, 63,
     [(717, -461, 4414), (837, -246, 4534), (943, 40, 4616)],
     [(249, 0, 4598), (246, 0, 4608), (245, 0, 4611)]),
    ('Four planets', 3.2, 61,
     [(238, -693, 5570), (463, -426, 5638), (576, -107, 5552), (529, 249, 5423)],
     [(0, 0, 5411), (0, 0, 5389), (0, 0, 5399)]),
    ('Crown', 3.4, 63,
     [(1574, 403, 4590), (1932, 1442, 4950), (883, 2881, 5512)],
     [(0, 20, 4585), (12, 0, 4652)]),
    # The roof clears the tree line, then the sun comes to rest behind
    # the armillary. A repeated point brings both rails to zero velocity.
    ('Goldwind', 5.9, 63,
     [(665, 3864, 5484), (-1700, 7200, 5598), (-7900, 9140, 4261),
      (-10417, 8587, 2980), (-10417, 8587, 2980)],
     [(0, 0, 4470), (0, 0, 3567), (0, 0, 2250), (0, 0, 2494), (0, 0, 2494)]),
]


def rail(points, t):
    while len(points) > 1:
        points = [tuple(x + t * (y - x) for x, y in zip(a, b))
                  for a, b in zip(points, points[1:])]
    return points[0]


def sheet(directory, rate, rushes):
    lines, cuts = [], []
    warm = 20 if rushes else 40
    for title, duration, lens, path, target in TAKES:
        length = 5 if rushes else round(duration * rate)
        start = len(lines) + warm
        cuts.append((title, start, start + length - 1))
        for step in range(-warm, length):
            t = max(0, step) / (length - 1)
            # Keep some velocity at cuts. Ease the centre of each move.
            t = .64*t + .36*t*t*(3 - 2*t)
            eye = rail(path, t)
            dx, dy, dz = (a - b for a, b in zip(rail(target, t), eye))
            x, y, z = (a + b for a, b in zip(eye, ORIGIN))
            yaw = math.degrees(math.atan2(dy, dx))
            pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
            lines.append(f'f{len(lines):05},{x:.4f},{y:.4f},{z:.4f},{pitch:.5f},{yaw:.5f},{lens},water')
    directory.mkdir(parents=True)
    (directory / 'sunspire.csv').write_text('\n'.join(lines) + '\n')
    return len(lines), cuts


def selection(terms):
    # FFmpeg limits expression depth. Three frames per take crossed the
    # limit at 34 takes with a single left-associative chain of additions.
    stack = list(terms)
    if not stack:
        raise ValueError('No camera frames selected')
    while len(stack) > 1:
        stack = ['(' + '+'.join(stack[i:i+8]) + ')' for i in range(0, len(stack), 8)]
    return stack[0]


# Anchor chapters to the actual cuts. Rushes and the 24/48 fps versions
# use different take lengths, and the warm-up frames never reach the edit.
CHAPTERS = {
    'Arrival': 'The climb to Grand Sunspire',
    'Reception': 'The front desk and bronze herons',
    'Stair hall': 'The postcard stairs',
    'Lodgings': 'Suites, library and Sun Café',
    'Overture': 'Music salon and spa',
    'Veranda': 'Balconies and garden courts',
    'The blade': 'Hotel signs and cabanas',
    'Climb': 'The rooftop compass',
    'High water': 'Pool and Sunset bar',
    'Ten past ten': 'The clock and four planets',
}


def chapter_sheet(cuts, rate):
    markers = []
    cursor = 0
    for name, start, end in cuts:
        if name in CHAPTERS:
            markers.append((cursor, name))
        cursor += end - start + 1
    if [name for _, name in markers] != list(CHAPTERS) or markers[0][0] != 0:
        raise ValueError('Check the chapter markers against the shot list')
    lines = [';FFMETADATA1', 'title=PromptKnight · Grand Sunspire']
    for (start, name), (end, _) in zip(markers, markers[1:] + [(cursor, '')]):
        lines.extend(('[CHAPTER]', f'TIMEBASE=1/{rate}', f'START={start}', f'END={end}',
                      'title=' + CHAPTERS[name]))
    return '\n'.join(lines) + '\n'


def encode(base, cuts, rate):
    wanted = sum(end - start + 1 for _, start, end in cuts)
    selected = selection(f'between(n,{start},{end})' for _, start, end in cuts)
    chapters = base / 'chapters.txt'
    chapters.write_text(chapter_sheet(cuts, rate), encoding='utf-8')
    command = ['ffmpeg', '-v', 'error', '-nostdin', '-n', '-i', str(base / 'raw.mp4'),
               '-f', 'ffmetadata', '-i', str(chapters), '-map', '0:v:0', '-map_metadata', '1',
               '-map_chapters', '1', '-vf', f"select='{selected}',setpts=N/{rate}/TB", '-an',
               '-c:v', 'libx264', '-threads', '6', '-preset', 'medium', '-crf', '17',
               '-pix_fmt', 'yuv420p', '-movflags', '+faststart', str(base / 'Sunspire.mp4')]
    subprocess.run(command, check=True)
    probe = json.loads(subprocess.check_output([
        'ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_streams',
        '-show_chapters', '-of', 'json', base / 'Sunspire.mp4'
    ]))
    assert [c['tags']['title'] for c in probe['chapters']] == list(CHAPTERS.values())
    probe = probe['streams'][0]
    assert int(probe['nb_frames']) == wanted
    indexes = []
    cursor = 0
    for _, first, last in cuts:
        indexes.extend(cursor + round((last - first) * u) for u in (0., .5, 1.))
        cursor += last + 1 - first
    pick = selection(f'eq(n,{idx})' for idx in indexes)
    subprocess.run(['ffmpeg', '-v', 'error', '-nostdin', '-n', '-i', base / 'Sunspire.mp4',
                    '-vf', f"select='{pick}',scale=352:198,tile=3x{len(cuts)}:padding=3:color=#10182b",
                    '-frames:v', '1', '-q:v', '2', base / 'Scout.jpg'], check=True)
    print('Verified', wanted, 'frames,', len(cuts), 'shots,', probe['width'], 'x', probe['height'])


def main():
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument('--name', required=True)
    arg.add_argument('--rushes', action='store_true', help='capture the beginning, middle and end of each move')
    arg.add_argument('--width', type=int, default=1920)
    arg.add_argument('--rate', type=int, choices=[24, 30, 48, 60], default=30)
    arg.add_argument('--plan', action='store_true')
    args = arg.parse_args()
    if not re.fullmatch(r'[a-z][a-z0-9]{1,19}', args.name) or args.width % 32 or not 640 <= args.width <= 3840:
        arg.error('Use a lowercase session name and a width in multiples of 32 between 640 and 3840.')
    os.chdir(ROOT)
    base = ROOT / 'Saved/Tests/Sunspire' / args.name
    base.mkdir(parents=True, exist_ok=False)
    count, cuts = sheet(base / 'Saved/Views', args.rate, args.rushes)
    (base / 'cuts.json').write_text(json.dumps(cuts, indent=2) + '\n')
    if args.plan:
        print(count, 'camera cues,', len(cuts), 'shots')
        return
    width = 960 if args.rushes else args.width
    os.environ.update(NIGHT_WIDTH=str(width), NIGHT_HEIGHT=str(width * 9 // 16), NIGHT_CRF='14')
    os.environ.pop('NIGHT_MIXDOWN', None)
    directory = base / 'Saved/Plates' / args.name
    directory.mkdir(parents=True)
    clip = SimpleNamespace(name=args.name, rate=args.rate, out=base / 'raw.mp4', switches=[
        '-NightFly', '-NightSurveyFilm', '-NightViews=sunspire', '-NightStocked=4259',
        '-NightLimit=450', '-NightCache=' + args.name, '-NoLoadingScreen', '-port=24926',
        '-NightProfile=' + args.name, '-UserDir=' + str(base) + '/'
    ])
    taken = plates.stream(directory, count, clip, ['-NightExercise=survey'])
    if taken != count:
        raise ValueError(f'Incomplete capture of {taken} frames. Expected {count}.')
    encode(base, cuts, args.rate)


if __name__ == '__main__':
    main()
