"""Generate private Docker contexts for UE 5.9. No account data goes into either context."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess

WINE_REV = '72777b0f7eb118e7cef9ac7ff0e59a1268823aa2'
MSVC_REV = '38ecd7f1e1d8a0d247e68e1c35499ae089b4fe02'
MSVC_SHA = '7b64ac2557a51df6ef8c7670d9cc92abe97509c8d689f3e0e8bb535fcc10e300'
BASE = 'promptknight/ue-wine:11.7-72777b0'
SDK = 'promptknight/ue-msvc:5.9-vs2022'
IMAGE = 'promptknight/ue-autosdk:5.9-72777b0'


def components(config):
    # Use the supported VS 2022 LTSC line across the 5.9 hotfixes.
    if config['MinimumVisualStudio2022Version'] != '17.14':
        raise ValueError('Verify Visual Studio compatibility for this engine')
    items = config['VisualStudioSuggestedComponents'] + config['VisualStudio2022SuggestedComponents']
    selected = [x.replace('.TargetingPack', '.SDK') for x in items
                if not x.startswith(('Microsoft.VisualStudio.Workload.', 'Component.Unreal.'))]
    if not all(re.fullmatch(r'Microsoft[.][A-Za-z0-9.]+', x) for x in selected):
        raise ValueError('Unexpected SDK component')
    if 'Microsoft.VisualStudio.Component.Windows11SDK.26100' not in selected:
        raise ValueError('Expected the Windows 11 26100 SDK')
    net, = [x.removeprefix('Microsoft.Net.Component.').removesuffix('.SDK') for x in selected
            if re.fullmatch(r'Microsoft[.]Net[.]Component[.]4[.][0-9.]+[.]SDK', x)]
    return selected, net


def generate(root, engine):
    wine = root / 'wine-resources'
    rev = subprocess.check_output(['git', '-C', wine, 'rev-parse', 'HEAD'], text=True).strip()
    if rev != WINE_REV:
        raise ValueError('Expected EpicGames/WineResources at ' + WINE_REV)
    path = root / 'msvc' / 'vsdownload.py'
    if hashlib.sha256(path.read_bytes()).hexdigest() != MSVC_SHA:
        raise ValueError('Expected mstorsjo/msvc-wine at ' + MSVC_REV)
    version = json.loads((engine/'Engine/Build/Build.version').read_bytes())
    if (version['MajorVersion'], version['MinorVersion']) != (5, 9):
        raise ValueError('Expected Unreal Engine 5.9')
    sdk = json.loads((engine/'Engine/Config/Windows/Windows_SDK.json').read_bytes())
    selected, net = components(sdk)
    download, assemble = root/'sdk-source', root/'sdk'
    for folder, allowed in ((download, {'Dockerfile', 'vsdownload.py'}), (assemble, {'Dockerfile'})):
        folder.mkdir(mode=0o700, exist_ok=True)
        if folder.is_symlink() or any(p.name not in allowed or p.is_symlink() for p in folder.iterdir()):
            raise ValueError('Use a dedicated empty build context')
    shutil.copyfile(path, download/'vsdownload.py')
    # Download and verify Microsoft's packages while Wine itself compiles.
    (download/'Dockerfile').write_text(f"""FROM ubuntu:22.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends ca-certificates python3 msitools && useradd -u 1000 -m builder
WORKDIR /tmp/msvc-wine
RUN chown builder:builder .
USER builder
COPY --chown=builder:builder vsdownload.py ./
RUN python3 -u ./vsdownload.py --accept-license --skip-patch --cache ./cache --dest ./downloaded --major 17 {' '.join(selected)}
RUN test -f downloaded/VC/Tools/Llvm/x64/bin/clang-cl.exe && test -d 'downloaded/Windows Kits/10' && test -d 'downloaded/DIA SDK' && ls downloaded/VC/Tools/MSVC
""")
    original = (wine/'examples/quickstart/autosdk/context/Dockerfile').read_text()
    # Preserve Epic's layout, Debugging Tools extraction, and UE_SDKS_ROOT.
    prefix = original[:original.index('# Clone the msvc-wine repository')]
    body = original[original.index('# Create the AutoSDK directory structure'):]
    template = prefix + f"""USER nonroot
COPY --from={SDK} --chown=nonroot:nonroot /tmp/msvc-wine /tmp/msvc-wine
WORKDIR /tmp/msvc-wine
""" + body
    template = template.replace('epicgames/wine-patched:${WINE_VERSION}', BASE)
    template = template.replace("DOTNET_FRAMEWORK_SDK=''", f"DOTNET_FRAMEWORK_SDK='{net}'")
    template = template.replace("VISUAL_STUDIO_IDENTIFIER=''", "VISUAL_STUDIO_IDENTIFIER='VS2022'")
    (assemble/'Dockerfile').write_text(template)
    print('Unreal Engine', version['Changelist'], 'MSVC 17.14, NETFX', net, 'Windows', sdk['MainVersion'])


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('root', type=Path)
    cli.add_argument('engine', type=Path)
    cli.add_argument('--accept-microsoft-license', required=True, action='store_true',
                     help='Confirm acceptance of the Microsoft Build Tools and Windows SDK terms before generating the download command')
    args = cli.parse_args()
    generate(args.root.resolve(), args.engine.resolve())
