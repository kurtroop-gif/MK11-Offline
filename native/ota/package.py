"""Offline signing only. No network access or automatic publication."""
import argparse
from hashlib import sha512
from pathlib import Path
import re
import struct
import time
from cryptography.hazmat.primitives.serialization import Encoding,PublicFormat,load_pem_private_key

PRODUCT=b'MK11-CUSA11379-131-OTA1'
ROOT=Path(__file__).resolve().parents[2]

def keybytes(key):
    return key.public_key().public_bytes(Encoding.Raw,PublicFormat.Raw)

def bundle(image,version,expires,key):
    header=struct.pack('>24sIII64s',PRODUCT,version,len(image),expires,sha512(image).digest())
    return header+key.sign(header)+image

def release(image,key):
    if not (4096<=len(image)<=16*1024*1024 and image.startswith(b'\x4f\x15\x3d\x1d')):
        raise ValueError('Invalid PS4 module')
    versions=re.findall(PRODUCT+rb'/(\d+)\x00',image)
    if len(versions)!=1 or keybytes(key) not in image:
        raise ValueError('Missing or ambiguous release ID or wrong signing key')
    return int(versions[0])

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('image',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--key',type=Path,required=True)
    args=parser.parse_args()
    from preflight import check
    check(args.image)
    key=load_pem_private_key(args.key.read_bytes(),None)
    image=args.image.read_bytes()
    version=release(image,key)
    payload=bundle(image,version,int(time.time())+90*86400,key)
    with args.output.open('xb') as f:
        f.write(payload)
    print('Signed local bundle',version,len(payload))
