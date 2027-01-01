"""Keep a relay in use up. Inspect only the local PromptKnight HTTP port."""
import re
import secrets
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


def health_wave(count,pad):
    # A small group of lobby polls can keep multiple HTTP channels warm.
    # Require one successful local health response per channel. A channel
    # upgraded to a game socket cannot answer another HTTP request.
    data=subprocess.check_output(['curl','--fail','--silent','--noproxy','*','--max-time','4',
          '--parallel','--parallel-max',str(count),'--resolve','promptknight.fun:443:127.0.0.1']+
          ['https://promptknight.fun/v1/health?check='+'a'*pad]*count,timeout=6)
    return data.count(b'"ok":true')==count


def prove_http(before,active):
    # Prove use of the exact same peer set twice. Random query lengths
    # must show up byte-for-byte, with the same HTTP header overhead on
    # every socket. Refuse pool growth, single-channel reuse or a racing
    # lobby poll. No client addresses, bodies or headers are inspected.
    if not 2<=len(active)<=4 or not active.issubset(before):return False
    overhead=None
    for base in (512,1536):
        pad=base+secrets.randbelow(512)
        if not health_wave(len(active),pad):return False
        after=sockets()
        if not after or after.keys()!=before.keys():return False
        if {k for k in before if after[k]!=before[k]}!=active:return False
        deltas={after[k]-before[k]-pad for k in active}
        if len(deltas)!=1:return False
        value=deltas.pop()
        if not 100<=value<=500 or (overhead is not None and overhead!=value):return False
        overhead=value
        before=after
    time.sleep(.25)
    return sockets()==before


def pool_quiet():
    # An open game relay sends a ping every 15 s, closes on an 8 s ping
    # timeout and allows 6 s for initial authentication (relay.go). Keep
    # watching every extra connection for 35 s of unchanged byte totals.
    # Prove every active channel carries our own HTTP requests. Only
    # probe a stable pool and never accept a changed set of connections.
    first=sockets()
    if not first or len(first)>12:return False
    idle={k:time.monotonic() for k in first}
    start=time.monotonic()
    probe_after=start+35
    until=start+110
    previous=first
    while time.monotonic()<until:
        time.sleep(.4)
        now=sockets()
        if not now:return False
        t=time.monotonic()
        idle={k:(idle[k] if previous.get(k)==v else t) for k,v in now.items()}
        previous=now
        active={k for k in now if t-idle[k]<35}
        if min(t-x for x in idle.values())<.35:continue
        if len(active)>1:
            if t>=probe_after and 2<=len(active)<=4:
                if prove_http(now,active):return True
                probe_after=t+2
            continue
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
