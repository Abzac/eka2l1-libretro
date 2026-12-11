import ctypes
import json
import os
from pathlib import Path

root=Path('/mnt/mmc/N-Gage-PoC')
library=root.parent/'Roms/N-Gage'
pad='B Y Select Start Up Down Left Right A X L1 R1 L2 R2'.split()
phone='up down left right a b x y l r select start 0 1 2 3 4 5 6 7 8 9 star hash lsoft rsoft clear'.split()
os.environ['EKA_DEFAULT_KEYS']=','.join(str(phone.index(key)) for key in json.loads((root/'buttons.json').read_text()))
lib=ctypes.CDLL('./check_keys.so')
lib.check_pad.restype=ctypes.c_uint
mapped=layered=cards=0
for card in sorted(library.glob('*.mmc')):
    profile=library/'Keys'/(card.stem+'.keys')
    if not profile.exists():continue
    os.environ['NGVM_CARD_KEYS']=str(profile)
    assert lib.check_open(os.fsencode(card)),card.name
    for row in profile.read_text(encoding='utf-8-sig').splitlines():
        if not row.strip() or row.lstrip().startswith('#'):continue
        physical,guest,_=row.split(maxsplit=2)
        if guest=='layer':continue
        keys=physical.split('+')
        expected=1<<phone.index({'Select':'lsoft','Start':'rsoft'}.get(physical,guest))
        value=lib.check_pad(sum(1<<pad.index(key) for key in keys))
        assert value==expected,(card.name,physical,guest,hex(value))
        lib.check_pad(0)
        layered+=len(keys)==2
        mapped+=1
    cards+=1
os.environ.pop('NGVM_CARD_KEYS',None)
assert lib.check_open(b'/dev/shm/nonexistent-ngage-qa.mmc')
for key,n in (('Up',2),('Down',8),('Left',4),('Right',6)):
    assert not lib.check_pad(1<<13)
    assert lib.check_pad((1<<13)|(1<<pad.index(key)))==1<<(12+n)
    assert lib.check_event(3,ord(str(n)))  # RETRO_DEVICE_KEYBOARD
    assert not lib.check_pad(0)
assert not lib.check_pad(1<<13)
assert lib.check_pad(0)==1<<23 and lib.check_event(1,13)
assert not lib.check_pad(1<<12)
assert lib.check_pad((1<<12)|(1<<13))==1<<12 and lib.check_event(3,ord('0'))
assert not lib.check_pad(0)
assert lib.check_pad(1<<9)==1<<6 and lib.check_event(1,8)
assert lib.check_pad(1<<2)==1<<24 and lib.check_event(1,10)
assert lib.check_pad(1<<3)==1<<25 and lib.check_event(1,11)
print(f'{cards} installed profiles, {mapped} actions including {layered} chords. Default keypad and guest events passed.')
