"""Select production geometry code, excluding credentials, providers and compiled files."""
import ast
from contextlib import contextmanager
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOTS = """brief crawler_brief anatomy pose fit fitcheck fit_receipt studio camera pack
           undercoat stitch tufts sucker membrane silhouette direct low_tail""".split()
NATIVE = "envelope felt project skin_sample stretch weave".split()
# Only these helpers from the job system are needed by the rigging code.
HELPERS = {
    "concept": ("", "VIEWS"),
    "sculpt_budget": ("import math, time", "MAX_FACES AIM BATCH cluster prepare reconstruct simplify"),
    "artist": ("import math\nimport numpy as np\nfrom PIL import Image", "score prepare_reference"),
    "courier": ("import json, os", "LIMITS read save"),
    "topology_report": ("import numpy as np\nfrom scipy.sparse import coo_matrix, csgraph", "stats"),
    "brief": ("import re", "SIZES DESCRIPTORS PAIR LEG_PAIR FOUR_LEGS four_legs human_centaur short_wings food_costume WING_SHAPE CASTING fan_pose natural_insect drawing animal_view hoofed CENTAUR centaur_arms"),
}


def source(path):
    """Keep the implementation and comments intact. Omit standalone entry points."""
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"Missing local source {path.name}")
    if path.suffix == '.cpp':
        return path.read_bytes()
    lines = path.read_text('utf8').splitlines(keepends=True)
    tree = ast.parse(''.join(lines))
    if path.stem in HELPERS:
        header, names = HELPERS[path.stem]
        wanted = set(names.split())
        code = [header, '\n\n']
        for stmt in tree.body:
            if isinstance(stmt, ast.Assign):
                name = getattr(stmt.targets[0], 'id', None)
            elif isinstance(stmt, ast.FunctionDef):
                name = stmt.name
            else:
                continue
            if name in wanted:
                code.extend(lines[stmt.lineno-1:stmt.end_lineno])
                code.append('\n')
                wanted.remove(name)
        if wanted:
            raise ValueError(f'Missing required helper in {path.name}: {sorted(wanted)}')
        lines = code
    else:
        for stmt in reversed(tree.body):
            if isinstance(stmt, ast.If) and '__name__' in ast.unparse(stmt.test):
                del lines[stmt.lineno-1:stmt.end_lineno]
    text = ''.join(lines).rstrip()+'\n'
    compile(text, path.name, 'exec')
    return text.encode()


def sources(folder):
    """Resolve local imports, including deferred morphology-specific branches."""
    files = {p.stem: p for p in folder.glob('*.py')}
    remaining = set(ROOTS) | set(HELPERS)
    included = {}
    while remaining:
        name = min(remaining)
        remaining.remove(name)
        path = files[name]
        if path.name in included:
            continue
        data = included[path.name] = source(path)
        for stmt in ast.walk(ast.parse(data)):
            if isinstance(stmt, ast.Import):
                remaining.update(x.name for x in stmt.names if x.name in files)
            if isinstance(stmt, ast.ImportFrom) and stmt.module in files:
                remaining.add(stmt.module)
    for name in NATIVE:
        path = folder/(name+'.cpp')
        included[path.name] = source(path)
    return included


def local_source():
    origin = HERE / 'forge'
    if not origin.is_dir():
        origin = HERE.parents[2] / 'Tools' / 'Forge'
    if not origin.is_dir() or origin.is_symlink():
        raise ValueError('Use the complete skill release or run from the PromptKnight repository')
    return origin


@contextmanager
def private_imports():
    # Some modules compile C++ next to their own sources. Give every run
    # a private copy. Do not execute previously cached native binaries.
    with tempfile.TemporaryDirectory(prefix='prompt-rig-') as name:
        dest = Path(name)
        for filename, data in sources(local_source()).items():
            (dest/filename).write_bytes(data)
        sys.path.insert(1, name)
        try:
            yield
        finally:
            sys.path.remove(name)
