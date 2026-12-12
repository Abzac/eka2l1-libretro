"""Launch an N-Gage folder or MMC with EKA2L1 on the SP."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from card import prepare_card
from control import config_value, set_softness
from save_layout import save_root

KEYS = 'up down left right a b x y l r select start 0 1 2 3 4 5 6 7 8 9 star hash lsoft rsoft clear'.split()


def saved_presets(root):
    return [root/'home/EKA2L1/EKA2L1.glslp',
            root/'appearance/shaders/presets/EKA2L1/EKA2L1.glslp',
            root/'home/retroarch/config/EKA2L1/EKA2L1.glslp']


def play(root, card, profile, env, log, *, package=None, saves=None, display=None, shared=None):
    package = package or root/'eka2l1'
    base = package/'system/eka2l1'
    is_folder = card.is_dir()
    env = dict(env)
    env.pop('EKA_FOLDER_SYSTEM', None)
    shared = shared or save_root(root)/(card.name if is_folder else card.stem)
    (shared/'C').mkdir(parents=True,exist_ok=True)
    if not is_folder:
        store, archive = prepare_card(card, saves if saves is not None else save_root(root)/'EKA2L1')
    content = card
    options = json.loads((root/'buttons.json').read_text(encoding='utf-8-sig'))
    if len(options) != 14:
        raise ValueError('Invalid default N-Gage keypad')
    guide_source = profile or root/'buttons.json'
    if display is None:
        preset = subprocess.check_output(['/bin/sh',str(root/'appearance/session.sh')],
                                         env=env,stderr=log,text=True).strip()
    else:
        preset = str(root/'appearance/shaders/N-Gage-Session.glslp') if config_value(display,'video_shader_enable')=='true' else ''
    before = {p:p.read_bytes() if p.is_file() else None for p in saved_presets(root)}
    with tempfile.TemporaryDirectory(prefix='ngage-eka-',dir='/dev/shm') as temp:
        run = Path(temp)
        sym = run/'system/eka2l1'
        (sym/'drives').mkdir(parents=True)
        for folder in ('roms','resources','patch'):
            (sym/folder).symlink_to(base/folder)
        (sym/'drives/z').symlink_to(base/'drives/z')
        shutil.copyfile(base/'devices.yml',sym/'devices.yml')
        (sym/'drives/c').symlink_to(shared/'C')
        if is_folder:
            from library_scan import application, card_root, uid
            content = application(card)
            archive = run/'game.eka2l1'
            archive.write_text('uid: 0x%08x\n' % uid(content))
            (sym/'drives/d').mkdir()
            drive_e = card_root(card)
            if drive_e == card:
                # Legacy layout exposes only System and keeps guest-created root files.
                drive_e = shared/'EKA2L1-E'
                (drive_e/'System').mkdir(parents=True, exist_ok=True)
                env['EKA_FOLDER_SYSTEM'] = str((card/content.relative_to(card).parts[0]).resolve())
            (sym/'drives/e').symlink_to(drive_e.resolve(), target_is_directory=True)
        else:
            for disk in ('d','e'):
                (store/disk).mkdir(exist_ok=True)
                (sym/'drives'/disk).symlink_to(store/disk)
            index=store/'libretro-content.txt'
            index.touch(exist_ok=True)
            (sym/index.name).symlink_to(index)
        mesa=run/'mesa'
        mesa.mkdir()
        for name,library in (('libEGL.so.1','libEGL.so.1.1.0'),('libGL.so.1','libGL.so.1.7.0')):
            (mesa/name).symlink_to(Path('/usr/lib/aarch64-linux-gnu')/library)
        env=dict(env,EKA_PACKAGE=str(package),EKA_MESA=str(mesa),EKA_WORKER=str(package/'worker.sh'),
                 EKA_IPC=str(run/'phone.shm'),EKA_SYSTEM=str(run/'system'),EKA_CONTENT=str(archive),
                 EKA_DEFAULT_KEYS=','.join(str(KEYS.index(name)) for name in options))
        # Both emulators use the same LCD mode, visual preferences, help and softkeys.
        on_close=run/'return-to-games.cfg'
        on_close.write_text('quit_on_close_content = "1"\nload_dummy_on_core_shutdown = "false"\n')
        cmd=['/mnt/vendor/deep/retro/retroarch64','-v','-c',str(display or root/'appearance/session.cfg'),
             '--appendconfig',str(on_close)]
        if preset: cmd+=['--set-shader='+preset]
        cmd+=['-L',str(package/'eka2l1_library.so'),str(content)]
        cmd=[sys.executable,str(root/'settings/controls_overlay.py'),str(guide_source),*cmd]
        cmd=[sys.executable,str(root/'settings/game_display.py'),*cmd]
        print(f'N-Gage: {card.name}, core=EKA2L1, shader={preset}, C={shared/"C"}',file=log,flush=True)
        result=subprocess.run(cmd,cwd=run,env=env,stdout=log,stderr=log)
    for path,old in before.items():
        if path.is_file() and path.read_bytes()!=old:
            value=config_value(path,'NGAGE_SOFTNESS')
            try: strength=round(float(value))
            except (TypeError,ValueError,OverflowError): continue
            if 0<=strength<=100:
                set_softness(strength,root)
                break
    return result.returncode
