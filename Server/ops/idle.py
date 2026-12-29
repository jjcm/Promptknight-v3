"""Keep a relay in use up. Inspect only the local PromptKnight HTTP port."""
import re
import subprocess
import time


def activity():
    # A private Caddy keepalive and an upgraded game WebSocket both appear
    # established. One idle connection alone is not proof of an idle relay.
    text=subprocess.check_output(['ss','-Htin','state','established','(','sport','=',':17490',')'],
                                 timeout=3,text=True)
    if not text.strip():return 0
    count=text.count(':17490 ')
    totals=re.findall(r'\bbytes_received:(\d+)',text)
    if count!=1 or len(totals)!=1:return None
    return int(totals[0])


def loopback():
    # Go via the local reverse proxy with normal TLS validation. If the
    # one existing connection was handed to a game, Caddy needs another
    # connection for this request. Never send or inspect a player payload.
    data=subprocess.check_output(['curl','--fail','--silent','--noproxy','*','--max-time','4',
          '--resolve','promptknight.fun:443:127.0.0.1','https://promptknight.fun/v1/health'],timeout=6)
    return b'"ok":true' in data


def quiet():
    before=activity()
    if before is None:return False
    time.sleep(2.5)
    if activity()!=before or not loopback():return False
    now=activity()
    if now is None or now<=before:return False
    time.sleep(1.)
    return now==activity()


def sockets():
    # Keep only the local port numbers and cumulative byte counts. Never
    # capture the contents of a connection or publish a player's address.
    text=subprocess.check_output(['ss','-Htin','state','established','(','sport','=',':17490',')'],
                                 timeout=3,text=True)
    peers=re.findall(r':17490\s+\S+:(\d+)',text)
    totals=re.findall(r'\bbytes_received:(\d+)',text)
    if len(peers)!=len(totals) or len(peers)!=text.count(':17490 ') or len(set(peers))!=len(peers):
        return None
    return {p:int(n) for p,n in zip(peers,totals)}


def pool_quiet():
    # An open game relay sends a ping every 15 s, closes on an 8 s ping
    # timeout and allows 6 s for initial authentication (relay.go). Keep
    # watching every extra connection for 35 s of unchanged byte totals.
    # Require the active HTTP connection to carry our own health request.
    # No parallel probes: those can themselves grow Caddy's idle pool.
    first=sockets()
    if not first or len(first)>12:return False
    idle={k:time.monotonic() for k in first}
    until=time.monotonic()+110
    previous=first
    while time.monotonic()<until:
        time.sleep(.4)
        now=sockets()
        if not now:return False
        t=time.monotonic()
        idle={k:(idle[k] if previous.get(k)==v else t) for k,v in now.items()}
        previous=now
        active={k for k in now if t-idle[k]<35}
        if len(active)>1 or min(t-x for x in idle.values())<.35:continue
        if not loopback():return False
        latest=sockets()
        if not latest or latest.keys()!=now.keys():return False
        grew={k for k in latest if latest[k]>now[k]}
        if len(grew)!=1 or not active.issubset(grew):return False
        time.sleep(.25)
        return sockets()==latest
    return False


def require_quiet():
    # A solo lobby polls every 3.8 seconds. Fixed retries can land at the
    # same point in every heartbeat. Start the full quiet test just after
    # the next HTTP exchange. Never proceed on an ambiguous socket count.
    deadline=time.monotonic()+50.
    while time.monotonic()<deadline:
        if quiet() or (activity() is None and pool_quiet()):return
        last=activity()
        until=min(deadline,time.monotonic()+5.)
        while time.monotonic()<until:
            time.sleep(.5 if last is None else .075)
            if activity()!=last:break
    raise RuntimeError("Relay is busy or cannot confirm an idle HTTP keepalive. Keep current server.")


if __name__=='__main__':
    require_quiet()
    print('PromptKnight relay idle')
