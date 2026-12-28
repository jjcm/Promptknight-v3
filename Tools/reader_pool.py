"""Share immutable starter models across local Sabin releases.

Never link a training directory or a player's weights. The pool holds its
own read-only copies under their content digests. Existing releases are
checked byte for byte before an optional conversion. A running reader can
continue using its open file descriptor across an atomic replacement.
"""
import argparse
from contextlib import contextmanager
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import tempfile

CORE={'people','paws2','coils','wings'}
EXTRA={'legs6','legs8','hover','serpent'}


def need(ok,msg):
    if not ok:raise ValueError(str(msg))


def sha(path):
    h=hashlib.sha256()
    with path.open('rb') as f:
        for b in iter(lambda:f.read(4<<20),b''):
            h.update(b)
    return h.hexdigest()


def normal(path,directory=False):
    s=path.lstat()
    need((stat.S_ISDIR if directory else stat.S_ISREG)(s.st_mode) and s.st_uid==os.getuid(),path)
    return s


def stable(path):
    s=normal(path)
    return (s.st_dev,s.st_ino,s.st_size,s.st_mtime_ns,s.st_ctime_ns)


def verify(path,digest):
    before=stable(path)
    need(sha(path)==digest and before==stable(path),f'Wrong or changing content in {path}')
    return before


def model_set(root,revision):
    need(re.fullmatch('trellis[0-9]+',revision),revision)
    src=root/'practice'/revision/'Readers'
    for path in (root/'practice',src.parent,src):normal(path,True)
    record=src/'lineage.json'
    normal(record)
    doc=json.loads(record.read_text())
    need(doc['revision']==revision,record)
    models=doc['models']
    need(CORE<=set(models)<=CORE|EXTRA,record)
    result={}
    for key,entry in sorted(models.items()):
        need(entry['generator']=='TRELLIS.2' and entry['actors'] and
             all('_meshy' not in a['actor'] for a in entry['actors']),key)
        digest=entry['sha256']
        need(re.fullmatch('[0-9a-f]{64}',digest),key)
        model=src/(key+'.pt')
        verify(model,digest)
        result[model]=digest
    return record,result


def snapshot(src,target,digest):
    """Use a fresh inode regardless of how the original model is maintained."""
    with tempfile.NamedTemporaryFile(dir=target.parent,prefix='.incoming-',delete=False) as dst:
        temp=Path(dst.name)
        try:
            with src.open('rb') as f:shutil.copyfileobj(f,dst,4<<20)
            dst.flush()
            os.fsync(dst.fileno())
            os.fchmod(dst.fileno(),0o444)
            verify(temp,digest)
            os.link(temp,target)
        finally:temp.unlink(missing_ok=True)


def available(p):
    return p.exists() or p.is_symlink()


def bind(pool,target,observed):
    if observed is None:
        os.link(pool,target)
    else:
        # A changing or unrelated file must never be replaced. All cooperating
        # writers hold the same lock. Place the temporary link on this volume.
        with tempfile.TemporaryDirectory(dir=target.parent,prefix='.share-') as scratch:
            link=Path(scratch)/'model'
            os.link(pool,link)
            need(stable(target)==observed,target)
            os.replace(link,target)
    need(target.samefile(pool),target)


@contextmanager
def locked(root):
    descriptor=os.open(root,os.O_RDONLY|os.O_DIRECTORY)
    try:
        fcntl.flock(descriptor,fcntl.LOCK_EX)
        yield
    finally:os.close(descriptor)


def run(root,revision,stage=None,share=False,skip=()):
    normal(root,True)
    mask='forge-[0-9a-f]{20}-'+re.escape(revision)
    if stage:need(re.fullmatch(mask,stage) and not share,stage)
    record,models=model_set(root,revision)
    cache=root/'.reader-pool'
    writing=share or stage is not None
    if writing:cache.mkdir(mode=0o700,exist_ok=True)
    if available(cache):normal(cache,True)
    # Lock the containing directory even on the first install.
    with locked(root):
        stats=dict(revision=revision,stages=0,existing_links=0,identical_copies=0,new_links=0,
                   copied_bytes=0,replaceable_bytes=0,excluded=[],changed=[])
        current=(root/'forge').resolve()
        roots=[root/stage] if stage else sorted(root.glob('forge-*-'+revision))
        banks={}
        for src,digest in models.items():
            path=cache/(digest+'.pt')
            if available(path):
                verify(path,digest)
                need(normal(path).st_mode&0o222==0,path)
            elif writing:
                snapshot(src,path,digest)
                stats['copied_bytes']+=src.stat().st_size
            banks[src]=path
        for release in roots:
            if not re.fullmatch(mask,release.name):continue
            if (not stage and release.resolve()==current) or release.name in skip:
                stats['excluded'].append(release.name)
                continue
            normal(release,True)
            folder=release/'Readers'
            normal(folder,True)
            meta=folder/record.name
            if available(meta):
                normal(meta)
                if meta.read_bytes()!=record.read_bytes():
                    need(not stage,meta)
                    stats['changed'].append(release.name)
                    continue
            elif not stage:
                stats['excluded'].append(release.name)
                continue
            replacements=[]
            already=0
            for src,digest in models.items():
                target=folder/src.name
                path=banks[src]
                if not available(target):
                    if stage:replacements.append((path,target,None))
                    continue
                st=normal(target)
                if available(path) and target.samefile(path):
                    already+=1
                    continue
                marker=verify(target,digest)
                # Never take over an unrelated hardlink or repoint the active stage.
                if st.st_nlink==1 and release.resolve()!=current:
                    replacements.append((path,target,marker))
            if not stage and len(replacements)+already!=len(models):
                stats['excluded'].append(release.name)
                continue
            stats['stages']+=1
            stats['existing_links']+=already
            for path,target,observed in replacements:
                if observed:
                    stats['replaceable_bytes']+=observed[2]
                    stats['identical_copies']+=1
                if writing:
                    bind(path,target,observed)
                    stats['new_links']+=1
            if stage and not available(meta):snapshot(record,meta,sha(record))
            if writing:print(release.name,'linked',len(replacements),'existing',already,flush=True)
        return stats


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('revision')
    g=ap.add_mutually_exclusive_group()
    g.add_argument('--stage')
    g.add_argument('--share',action='store_true')
    ap.add_argument('--skip',action='append',default=[])
    opt=ap.parse_args()
    print(json.dumps(run(Path.cwd(),**vars(opt)),sort_keys=True))
