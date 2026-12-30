"""Stage outbound workers. Explicit hybrid mode shares only the 3D and tracking GPU."""
import os,argparse,json,re,subprocess
from pathlib import Path
from cloud import env,OPS,ROOT,operator

def shared():
    return os.environ.get('PK_RAPID_MODE')=='hybrid'

def rapid_role():
    return 'hybrid-rapid' if shared() else 'dedicated-rapid'

def target(lane):
    if lane not in ("free","rapid"):raise ValueError("Unknown queue")
    free=os.environ.get("SABIN_HOST","sabin")
    host=free if lane=="free" or shared() else operator("PK_RAPID_HOST")
    if not re.fullmatch(r"(?:[a-zA-Z0-9_][\w.-]*@)?[a-zA-Z0-9][a-zA-Z0-9.-]*",host):
        raise SystemExit("Invalid worker host")
    name=lambda value:value.split("@")[-1].lower().rstrip(".")
    if lane=="rapid" and not shared() and name(host) in {"sabin","sabin.local",name(free)}:
        raise SystemExit("Rapid requires a separate host")
    return host

def fingerprint(host):
    # Compare a one-way fingerprint only at installation. The deployed
    # worker never connects to the other host or needs to know its address.
    result=subprocess.check_output(["ssh","-oBatchMode=yes","-T",host,
        "set -e; test -s /etc/machine-id; sha256sum /etc/machine-id"],text=True,timeout=20)
    if not re.fullmatch(r"[a-f0-9]{64}  /etc/machine-id\n",result):
        raise SystemExit("Unrecognized Linux machine identity")
    return result[:64]

def separate(lane):
    if lane=="free" or shared():return
    host=target(lane)
    path=OPS/"free-host.sha256"
    if not path.exists():
        known=fingerprint(target("free"))
        path.parent.mkdir(exist_ok=True,parents=True)
        with path.open("x") as f:f.write(known)
    known=path.read_text().strip()
    if not re.fullmatch("[a-f0-9]{64}",known) or fingerprint(host)==known:
        raise SystemExit("Rapid cannot run on the free worker machine")

def ssh(command,data=None,*,lane):
    host=target(lane)
    guard=""
    if lane=="rapid" and shared():
        guard='test -s .config/promptknight/free.json; test ! -L .config/promptknight/free.json; '
    elif lane=="rapid":
        # Repeat before each write. A stale alias or an accidentally shared
        # home directory must not receive camera keys or a paid queue token.
        guard=('test "$(hostname -s | tr A-Z a-z)" != sabin; '
               'test ! -e .config/promptknight/free.json; '
               'test ! -e .config/promptknight/free-claim.json; ')
    subprocess.run(["ssh","-oBatchMode=yes","-T",host,"set -eu; umask 077; "+guard+command],input=data,check=True)
def upload(path,data,*,lane):
    assert re.fullmatch(r"[a-zA-Z0-9@_./-]+",path) and ".." not in path and not path.startswith("/")
    ssh(f"test ! -L {path}; cat > {path}.incoming; chmod 600 {path}.incoming; mv -T {path}.incoming {path}",data,lane=lane)

def pins(version,lanes,*,update=False,handover=False):
    # Never copy worker or camera keys in either direction for routine updates.
    if (not re.fullmatch("forge-[0-9a-f]{20}-trellis[0-9]+",version) or
            len(lanes)!=1 or lanes[0] not in ("free","rapid")):
        raise ValueError("Unknown release or queue")
    if handover and not update:raise ValueError("Handover requires an update")
    mode="roll" if handover else "pin" if update else "check"
    ssh(f"cd demoBuild/prompts-night/service; python3 -I -B - {mode} {version} {rapid_role()} {' '.join(lanes)}",b"""
import sys,re
from pathlib import Path
sys.path.insert(0,str(Path.cwd()))
import poller
mode,version,role,*lanes=sys.argv[1:]
settings={lane:poller.config(lane) for lane in lanes}
for lane,info in settings.items():
    if len(info["key"])<32:
        raise SystemExit("Missing worker credential")
    if lane=="rapid":
        if (role=='hybrid-rapid')!=poller.Worker.free_host():
            raise SystemExit("Unexpected GPU placement")
        if mode=='check' and info.get("role")!=role:raise SystemExit("Different studio role")
        if role=='hybrid-rapid':
            if not (poller.ROOT/version/'Tools/Forge/fal_sketch.py').is_file():
                raise SystemExit("Missing hosted artist")
            if info.get("role")!=role and (poller.SETTINGS/"rapid-claim.json").exists():
                raise SystemExit("Drain Rapid before changing host mode")
        if mode!='check':info['role']=role
    if lane=="rapid" and not (poller.SETTINGS/"fal.key").is_file():
        raise SystemExit("Missing camera credential")
    if mode=="pin" and (poller.SETTINGS/(lane+"-claim.json")).exists():
        raise SystemExit("Active claim on "+lane)
    if mode=="roll":
        marker=poller.SETTINGS/(lane+"-claim.json")
        if marker.is_symlink():raise SystemExit("Unexpected claim path")
        if marker.exists():
            entry=poller.read(marker)
            key=entry.get("id","")
            if not poller.KEY.fullmatch(key) or not re.fullmatch("[a-f0-9]{64}",entry.get("lease","")):
                raise SystemExit("Invalid worker receipt")
            work=poller.ROOT/"jobs"/key
            pin=work/"distribution"
            if work.is_symlink() or pin.is_symlink() or not pin.is_file():
                raise SystemExit("Wait for current worker to pin its job")
            active=pin.read_text()
            if not re.fullmatch(r"forge-[a-f0-9]{20}-trellis[0-9]+",active) or not (poller.ROOT/active/"Tools/Forge/produce.py").is_file():
                raise SystemExit("Original generator unavailable")
    if mode=="check" and info["release"]!=version:
        raise SystemExit("Different release configured for "+lane)
if mode in ("pin","roll"):
    for lane,info in settings.items():
        poller.safe_json(poller.SETTINGS/(lane+".json"),dict(info,release=version))
""",lane=lanes[0])

