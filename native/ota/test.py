from pathlib import Path
import subprocess,sys,tempfile
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from package import bundle,keybytes,PRODUCT
base=Path(__file__).resolve().parent
real=Path(sys.argv[1]).read_bytes()
assert b'game_unlockables_update_event' in real
version=int(real.split(PRODUCT+b'/')[1].split(b'\0')[0])
key=Ed25519PrivateKey.generate()
pub=keybytes(key)
with tempfile.TemporaryDirectory() as temp:
    d=Path(temp)
    exe=d/'verify'
    subprocess.run(['cc',f'-DRELEASE42={version}','-O2','-Wall','-Werror',base/'test.c',base/'monocypher.c',
                    base/'monocypher-ed25519.c','-o',exe],check=True)
    target=d/'game.prx'
    target.write_bytes(b'old')
    def test(data,expected):
        run=subprocess.run([exe],input=pub+data,cwd=d,stdout=subprocess.PIPE)
        rc=run.returncode
        if expected!=3:
            assert run.stdout.decode().strip()==(override if url.exists() else stable)
        assert rc==expected,(rc,expected)
        assert target.read_bytes()==(real if expected==2 else b'old')
        assert not (d/'game.prx.part').exists()
    valid=bundle(real,version+1,2000000001,key)
    url=d/'ota.url'
    stable='https://158.178.155.174.sslip.io/mk11-ota/stable/mk11.ota'
    override='https://updates.example.org/stable/mk11.ota'
    disabled=d/'ota.disabled'
    if version>=44:
        test(valid,2)
        target.write_bytes(b'old')
        disabled.touch()
        test(valid,3)
        url.write_text(override)
        test(valid,3)
        disabled.unlink()
        url.unlink()
        url.symlink_to("missing")
        test(valid,3)
        url.unlink()
    else:
        test(valid,3)
    url.write_text('http://invalid.test/x')
    test(valid,3)
    url.write_text('https://updates.example.org/stable/mk11.ota\n')
    for bad in [valid[:80],valid[:-1],valid[:-1]+bytes([valid[-1]^1]),valid[:101]+bytes([valid[101]^1])+valid[102:],
                bundle(real,version+1,1999999999,key),bundle(real,version+1,2000000001,Ed25519PrivateKey.generate()),
                bundle(b'x'*4096,version+1,2000000001,key)]:
        test(bad,0)
    for v in (version-1,version):
        test(bundle(real,v,2000000001,key),1)
    test(valid,2)
    assert sorted(x.name for x in d.iterdir())==['game.prx','ota.url','verify']
    print('PASS OTA configuration and install callback, HTTPS URL, signature, expiry, downgrade, truncation, digest, format and replacement')
