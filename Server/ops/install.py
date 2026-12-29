"""Install the uploaded release without changing other sites or their services."""
from pathlib import Path
import hashlib,os,pwd,re,shutil,subprocess,sys,time,urllib.request
base=Path("/opt/promptknight")
inbox=Path(__file__).resolve().parent
os.chdir(inbox)
os.umask(0o022)
assert os.geteuid()==0 and re.fullmatch(r"/tmp/pk-[a-zA-Z0-9]+",str(inbox))
tag,mode=sys.argv[1:]
assert re.fullmatch(r"[a-f0-9]{24}",tag) and mode in ("site","full","service")
def run(*cmd):
    subprocess.run(cmd,check=True)
def install(src,dest,perms="0644"):
    next=dest.with_suffix(".pk-new")
    run("install","-m",perms,str(src),str(next))
    next.replace(dest)
def switch(dst,src):
    tmp=dst.with_name("."+dst.name+".next")
    assert src.exists() and (not dst.exists() or dst.is_symlink())
    if tmp.is_symlink():tmp.unlink()
    tmp.symlink_to(src)
    tmp.replace(dst)
def caddy():
    path=Path("/etc/caddy/Caddyfile")
    assert path.is_file() and not path.is_symlink()
    before=path.read_text()
    block=(inbox/"promptknight.caddy").read_text().strip()
    start,end=block.splitlines()[0],block.splitlines()[-1]
    if start in before:
        assert before.count(start)==before.count(end)==1
        prefix,_,rest=before.partition(start)
        text=prefix+block+rest.partition(end)[2]
    else:
        assert all(name not in before for name in ("promptknight.fun","promptknight.non.io"))
        text=before.rstrip()+"\n\n"+block+"\n"
    if before==text:return
    candidate=path.with_name(".pk-candidate")
    candidate.write_text(text)
    shutil.copymode(path,candidate)
    os.chown(candidate,path.stat().st_uid,path.stat().st_gid)
    run("caddy","validate","--config",str(candidate),"--adapter","caddyfile")
    backup=base/"backups"
    backup.mkdir(mode=0o700,exist_ok=True)
    keep=backup/("Caddyfile-"+hashlib.sha256(before.encode()).hexdigest()[:16])
    if not keep.exists():shutil.copy2(path,keep)
    assert path.read_text()==before
    candidate.replace(path)
    try:run("systemctl","reload","caddy")
    except Exception:
        shutil.copy2(keep,path)
        run("systemctl","reload","caddy")
        raise
def healthy():
    for _ in range(25):
        try:
            with urllib.request.urlopen("http://127.0.0.1:17490/v1/health",timeout=2) as r:
                if r.status==200 and b'"ok":true' in r.read():return True
        except OSError:pass
        time.sleep(.25)
    return False

if mode=="full":
    try:entry=pwd.getpwnam("promptknight")
    except KeyError:
        run("useradd","--system","--home-dir","/var/lib/promptknight","--user-group","--shell","/usr/sbin/nologin","promptknight")
        entry=pwd.getpwnam("promptknight")
    assert entry.pw_dir=="/var/lib/promptknight" and entry.pw_shell=="/usr/sbin/nologin"
else:assert healthy()
base.mkdir(exist_ok=True)
releases=base/"releases"
releases.mkdir(exist_ok=True)
release=releases/tag
if mode=="service":
    # No database migration, site, systemd, proxy or credential rewrite.
    # Release directories and the old target stay available for rollback.
    import fcntl
    current=base/"current"
    assert current.is_symlink() and (current/"promptknight").is_file()
    prior=current.resolve()
    assert prior.parent==releases and (base/"site"/"index.html").is_file()
    with (base/"change.lock").open("a") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        run("/usr/bin/python3","-I","-B",str(inbox/"idle.py"))
        assert current.resolve()==prior
        release.mkdir()
        install("promptknight",release/"promptknight","0755")
        switch(current,release)
        try:
            run("systemctl","restart","promptknight.service")
            if not healthy():raise RuntimeError("Service startup failed")
        except Exception:
            switch(current,prior)
            run("systemctl","restart","promptknight.service")
            if not healthy():raise RuntimeError("Service rollback failed")
            raise
    print("Ready",tag,mode)
    sys.exit()
# Serialize site and full updates with service-only rollouts. Never switch
# live content or secrets before verifying an idle relay on an existing install.
import fcntl
lock=(base/"change.lock").open("a")
fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
release.mkdir()
shutil.copytree(inbox/"site",release/"site")
for f in (release/"site").rglob("*"):
    assert not f.is_symlink()
    f.chmod(0o755 if f.is_dir() else 0o644)
(release/"site").chmod(0o755)
previous=(base/"site").resolve() if (base/"site").is_symlink() else None
# The Studio photo belongs to the site. A clean checkout may omit it.
# Preserve just this file when rolling forward from the deployed site.
portrait=Path("assets/jacobs-gpu.jpg")
photo=release/"site"/portrait
if previous and not photo.exists():
    source=previous/portrait
    if source.is_file() and source.resolve()==source and source.stat().st_size<=6*1024*1024:
        shutil.copyfile(source,photo)
        photo.chmod(0o644)
# The first Win64 release went live while an earlier game relay was in use.
# Keep the immutable links already handed to players across site swaps, without
# repackaging the game or copying arbitrary content out of a previous site.
if previous:
    name="PromptKnight-0.7.6-Windows-x86_64.zip"
    digest="38c8c9a529169798afa81669d89763f41a8d7c2068711f36d4cf91e450960264"
    frozen=previous/"assets"/name
    if frozen.exists():
        assert previous.parent.parent==releases and not frozen.parent.is_symlink()
        assert frozen.is_file() and not frozen.is_symlink() and frozen.stat().st_size==1066741367
        with frozen.open("rb") as stream:
            assert hashlib.file_digest(stream,"sha256").hexdigest()==digest
        target=release/"site"/"assets"/name
        os.link(frozen,target,follow_symlinks=False)
        target.with_suffix(".zip.sha256").write_text(digest+"  "+name+"\n")
if mode=="site":switch(base/"site",release/"site")
if mode=="full":
    unit=Path("/etc/systemd/system/promptknight.service")
    env=Path("/etc/promptknight.env")
    current=base/"current"
    prior=current.resolve() if current.is_symlink() else None
    assert not env.exists() or prior
    if prior:
        rollback=base/"backups"/tag
        rollback.mkdir(mode=0o700,parents=True)
        shutil.copy2(unit,rollback/"service")
        shutil.copy2(env,rollback/"settings")
    install("promptknight",release/"promptknight","0755")
    if prior:
        assert prior.parent==releases and previous is not None
        run("/usr/bin/python3","-I","-B",str(inbox/"idle.py"))
        assert current.resolve()==prior
    try:
        install("promptknight.service",unit)
        install("config",env,"0600")
        switch(current,release)
        run("systemctl","daemon-reload")
        run("systemctl","enable","promptknight.service")
        run("systemctl","restart","promptknight.service")
        if not healthy():raise RuntimeError("Server health check failed")
        switch(base/"site",release/"site")
        caddy()
    except Exception:
        if prior:
            switch(current,prior)
            if previous:switch(base/"site",previous)
            install(rollback/"service",unit)
            install(rollback/"settings",env,"0600")
            run("systemctl","daemon-reload")
            run("systemctl","restart","promptknight.service")
            if not healthy():raise RuntimeError("Service rollback failed")
        raise
print("Ready",tag,mode)
