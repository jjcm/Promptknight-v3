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
def pins(version,lanes,*,update=False):
    # Never copy worker or camera keys in either direction for routine updates.
    if (not re.fullmatch("forge-[0-9a-f]{20}-trellis[0-9]+",version) or
            not lanes or not all(k in ("free","rapid") for k in lanes)):
        raise ValueError("Unknown release or queue")
    mode="pin" if update else "check"
    ssh(f"cd demoBuild/prompts-night/service; python3 -I -B - {mode} {version} {' '.join(lanes)}",b"""
import sys
from pathlib import Path
sys.path.insert(0,str(Path.cwd()))
import poller
mode,version,*lanes=sys.argv[1:]
settings={lane:poller.config(lane) for lane in lanes}
for lane,info in settings.items():
    if len(info["key"])<32:
        raise SystemExit("Missing worker credential")
    if lane=="rapid" and not (poller.SETTINGS/"fal.key").is_file():
        raise SystemExit("Missing camera credential")
    if mode=="pin" and (poller.SETTINGS/(lane+"-claim.json")).exists():
        raise SystemExit("Active claim on "+lane)
    if mode=="check" and info["release"]!=version:
        raise SystemExit("Different release configured for "+lane)
if mode=="pin":
    for lane,info in settings.items():
        poller.safe_json(poller.SETTINGS/(lane+".json"),dict(info,release=version))
""")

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
        done""")

def main(args):
    os.umask(0o077)
    version=args.release
    if not re.fullmatch("forge-[0-9a-f]{20}-trellis[0-9]+",version):raise SystemExit("Expected a staged release")
    conf=".config/promptknight"
    home="demoBuild/prompts-night/"
    service="promptknight-worker@"
    lanes=["free","rapid"] if args.lane=="both" else [args.lane]
    units=" ".join(service+lane+".service" for lane in lanes)
    if args.check:return verify(version,lanes)
    # Never switch a worker with an outstanding claim. Jobs remain pinned
    # to their original immutable release through distribution on disk.
    ssh(f"test -f {home}{version}/Tools/Forge/produce.py; test -f {home}{version}/Tools/Forge/fal_takes.py; "
        f"mkdir -p {home}service .config/systemd/user {conf}; chmod 700 {conf} {home}service; "
        'test "$(loginctl show-user "$USER" --property Linger --value)" = yes; '
        "python3 -I -c 'import requests,sys;assert sys.version_info>=(3,11)'; "
        "command -v ffprobe; command -v ffmpeg; command -v systemd-run; "
        +" ".join(f"test ! -f {conf}/{lane}-claim.json;" for lane in lanes))
    scripts=ROOT/"Server/worker"
    upload(home+"service/retention.py",(scripts/"retention.py").read_bytes())
    upload(home+"service/poller.py",(scripts/"poller.py").read_bytes())
    upload(".config/systemd/user/"+service+".service",(scripts/(service+".service")).read_bytes())
    if args.keep_credentials:
        pins(version,lanes,update=True)
    else:
        keys=env(OPS/"cloud.env")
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
    verify(version,lanes)

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("release")
    p.add_argument("lane",choices=["free","rapid","both"])
    mode=p.add_mutually_exclusive_group()
    mode.add_argument("--check",action="store_true",help="Verify the release loaded by each running queue without modifying it")
    mode.add_argument("--keep-credentials",action="store_true",help="Use the existing keys on Sabin during an idle upgrade")
    main(p.parse_args())
