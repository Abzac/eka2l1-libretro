import contextlib
import mmap
from pathlib import Path
from card import copy_volume

class Count:
    def __init__(self):
        self.files=self.size=0
    @contextlib.contextmanager
    def open(self, name, mode):
        assert mode=='w'
        self.files+=1
        yield self
    def write(self, data):
        self.size+=len(data)
        return len(data)

root=Path('/mnt/mmc/Roms/N-Gage')
cards=sorted(root.glob('*.mmc'))
for p in cards:
    data=Count()
    with p.open('rb') as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as image:
        copy_volume(image,data)
    print(f'{p.stem}: {data.files} files, {data.size} bytes',flush=True)
print(f'Validated FAT contents of {len(cards)} cards.')