def verify(version,lanes):
    # A live service and a correct symlink do not prove which settings the
    # running process loaded. Check its pin and current journal invocation.
    pins(version,lanes)
    ssh(f"""for lane in {' '.join(lanes)}; do
          unit="promptknight-worker@$lane.service"
          expected="PromptKnight queue $lane loaded {version}"
          for attempt in $(seq 1 30); do
            session=$(systemctl --user show "$unit" --property InvocationID --value)
            if test -n "$session" && systemctl --user is-active --quiet "$unit" &&
               journalctl --user --unit="$unit" --no-pager -o cat "_SYSTEMD_INVOCATION_ID=$session" | grep -Fxq "$expected" &&
               test "$(systemctl --user show "$unit" --property InvocationID --value)" = "$session"; then
              echo "$expected"
              break
            fi
            if test "$attempt" = 30; then echo "Could not verify $lane queue" >&2; exit 1; fi
            sleep 0.4
          done
        done""",lane=lanes[0])

def main(args):
    os.umask(0o077)
    version=args.release
    if not re.fullmatch("forge-[0-9a-f]{20}-trellis[0-9]+",version):raise SystemExit("Expected a staged release")
    lanes=["free","rapid"] if args.lane=="both" else [args.lane]
    # Check both destinations before making any changes.
    for lane in lanes:
        target(lane)
        separate(lane)
    for lane in lanes:ssh("true",lane=lane)
    for lane in lanes:install(args,lane)

def install(args,lane):
    version=args.release
    conf=".config/promptknight"
    home="demoBuild/prompts-night/"
    service="promptknight-worker@"
    lanes=[lane]
    units=" ".join(service+lane+".service" for lane in lanes)
    if args.check:return verify(version,lanes)
    # By default deploy only when idle. An explicit handover restarts the
    # outbound poller alone. A dispatched job stays in its separate scope,
    # with its original distribution and lease. Never rotate keys mid-job.
    roll=getattr(args,"handover",False)
    if roll and not args.keep_credentials:raise SystemExit("Handover requires --keep-credentials")
    idle=":;" if roll else " ".join(f"test ! -f {conf}/{lane}-claim.json;" for lane in lanes)
    ssh(f"test -f {home}{version}/Tools/Forge/produce.py; test -f {home}{version}/Tools/Forge/fal_takes.py; "
        f"mkdir -p {home}service .config/systemd/user {conf}; chmod 700 {conf} {home}service; "
        'test "$(loginctl show-user "$USER" --property Linger --value)" = yes; '
        "python3 -I -c 'import requests,sys;assert sys.version_info>=(3,11)'; "
        "command -v ffprobe; command -v ffmpeg; command -v systemd-run; "
        +idle,lane=lane)
    scripts=ROOT/"Server/worker"
    upload(home+"service/retention.py",(scripts/"retention.py").read_bytes(),lane=lane)
    upload(home+"service/studio_receipt.py",(scripts/"studio_receipt.py").read_bytes(),lane=lane)
    upload(home+"service/poller.py",(scripts/"poller.py").read_bytes(),lane=lane)
    upload(".config/systemd/user/"+service+".service",(scripts/(service+".service")).read_bytes(),lane=lane)
    if args.keep_credentials:
        pins(version,lanes,update=True,handover=roll)
    else:
        keys=env(OPS/"cloud.env")
        for lane in lanes:
            key=keys["PK_"+lane.upper()+"_KEY"]
            assert len(key)>=32
            if lane=="rapid":
                camera=env(Path.home()/".env")["FAL_KEY"]
                if not camera or len(camera)<12:raise SystemExit("Missing camera key")
                upload(conf+"/fal.key",camera.encode(),lane=lane)
            config=dict(key=key,release=version)
            if lane=="rapid":config["role"]=rapid_role()
            upload(conf+"/"+lane+".json",json.dumps(config).encode(),lane=lane)
    # A request may have arrived during the file copies. Pinned workers
    # continue using their in-memory config until a later idle deployment.
    ssh(f"systemctl --user daemon-reload; systemctl --user enable {units}; {idle} "
        f"systemctl --user restart {units}; systemctl --user is-active {units}",lane=lane)
    verify(version,lanes)

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("release")
    p.add_argument("lane",choices=["free","rapid","both"])
    mode=p.add_mutually_exclusive_group()
    mode.add_argument("--check",action="store_true",help="Verify the release loaded by each running queue without modifying it")
    mode.add_argument("--keep-credentials",action="store_true",help="Use the existing keys on each worker during an idle upgrade")
    p.add_argument("--shared-gpu",action="store_true",help="Use the free host for Rapid meshing, rigging and tracking only")
    p.add_argument("--handover",action="store_true",help="Restart only the pollers, allowing a job pinned to its original generator to continue")
    args=p.parse_args()
    if args.shared_gpu:os.environ['PK_RAPID_MODE']='hybrid'
    main(args)
