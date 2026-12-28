"""Review a repaired demo skin, then draw it on a different QA account.

Restricted to the disposable reference fixture. No production accounts,
payments or standings are modified. Retain old object hashes for rollback.
"""
import json, re, sys, os, shlex
from pathlib import Path
import numpy as np
from PIL import Image
from cloud import env, CREDS
from deploy import run
from smoke import ROOT,OPS,request,login
from publish import digest, call
sys.path.insert(0,str(ROOT/"Tools/Art"))
from night_bundle import bundle

def main(update):
    os.umask(0o077)
    profile,owner=login("indigo")
    assert re.fullmatch(r"pkqa_[0-9a-f]{10}",profile["username"]) and profile["email"].endswith("@example.test")
    subject=next(row for row in request(owner,"skins")["skins"] if row['title']=="Chirp Brass")
    assert subject["state"]=="ready" and subject["ownership"]=="blended"
    key=subject["id"]
    assert re.fullmatch(r"p[a-f0-9]{32}",key)
    original=ROOT/"Saved/QA/chirp41/Skins"/(key+".pns")
    repair=ROOT/"Saved/QA/antenna44/Skins"/(key+".pns")
    picture=repair.with_suffix(".png")
    with Image.open(picture) as art:
        assert art.size==(384,384) and art.format=="PNG"
        art.verify()
    a,b=bundle(original),bundle(repair)
    assert a[0]==b[0]==key and a[2]==b[2] and a[3]==b[3] and len(a[3])==51 and np.array_equal(a[5],b[5])
    assert json.loads(repair.with_suffix(".json").read_bytes())['sha256']==digest(repair)
    old=subject["digest"],subject["portrait"]
    new=digest(repair),digest(picture)
    if update and old!=new:
        assert old[0]==digest(original)
        journal=OPS/"chirp-old.json"
        if not journal.exists():journal.write_text(json.dumps(dict(id=key,old=old,new=new)))
        assert list(old)==json.loads(journal.read_text())['old']
        keys=env(CREDS)
        target=keys["PK_STORE_URL"]
        assert re.fullmatch(r"https://promptknight-assets\.[\w-]+\.workers\.dev",target)
        for group,local in (("skin",repair),("portrait",picture)):
            endpoint=f"{target}/{group}/{digest(local)}{local.suffix}"
            r=call("PUT",endpoint,keys["PK_STORE_KEY"],attempts=3,data=local.read_bytes())
            assert r.status_code==201
            assert call("GET",endpoint,keys["PK_STORE_KEY"]).content==local.read_bytes()
        # Compare-and-swap just these two immutable object pointers.
        query="""
import sqlite3,json,sys
with sqlite3.connect('/var/lib/promptknight/game.sqlite',timeout=10) as db:
    x=db.execute('''UPDATE skins SET bundle=?,portrait=?
        WHERE id=? AND uid=? AND title='Chirp Brass' AND bundle=? AND portrait=?
        AND state='ready' AND ownership='blended' AND lane='free'
        AND EXISTS (SELECT 1 FROM users WHERE users.id=skins.uid AND username=? AND email=?)''',
        json.loads(sys.argv[1]))
    if x.rowcount!=1:raise RuntimeError('QA fixture has changed')
"""
        args=[*new,key,profile['id'],*old,profile["username"],profile["email"]]
        run("sudo -nu promptknight /usr/bin/python3 -I - "+shlex.quote(json.dumps(args)),input=query.encode())
        print("Repaired trial verified against original 51 clips. R2 objects verified.")
    request(owner,'logout',{})
    other,s=login('juniper')
    assert other["id"]!=profile["id"]
    draw=request(s,"blender",dict(current="sol"))
    assert 'prompt' not in draw and 'email' not in draw and 'uid' not in draw
    if draw.get('id')!=key:
        print("Blender returned a different trial. Leave other players' creations private.")
        return
    assert (draw['digest'],draw['portrait'])==new
    for group,file in (("skin",repair),("portrait",picture)):
        data=s.get("https://promptknight.fun/v1/skins/"+key+"/"+group,timeout=30,allow_redirects=False)
        assert data.status_code==200 and data.content==file.read_bytes()
    request(s,'logout',{})
    print("Second account drew the repaired trial and verified the full game asset and portrait.")

if __name__=="__main__":main(sys.argv[1:]==["--repair-demo"])
