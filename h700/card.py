"""Convert the handheld's FAT MMC images to a ZIP accepted by EKA2L1."""
import hashlib
import mmap
import os
from pathlib import Path
import struct
import tempfile
import zipfile


def card_digest(card):
    digest = hashlib.sha256()
    with card.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def copy_volume(image, archive):
    def u16(pos):
        return struct.unpack_from('<H', image, pos)[0]

    def u32(pos):
        return struct.unpack_from('<I', image, pos)[0]

    sector, sectors_per_cluster = u16(11), image[13]
    reserved, fats, entries = u16(14), image[16], u16(17)
    fat_sectors, total = u16(22) or u32(36), u16(19) or u32(32)
    if (image[510:512] != b'\x55\xaa' or sector not in (512, 1024, 2048, 4096)
            or not sectors_per_cluster or sectors_per_cluster & (sectors_per_cluster - 1)
            or not reserved or not fats or not fat_sectors or total * sector > len(image)):
        raise ValueError('Unsupported MMC volume header')
    root = sector * (reserved + fats * fat_sectors)
    first = root + ((entries * 32 + sector - 1) // sector) * sector
    cluster_size = sector * sectors_per_cluster
    count = (total * sector - first) // cluster_size
    bits = 12 if count < 4085 else (16 if count < 65525 else 32)
    end = {12: 0xff8, 16: 0xfff8, 32: 0xffffff8}[bits]
    claimed, names = set(), set()

    def clusters(number):
        while number < end:
            if not 2 <= number < count + 2 or number in claimed:
                raise ValueError('Invalid or overlapping MMC cluster chain')
            claimed.add(number)
            offset = first + (number - 2) * cluster_size
            yield image[offset:offset + cluster_size]
            pos = reserved * sector + number * bits // 8
            if bits == 32:
                number = u32(pos) & 0x0fffffff
            elif bits == 16:
                number = u16(pos)
            else:
                number = (u16(pos) >> (4 if number & 1 else 0)) & 0xfff

    def directory(data, prefix):
        fragments = {}
        for offset in range(0, len(data), 32):
            entry = data[offset:offset + 32]
            if entry[0] == 0:
                break
            if entry[0] == 229:
                fragments.clear()
                continue
            attr = entry[11]
            if attr == 15:
                if entry[0] & 64:
                    fragments.clear()
                fragments[entry[0] & 31] = entry[1:11] + entry[14:26] + entry[28:32]
                continue
            name = (entry[:8].decode('cp437').rstrip() + '.' + entry[8:11].decode('cp437').rstrip()).rstrip('.')
            if fragments:
                name = b''.join(fragments[i] for i in sorted(fragments)).decode('utf-16le').split('\0')[0].rstrip('\uffff')
                fragments.clear()
            if attr & 8 or entry[:11] in (b'.          ', b'..         '):
                continue
            if not name or name in ('.', '..') or any(c in name for c in ('/', '\\', ':', '\0')):
                raise ValueError('Invalid name in MMC')
            path = prefix + name
            if path.casefold() in names:
                raise ValueError('Duplicate name in MMC: ' + path)
            names.add(path.casefold())
            number = int.from_bytes(entry[26:28], 'little')
            if bits == 32:
                number |= int.from_bytes(entry[20:22], 'little') << 16
            if attr & 16:
                directory(b''.join(clusters(number)), path + '/')
                continue
            left = int.from_bytes(entry[28:32], 'little')
            with archive.open(path, 'w') as dest:
                for block in clusters(number) if number else ():
                    part = block[:left]
                    dest.write(part)
                    left -= len(part)
            if left:
                raise ValueError('Truncated file in MMC: ' + path)

    directory(b''.join(clusters(u32(44))) if bits == 32 else image[root:root + entries * 32], '')
    if not any('/apps/' in name and name.endswith('.app') for name in names):
        raise ValueError('No Symbian game application on this card')


def rebase_index(archive, final_archive=None):
    """Keep installed files on E when the containing save directory moves."""
    index=archive.parent/'libretro-content.txt'
    if not index.is_file(): return
    final=str(final_archive or archive)
    suffix=archive.parts[-3:]  # title, original MMC hash, card.zip
    size=str(archive.stat().st_size)
    original=index.read_bytes()
    lines=original.decode('utf-8').splitlines(keepends=True)
    changed=False
    for i,line in enumerate(lines):
        fields=line.rstrip('\r\n').split(' ',2)
        if len(fields)!=3:continue
        uid,recorded_size,path=fields
        if (recorded_size==size and path!=final and Path(path).parts[-3:]==suffix
                and 0<len(uid)<=8 and all(c in '0123456789abcdefABCDEF' for c in uid)):
            lines[i]=f'{uid} {size} {final}\n'
            changed=True
    if changed:
        with tempfile.NamedTemporaryFile(dir=index.parent,delete=False) as out:
            temp=Path(out.name)
            try:
                out.write(''.join(lines).encode('utf-8'));out.flush();os.fsync(out.fileno())
                os.replace(temp,index)
            finally:temp.unlink(missing_ok=True)

def prepare_card(card, games):
    # Keep writable C and E private to the game and its particular card revision.
    dest = games / card.stem / card_digest(card)
    dest.mkdir(parents=True, exist_ok=True)
    archive = dest / 'card.zip'
    if not archive.is_file():
        with tempfile.NamedTemporaryFile(dir=dest, prefix='.card-', delete=False) as out:
            tmp = Path(out.name)
        try:
            with card.open('rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as image:
                with zipfile.ZipFile(tmp, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=1) as z:
                    copy_volume(image, z)
            os.replace(tmp, archive)
        finally:
            tmp.unlink(missing_ok=True)
    rebase_index(archive)
    return dest, archive
