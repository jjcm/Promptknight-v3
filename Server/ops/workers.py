"""Install only the two outbound workers. Never change the studio's interactive forge link."""
import os,argparse,json,re,subprocess
from pathlib import Path
from cloud import env,OPS,ROOT

def ssh(command,data=None):
    host=os.environ.get("SABIN_HOST","sabin")
    if not re.fullmatch(r"(?:[a-zA-Z0-9_][\w.-]*@)?[a-zA-Z0-9][a-zA-Z0-9.-]*",host):
        raise SystemExit("Invalid SABIN_HOST")
    subprocess.run(["ssh","-oBatchMode=yes","-T",host,"set -eu; umask 077; "+command],input=data,check=True)
def upload(path,data):
    assert re.fullmatch(r"[a-zA-Z0-9@_./-]+",path) and ".." not in path and not path.startswith("/")
    ssh(f"test ! -L {path}; cat > {path}.incoming; chmod 600 {path}.incoming; mv -T {path}.incoming {path}",data)
def main(args):
    os.umask(0o077)
    version=args.release
    if not re.fullmatch("forge-[0-9a-f]{20}-trellis[0-9]+",version):raise SystemExit("Expected a staged release")
    conf=".config/promptknight"
    home="demoBuild/prompts-night/"
    service="promptknight-worker@"
    lanes=["free","rapid"] if args.lane=="both" else [args.lane]
    units=" ".join(service+lane+".service" for lane in lanes)
    # Never switch a worker with an outstanding claim. Jobs remain pinned
    # to their original immutable release through distribution on disk.
    ssh(f"test -f {home}{version}/Tools/Forge/produce.py; test -f {home}{version}/Tools/Forge/fal_takes.py; "
        f"mkdir -p {home}service .config/systemd/user {conf}; chmod 700 {conf} {home}service; "
        'test "$(loginctl show-user "$USER" --property Linger --value)" = yes; '
        "python3 -I -c 'import requests,sys;assert sys.version_info>=(3,11)'; "
        "command -v ffprobe; command -v ffmpeg; command -v systemd-run; "
        +" ".join(f"test ! -f {conf}/{lane}-claim.json;" for lane in lanes))
    keys=env(OPS/"cloud.env")
    scripts=ROOT/"Server/worker"
    upload(home+"service/poller.py",(scripts/"poller.py").read_bytes())
    upload(".config/systemd/user/"+service+".service",(scripts/(service+".service")).read_bytes())
    for lane in lanes:
        key=keys["PK_"+lane.upper()+"_KEY"]
        assert len(key)>=32
        if lane=="rapid":
            camera=env(Path.home()/".env")["FAL_KEY"]
            if not camera or len(camera)<12:raise SystemExit("Missing camera key")
            upload(conf+"/fal.key",camera.encode())
        upload(conf+"/"+lane+".json",json.dumps(dict(key=key,release=version)).encode())
    # A request may have arrived during the file copies. Pinned workers
    # continue using their in-memory config until a later idle deployment.
    idle=" ".join(f"test ! -f {conf}/{lane}-claim.json;" for lane in lanes)
    ssh(f"systemctl --user daemon-reload; systemctl --user enable {units}; {idle} "
        f"systemctl --user restart {units}; systemctl --user is-active {units}")
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("release")
    p.add_argument("lane",choices=["free","rapid","both"])
    main(p.parse_args())
