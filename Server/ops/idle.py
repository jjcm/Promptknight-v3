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


def require_quiet():
    # A solo lobby polls every 3.8 seconds. Fixed retries can land at the
    # same point in every heartbeat. Start the full quiet test just after
    # the next HTTP exchange. Never proceed on an ambiguous socket count.
    deadline=time.monotonic()+50.
    while time.monotonic()<deadline:
        if quiet():return
        last=activity()
        until=min(deadline,time.monotonic()+5.)
        while time.monotonic()<until:
            time.sleep(.5 if last is None else .075)
            if activity()!=last:break
    raise RuntimeError("Relay is busy or cannot confirm an idle HTTP keepalive. Keep current server.")


if __name__=='__main__':
    require_quiet()
    print('PromptKnight relay idle')
