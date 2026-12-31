"""Run before a release build, OTA signing or publication."""
import os
from pathlib import Path
import subprocess
import sys

BASE = Path(__file__).resolve().parents[2]
ROOT = BASE.parent if BASE.name == 'standalone' and (BASE / 'publish/export.py').exists() else BASE


def check(image):
    image = Path(image).resolve(strict=True)
    env = dict(os.environ, GO111MODULE='off', PYTHONDONTWRITEBYTECODE='1')
    env.pop('PYTHONOPTIMIZE', None)  # test.py uses assertions
    subprocess.run([sys.executable, '-m', 'unittest', 'discover', '-s', 'tests'],
                   cwd=ROOT, env=env, check=True)
    subprocess.run([sys.executable, BASE / 'native/ota/test.py', image],
                   cwd=ROOT, env=env, check=True)
    subprocess.run(['go', 'test', '-count=1', '.'], cwd=BASE / 'ota-server',
                   env=env, check=True)


if __name__ == '__main__':
    check(sys.argv[1])
