"""Publish a shorter update between two already tested installations.

    .venv/bin/python Server/ops/direct.py stage mac 0.7.0 0.7.1 0.7.2
    .venv/bin/python Server/ops/direct.py publish mac 0.7.0 0.7.1 0.7.2

List every adjacent step, oldest first. The local delta builder verifies
their signatures and installation hashes. The server independently checks
them at delivery time. The ordinary steps remain available.
"""
import argparse
from itertools import pairwise
import json
import os
from pathlib import Path
import shlex

import publish

# Keep in sync with pkpatch.MaxSteps. Both the builder and server verify the chain.
MAX_STEPS = 8


def records(platform, versions):
    if platform not in ('mac','linux','windows') or not 3<=len(versions)<=MAX_STEPS+1:
        raise ValueError("Choose one platform and two to eight consecutive updates")
    for a,b in pairwise(versions):
        publish.check(publish.version_tuple(a)<publish.version_tuple(b),"Expected increasing versions")
    receipt=[]
    for a,b in pairwise(versions):
        file=publish.OUTPUT/f"PromptKnight-{platform}-{a}-to-{b}.pkd.json"
        data=json.loads(file.read_bytes())
        v=data["release"]
        publish.check((v["from"],v["to"],v["platform"])==(a,b,platform),"Update record mismatch")
        receipt.append(data)
    return receipt


def archive(platform, version):
    suffix=publish.SUFFIX[platform]
    file=publish.OUTPUT/f"PromptKnight-{version}-{suffix}"
    release=json.loads(file.with_suffix(".json").read_bytes())
    publish.check(version==release["version"] and file.stat().st_size==release["bytes"] and
                  publish.digest(file)==release["sha256"],"Different published archive")
    return file,release


def promote(index,receipt,release):
    # This transaction cannot advance the release pointer or replace an
    # ordinary step. Refuse to attach an incomplete or stale route.
    script=f"MAX_STEPS={MAX_STEPS}\n"+r"""
import json,os,pathlib,re,sys,tempfile
record,steps,release=json.load(sys.stdin)
assert 2<=len(steps)<=MAX_STEPS
v=record["release"]
assert set(record)=={'release','signature'} and re.fullmatch(r'[A-Za-z0-9+/]{86}==',record['signature'])
assert v['format']=='PromptKnight/delta-1' and type(v['bytes']) is int and 0 < v['bytes'] <= 12 << 30
assert re.fullmatch(r'[0-9a-f]{64}',v['sha256'])
platform,source,goal=v['platform'],v['from'],v['to']
assert platform in ('mac','linux','windows')
root=pathlib.Path('/var/lib/promptknight')
current=root/('release.json' if platform=='mac' else 'release-'+platform+'.json')
assert json.loads(current.read_bytes())==release and release['version']==goal
assert v['notarized']==release.get('notarized',False)
origin,tree,total=source,v['base'],0
for part in steps:
    assert re.fullmatch(r'[0-9]{1,7}\.[0-9]{1,7}\.[0-9]{1,7}',origin)
    assert json.loads((root/f'delta-{platform}-{origin}.json').read_bytes())==part
    delivery=part['release']
    assert delivery['platform']==platform and delivery['from']==origin and delivery['base']==tree
    origin,tree=delivery['to'],delivery['target']
    total+=delivery['bytes']
assert origin==goal and tree==v['target'] and v['installed']==delivery['installed']
assert re.fullmatch(r'[0-9]{1,7}\.[0-9]{1,7}\.[0-9]{1,7}',goal)
assert delivery['notarized']==v['notarized'] and v['bytes']<min(total,release['bytes'])
dest=root/f'direct-{platform}-{source}-to-{goal}.json'
with tempfile.NamedTemporaryFile(dir=root) as stream:
    stream.write(json.dumps(record).encode())
    stream.flush()
    os.fsync(stream.fileno())
    try:os.link(stream.name,dest)
    except FileExistsError:assert json.loads(dest.read_bytes())==record
    fd=os.open(root,os.O_RDONLY)
    try:os.fsync(fd)
    finally:os.close(fd)
"""
    publish.run("sudo -nu promptknight /usr/bin/python3 -I -c "+shlex.quote(script),
                input=json.dumps([index,receipt,release]).encode())


def main(action,platform,versions):
    os.umask(0o077)
    receipt=records(platform,versions)
    old=versions[0]
    new=versions[-1]
    path,release=archive(platform,new)
    _,previous=archive(platform,old)
    if action=="stage":
        file,index=publish.make_delta(path,release,platform,previous,history=receipt)
        print(file.name,index['release']['bytes'],"bytes. Adjacent updates",
              sum(step['release']['bytes'] for step in receipt),flush=True)
        return
    if action!="publish":raise ValueError("Choose stage or publish")
    file=publish.OUTPUT/f"PromptKnight-{platform}-{old}-to-{new}.pkd"
    index=json.loads(Path(str(file)+'.json').read_bytes())
    patch=index['release']
    publish.check((patch['platform'],patch['from'],patch['to'])==(platform,old,new)
                  and patch['base']==receipt[0]['release']['base'] and patch['target']==receipt[-1]['release']['target']
                  and patch['bytes']==file.stat().st_size and patch['sha256']==publish.digest(file),
                  "Staged direct update changed")
    with publish.requests.get(publish.ORIGIN+"/v1/release",timeout=30,allow_redirects=False) as r:
        publish.check(r.status_code==200 and r.json().get(platform)==release,"Target is not the public release")
    publish.upload(file,patch,platform,delta=True)
    promote(index,receipt,release)
    publish.check_delta(index)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('action',choices=['stage','publish'])
    cli.add_argument('platform',choices=['mac','linux','windows'])
    cli.add_argument('versions',nargs='+')
    args=cli.parse_args()
    main(args.action,args.platform,args.versions)
