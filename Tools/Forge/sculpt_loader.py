"""Load verified TRELLIS.2 flow weights without random initialization.

This runs in one short-lived sculpt process. Keep the normal model class,
registered buffers, parameter copies and dtypes, including FP32 residuals.
Every skipped initialization must be overwritten by a known checkpoint.
"""
from hashlib import sha256
from pathlib import Path
import json

REPO = 'microsoft/TRELLIS.2-4B'
CONFIGS = {
    'ss_flow_img_dit_1_3B_64_bf16': '6cdfb636854f60ffcadd8c49244169cd449f34c5ccdb55b5ff7c04678f9c399e',
    'slat_flow_img2shape_dit_1_3B_512_bf16': 'ddbd7a1d34ce9a8e7af2f6ef9ae686d9ab49f69e62dacb98d8409b511cdbd5e2',
    'slat_flow_img2shape_dit_1_3B_1024_bf16': '7ebd6d367393f52fee9e92c2b3d727a9026a338549c6a6fa84c7ea122140ffdd',
    'slat_flow_imgshape2tex_dit_1_3B_512_bf16': '3093796257a62f838d2e5578ac4580ca3b7d88d10b87d348065d3fdfcc4c2077',
    'slat_flow_imgshape2tex_dit_1_3B_1024_bf16': '31f4fdad9974930e5e9324ac9dfb6ef7de6b30cea51854ba515ef827a8d353b2',
}
ENGINE = {
    'models/__init__.py': 'f1d5473a485aad90085a45063daadb01e046017034a9cc95a8636924504126c1',
    'models/structured_latent_flow.py': '76454ead55d112214e36db8de5e9b3d1d4128f05d25256fb6c581b4c1a588021',
    'models/sparse_structure_flow.py': '52182c80687e6544d97fc0fcbede738503623376ba29349004d7cc796c6b8efa',
    'pipelines/base.py': '0ac016d7a4a0e57a8359eac848829b920b2ba98d7bb75a0dc3621a9b816b6e22',
    'pipelines/trellis2_image_to_3d.py': 'e2addfca672354284b23d1541a8f49228d5a727d49220fcb8512cca2cdd38ce9',
}


def supported(models):
    root = Path(models.__file__).resolve().parents[1]
    return all(sha256((root/path).read_bytes()).hexdigest() == digest for path, digest in ENGINE.items())


def restore(cls, args, tensors):
    from transformers.initialization import no_init_weights

    with no_init_weights():
        instance = cls(**args)
    # The sparse flow builds the rotary table from the coordinate grid.
    # Do not relax strict loading of any learned parameter.
    if cls.__name__ == 'SparseStructureFlowModel' and 'rope_phases' not in tensors:
        table = dict(instance.named_buffers())['rope_phases']
        if table.is_meta or not table.is_complex() or not table.numel():
            raise ValueError('Expected the complex rotary grid')
        tensors = {**tensors, 'rope_phases': table}
    instance.load_state_dict(tensors, strict=True)
    return instance


def flow(models, name):
    from huggingface_hub import hf_hub_download
    from safetensors.torch import load_file

    digest = CONFIGS[name]
    def local(ext):
        return hf_hub_download(REPO, 'ckpts/' + name + ext, local_files_only=True)
    raw = Path(local('.json')).read_bytes()
    if sha256(raw).hexdigest() != digest:
        raise ValueError('Unexpected sculpt configuration')
    config = json.loads(raw)
    return restore(getattr(models, config['name']), config['args'], load_file(local('.safetensors')))


def load(api):
    """Apply the shortcut only during the private sculptor's model load."""
    from trellis2 import models
    return assemble(api, models)


def assemble(api, models):
    import time

    default = models.from_pretrained
    loaded = 0
    start = time.monotonic()

    def select(path, **kwargs):
        nonlocal loaded
        prefix = REPO+'/ckpts/'
        name = path.removeprefix(prefix)
        # Never redirect a local override, an alternate sculptor, a VAE or
        # an inference call with additional constructor arguments.
        if (not kwargs and path.startswith(prefix) and name in CONFIGS and
                not Path(path+'.json').exists()):
            try:
                model = flow(models, name)
            except (ImportError, AttributeError, KeyError, OSError, TypeError, RuntimeError, ValueError) as error:
                print('Using standard flow', type(error).__name__, flush=True)
            else:
                loaded += 1
                return model
        return default(path, **kwargs)

    try:
        try:
            known = supported(models)
        except (OSError, TypeError, AttributeError):
            known = False
        if known:
            models.from_pretrained = select
        pipeline = api.from_pretrained(REPO)
    finally:
        models.from_pretrained = default
    print('Sculpt networks', loaded, 'seconds', round(time.monotonic()-start, 3), flush=True)
    return pipeline


def stage(folder, sculpt, manifest):
    """Adapt a single fresh job. Keep any earlier source-material capture."""
    worker = folder/'worker.py'
    given = 'keep_material.py' if 'keep_material.py' in manifest else 'sculpt.py'
    token = 'SCULPT="'+given+'"'
    source = (folder/given if given in manifest else sculpt).read_text()
    entry = worker.read_text()
    target = 'pipe = Trellis2ImageTo3DPipeline.from_pretrained("'+REPO+'")'
    if entry.count(token) != 1 or source.count(target) != 1:
        return {}
    staged = source.replace(target, 'import sculpt_loader\npipe = sculpt_loader.load(Trellis2ImageTo3DPipeline)')
    launch = entry.replace(token, 'SCULPT="direct_sculpt.py"')
    compile(staged, 'direct_sculpt.py', 'exec')
    compile(launch, 'worker.py', 'exec')
    (folder/'direct_sculpt.py').write_text(staged)
    (folder/'sculpt_loader.py').write_bytes(Path(__file__).read_bytes())
    worker.write_text(launch)
    return {k:sha256((folder/k).read_bytes()).hexdigest() for k in ('direct_sculpt.py','sculpt_loader.py')}
