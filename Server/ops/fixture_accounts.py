"""Match operator-owned QA fixtures to the reporting flag by immutable identity.

Defaults to a counts-only dry run. The server receives only fingerprints,
never a saved credential, login token, profile or player name.
"""
import argparse
import hashlib
import inspect
import json
import re
import subprocess
from cloud import OPS


def fingerprint(uid,name,mail):
    if not (isinstance(uid,str) and re.fullmatch('[a-f0-9]{32}',uid)
            and isinstance(name,str) and re.fullmatch('pkqa_[a-f0-9]{10}',name)
            and mail==name+'@example.test'):
        return None
    return hashlib.sha256((uid+'|'+name+'|'+mail).encode('ascii')).hexdigest()


def identify(profiles):
    matches=set()
    for profile in profiles:
        digest=fingerprint(profile.get('id'),profile.get('username'),profile.get('email'))
        if not digest:raise ValueError('Unexpected QA account. No change.')
        matches.add(digest)
    return sorted(matches)


def saved():
    for p in sorted(OPS.glob('fixture-*.json')):
        if p.is_symlink() or not p.is_file() or p.stat().st_mode&0o077:
            raise ValueError('Expected private fixture files')
        record=json.loads(p.read_bytes())
        if record.get('id'):yield record


def reconcile(db,targets,write):
    import time
    if not targets or any(not re.fullmatch('[0-9a-f]{64}',x) for x in targets):
        raise ValueError('Expected QA fixture digests')
    with db:
        if write:db.execute('BEGIN IMMEDIATE')
        rows=db.execute("""SELECT id,username,email FROM users
                   WHERE username GLOB 'pkqa_*' AND email=username||'@example.test'""")
        found={uid for uid,name,mail in rows if fingerprint(uid,name,mail) in targets}
        if len(found)!=len(set(targets)):
            raise ValueError('Server and operator fixture records differ. No change.')
        marked=0
        if write:
            for uid in found:
                result=db.execute("""INSERT INTO account_kinds(uid,kind,source,changed)
                     VALUES(?,'test','fixture',?) ON CONFLICT(uid) DO NOTHING""",(uid,int(time.time())))
                marked+=result.rowcount
        return dict(verified=len(found),added=marked)


def sync(profiles,write=False):
    from deploy import run
    targets=identify(profiles)
    if not targets:return dict(verified=0,added=0)
    source='import sqlite3,re,hashlib,json\n'+inspect.getsource(fingerprint)+inspect.getsource(reconcile)
    source+=f"""
db=sqlite3.connect("file:/var/lib/promptknight/game.sqlite?mode={'rw' if write else 'ro'}",uri=True,timeout=8)
db.execute('PRAGMA foreign_keys=ON')
print(json.dumps(reconcile(db,{targets!r},{write!r})))
"""
    reply=run('sudo -n -u promptknight python3 -IB -',input=source,text=True,stdout=subprocess.PIPE)
    return json.loads(reply.stdout)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply',action='store_true',help='Mark verified QA fixtures. Keep explicit administrator choices.')
    print(sync(saved(),write=parser.parse_args().apply))
