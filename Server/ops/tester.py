"""Stage one sandbox tester for the next deployment. Never enables live mode."""
from argparse import ArgumentParser
import os,re,subprocess,tempfile
from cloud import OPS,env
from deploy import run
from pathlib import Path

LOOKUP = r"""
import sqlite3,sys
db=sqlite3.connect("file:/var/lib/promptknight/game.sqlite?mode=ro",uri=True,timeout=5)
db.execute("PRAGMA query_only=ON")
if sys.argv[1]=="username":
    data=db.execute("SELECT id FROM users WHERE username=?",(sys.argv[2],)).fetchone()
else:
    data=db.execute("SELECT id FROM users WHERE id=?",(sys.argv[2],)).fetchone()
if data:print(data[0])
"""
def lookup(field,value):
    pattern="^[A-Za-z0-9_]{3,18}$" if field=="username" else "^[a-f0-9]{32}$"
    if field not in ("username","id") or not re.fullmatch(pattern,value):raise SystemExit("Invalid account")
    result=run(f"sudo -n -u promptknight /usr/bin/python3 -I - {field} {value}",
        input=LOOKUP,stdout=subprocess.PIPE,text=True).stdout.strip()
    if not re.fullmatch(r"[a-f0-9]{32}",result):raise SystemExit("Account not found.")
    return result

def select(name=None,disable=False):
    if not env(Path.home()/".env").get("STRIPE_PROMPTKNIGHT_SECRET","").startswith(("sk_test_","rk_test_")):
        raise SystemExit("This selector is only for Stripe sandbox accounts.")
    dest=OPS/"tester-id"
    if dest.is_symlink():raise SystemExit("Invalid tester file")
    if disable:
        dest.unlink(missing_ok=True)
    elif name:
        uid=lookup("username",name)
        with tempfile.NamedTemporaryFile(mode="w",dir=OPS,delete=False) as out:
            out.write(uid+"\n")
        os.replace(out.name,dest)
    else:
        if not dest.exists():print("No sandbox tester staged.");return
        lookup("id",dest.read_text().strip())
        print("One registered sandbox tester staged. Live charges disabled.")
        return
    print("Staged. Run deploy.py full between matches for the change to take effect.")

if __name__=="__main__":
    os.umask(0o077)
    p=ArgumentParser(description=__doc__)
    opt=p.add_mutually_exclusive_group()
    opt.add_argument("--username")
    opt.add_argument("--disable",action="store_true")
    args=p.parse_args()
    select(args.username,args.disable)
