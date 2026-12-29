"""Profile an offline drop alongside an idle lobby on a second Xvfb display."""
import argparse
import os
from pathlib import Path
import subprocess
import time


def run(game, lobby, cold, output):
    """Reuse only the NVIDIA cache from one solo cold launch for both games."""
    driver = Path(__file__).with_name('linux_drop.sh')
    idle = output / 'lobby'
    output.mkdir(mode=0o700)
    with (output / 'lobby.log').open('xb') as log:
        cmd = ['bash', driver, lobby, idle, 'idle', cold]
        with subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT) as background:
            try:
                deadline = time.monotonic() + 95
                while not (idle / 'ready').is_file():
                    if background.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError('Idle game did not start. Check lobby.log.')
                    time.sleep(.3)
                subprocess.run(['bash', driver, game, output / 'match', 'measure', cold],
                               check=True, timeout=135)
            finally:
                if idle.is_dir():
                    (idle / 'finish').touch()
                try:
                    background.wait(timeout=15)
                except subprocess.TimeoutExpired:
                    background.terminate()
                    raise
            if background.returncode:
                raise RuntimeError('Idle game failed. Check lobby.log.')


if __name__ == "__main__":
    os.umask(0o077)
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('game', type=Path, help='Extracted player for the active match')
    cli.add_argument('lobby', type=Path, help='Extracted player for the background lobby')
    cli.add_argument('cold', type=Path, help='First launch profile from linux_drop.sh')
    cli.add_argument('output', type=Path, help='New private directory')
    run(**vars(cli.parse_args()))
