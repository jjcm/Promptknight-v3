"""Publish PromptKnight only. Site-only updates never bounce a running match."""
from pathlib import Path
import argparse,io,os,re,secrets,subprocess,tarfile
from cloud import ROOT,OPS,env,operator
SERVER=ROOT/"Server"
def run(cmd,**kwargs):
    HOST=operator("PK_DEPLOY_HOST")
    if not re.fullmatch(r"(?:[a-zA-Z0-9_][\w.-]*@)?[a-zA-Z0-9][a-zA-Z0-9.-]*",HOST):
        raise SystemExit("Use an SSH host alias or user@host for PK_DEPLOY_HOST")
    return subprocess.run(["ssh","-T","-oBatchMode=yes","-oConnectTimeout=12",HOST,cmd],check=True,**kwargs)
def settings():
    secrets=env(Path.home()/".env")
    keys=env(OPS/"cloud.env")
    stripe=env(OPS/"stripe.env")
    result={k:keys[k] for k in ("PK_STORE_KEY","PK_STORE_URL","PK_FREE_KEY","PK_RAPID_KEY")}
    # The CF administrative and build publisher credentials stay on the operator's machine.
    result.update({k:stripe[k] for k in ("PK_WEBHOOK","PK_PRICE_ID","PK_PRICE_CENTS")})
    result["PK_STRIPE"]=secrets["STRIPE_PROMPTKNIGHT_SECRET"]
    assert result["PK_STRIPE"].startswith(("sk_test_","rk_test_")) and result["PK_PRICE_CENTS"]=="200"
    tester=OPS/"tester-id"
    if tester.exists():
        subject=tester.read_text().strip()
        assert re.fullmatch("[0-9a-f]{32}",subject)
        result.update(PK_TEST_USER=subject)
    admin=OPS/"admin-id"
    if admin.exists():
        subject=admin.read_text().strip()
        assert re.fullmatch("[0-9a-f]{32}",subject)
        result.update(PK_ADMIN_ACCOUNT=subject)
    lab=OPS/"motion-lab-id"
    if lab.exists():
        subject=lab.read_text().strip()
        assert re.fullmatch("[0-9a-f]{32}",subject)
        result.update(PK_MOTION_LAB_ACCOUNT=subject)
    assert all(re.fullmatch(r"[a-zA-Z0-9:_\-./=+~]+",v) for v in result.values())
    return "".join(f"{k}={v}\n" for k,v in result.items()).encode()

def pack(mode):
    data=io.BytesIO()
    with tarfile.open(fileobj=data,mode="w:gz") as out:
        def add(path,name):
            assert path.is_file() and not path.is_symlink() and re.fullmatch(r"[a-zA-Z0-9_\-/\.]+",name)
            out.add(path,arcname=name,recursive=False)
        add(SERVER/"ops/install.py","install.py")
        if mode!="site":
            add(OPS/"promptknight","promptknight")
        if mode=="service":
            add(SERVER/"ops/idle.py","idle.py")
        folder=SERVER/"site"
        if mode!="service":assert (folder/"index.html").exists()
        for path in (folder.rglob("*") if mode!="service" else ()):
            if path.is_dir() or path.name.startswith("."):continue
            assert path.suffix in {".html",".css",".js",".png",".webp",".jpg",".ttf",".txt",".woff2",".svg",".mp4",".ico",".webmanifest"}
            add(path,str(path.relative_to(SERVER)))
        if mode=="full":
            for name in ("promptknight.service","promptknight.caddy"):add(SERVER/"ops"/name,name)
            payload=settings()
            desc=tarfile.TarInfo("config")
            desc.mode=0o600
            desc.size=len(payload)
            out.addfile(desc,io.BytesIO(payload))
    return data.getvalue()
def main(mode):
    os.umask(0o077)
    if mode!="site":
        roster={line.split(',')[0] for line in (ROOT/"Content/Wardrobe/Exposure.pnt").read_text().splitlines()}
        assert roster==set(re.findall(r'"([a-z0-9_]+)":\s*true',(SERVER/"stock.go").read_text())), "Synchronize the staged skin catalog first"
        subprocess.run(["go","test","-timeout","90s","./..."],cwd=SERVER,check=True)
        subprocess.run(["go","build","-trimpath","-ldflags=-s -w","-o",str(OPS/"promptknight"),"."],
           env=dict(os.environ,GOOS="linux",GOARCH="amd64",CGO_ENABLED="0"),cwd=SERVER,check=True)
    data=pack(mode)
    remote=run("umask 077; mktemp -d /tmp/pk-XXXXXXXXXX",capture_output=True,text=True).stdout.strip()
    assert re.fullmatch(r"/tmp/pk-[a-zA-Z0-9]{10}",remote)
    try:
        tag=secrets.token_hex(12)
        run(f"set -eu; umask 077; cd {remote}; tar -xzf -; sudo -n /usr/bin/python3 -I install.py {tag} {mode}",input=data)
    finally:
        # Only the private scratch directory created by this transfer.
        run(f"python3 -I -c 'import shutil;shutil.rmtree(\"{remote}\")'")
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("mode",choices=("full","site","service"))
    main(p.parse_args().mode)
