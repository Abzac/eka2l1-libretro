"""Extend only the N-Gage platform of our known MU1 frontend."""
from hashlib import sha256
from pathlib import Path
import struct
import sys

source, extension, target = map(Path, sys.argv[1:])
image = bytearray(source.read_bytes())
assert sha256(image).hexdigest() == 'b2f9e3ec404db7082ca4484e8a6ad86664dbc8f60216fd69078e63ffa56a33b3'
code = extension.read_bytes()
entry = 0x3f000
ph = struct.Struct('<8I')
rx_at, rw_at = 52 + 3*32, 52 + 4*32
rx, rw = list(ph.unpack_from(image, rx_at)), ph.unpack_from(image, rw_at)

def offset(address):
    for _, pos, va, _, size, _, _, _ in (rx, rw):
        if va <= address < va + size:
            return pos + address - va
    raise ValueError(hex(address))

def thumb_call(at, dest):
    delta = dest-at-4
    assert delta % 2 == 0 and -(1<<24) <= delta < (1<<24)
    sign, hi, lo = (delta >> 24)&1, (delta >> 23)&1, (delta >> 22)&1
    return struct.pack('<HH',0xf000 | sign<<10 | (delta>>12)&1023,
                       0xd000 | (1^hi^sign)<<13 | (1^lo^sign)<<11 | (delta>>1)&2047)

pos = rx[1] + entry - rx[2]
assert rx[1] + rx[4] <= pos < pos+len(code) < rw[1] and not any(image[pos:pos+len(code)])
assert len(code) < 256 and code.count(b'NGVM_libretro.so\0') == code.count(b'EKA2L1_libretro.so\0') == 1
image[pos:pos+len(code)] = code
rx[4] = rx[5] = pos+len(code)-rx[1]
ph.pack_into(image, rx_at, *rx)

for site in (0x1b960, 0x1f41c, 0x2bc8a, 0x2c364):
    at=offset(site)
    assert image[at:at+4] == thumb_call(site,0x2b80c)
    image[at:at+4] = thumb_call(site,entry)
old = image.index(b'ngvm_quick.so\0', rw[1])
core_ptr = rw[2]+old-rw[1]
signature = struct.pack('<7I',core_ptr,0,0,0,0,0,0)
assert image.count(signature)==1
field = image.index(signature)
assert struct.unpack_from('<I',image,field-24)==(54,) and image[offset(struct.unpack_from('<I',image,field-20)[0]):][:7]==b'N-Gage\0'
struct.pack_into('<I',image,field,entry+code.index(b'NGVM_libretro.so\0'))
struct.pack_into('<I',image,field+20,1)  # exposes Y in this platform's native game list
target.write_bytes(image)
print('N-Gage menu',sha256(image).hexdigest())
