"""Write sanitized textures to Saved/PublicAssets without changing Content.

Run the editor build, then run this commandlet from the project directory.
NIGHT_ART=Art/public_textures.py bash Tools/ue.sh assets -NightPublicArt
"""
from pathlib import Path
import hashlib, json, re
import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
out = root / 'Saved' / 'PublicAssets'
out.mkdir(parents=True, exist_ok=True)
receipt = out / 'verified.txt'
receipt.unlink(missing_ok=True)
local_factory = re.compile(rb'Factory_(?:/|[a-zA-Z]:[\\/])')
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

files = [p.relative_to(root) for p in sorted((root / 'Content').rglob('*.uasset'))
         if local_factory.search(p.read_bytes()) and b'InterchangeAssetImportData' in p.read_bytes()]
if not files:
    ue.log('No imported texture source paths to clean.')
else:
    original = {str(p):digest(root / p) for p in files}
    package_names = ['/Game/' + p.relative_to('Content').with_suffix('').as_posix() for p in files]
    (out / 'textures.txt').write_text('\n'.join(package_names) + '\n')
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    ue.SystemLibrary.execute_console_command(world, 'Night.PublicArt')
    assert receipt.is_file() and int(receipt.read_text()) == len(files), 'Unverified exports'
    verified = {}
    for p in files:
        assert digest(root / p) == original[str(p)], 'Changed input'
        data = (out / p).read_bytes()
        assert not local_factory.search(data) and b'InterchangeAssetImportData' not in data, str(p)
        verified[str(p)] = digest(out / p)
    (out / 'receipts.json').write_text(json.dumps(dict(original=original, verified=verified), indent=2)+'\n')
    ue.log('Reviewed %d texture copies' % len(files))
