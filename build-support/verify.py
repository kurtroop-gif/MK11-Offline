"""Offline verification of the published T57 PRX and optional signed bundle."""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import time

def check(ok, message):
    if not ok:
        raise SystemExit(message)

args=argparse.ArgumentParser()
args.add_argument('prx',type=Path)
args.add_argument('--ota',type=Path)
opts=args.parse_args()
image=opts.prx.read_bytes()
check(hashlib.sha256(image).hexdigest()=='53637592c16b7a403915e59a032c6e6d95ee2df018c997945904e01855e941f9','PRX mismatch')
print('T57 SHA-256 OK')
if opts.ota:
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
    keyfile=Path(__file__).resolve().parents[1]/'native/ota/public.h'
    key=bytes(map(int,re.search(r'\{([0-9,]+)\}',keyfile.read_text())[1].split(',')))
    check(hashlib.sha256(key).hexdigest()=='52fb69359fb6d234822fb5190a4deff8936a3c4647ba81b2021f83fb3d0798b6','Key mismatch')
    raw=opts.ota.read_bytes()
    check(len(raw)==len(image)+164,'Unexpected size')
    Ed25519PublicKey.from_public_bytes(key).verify(raw[100:164],raw[:100])
    product,version,size,expires,digest=struct.unpack('>24sIII64s',raw[:100])
    check(product.rstrip(b'\0')==b'MK11-CUSA11379-131-OTA1' and version==57,'Wrong target')
    check(size==len(image) and raw[164:]==image and digest==hashlib.sha512(image).digest(),'Payload mismatch')
    print('Ed25519 signature and payload OK')
    check(expires>time.time(),'This signed package has expired')
