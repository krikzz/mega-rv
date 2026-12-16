"""Build the RV32IMC single-player port from the supplied Linux Doom sources."""
from pathlib import Path
from settings import M68K, RISCV, NAME
from datetime import datetime
import os, subprocess, concurrent.futures
root=Path(__file__).resolve().parents[1]
src=root/'src/game'
platform=root/'src/platform'
doom=src/'linuxdoom'

out = root / "build/opl2"
out.mkdir(parents=True,exist_ok=True)
os.chdir(out)
Path('platform').mkdir(exist_ok=True)
prefix=str(RISCV / 'riscv-none-elf-')
if not Path(prefix+'gcc.exe').is_file():
    raise SystemExit(f'Missing xPack GCC 15.2.0: {prefix}gcc.exe')
opts=['-march=rv32imc','-DMEGA_L1','-mabi=ilp32','-mno-relax','-msmall-data-limit=0',
      '-std=gnu99','-O3','-flto','-misa-spec=2.2','-fcommon','-fwrapv','-fno-strict-aliasing','-fsigned-char',
      '-ffunction-sections','-fdata-sections','-DMEGA_GAME','-I'+str(platform)]
game_flags=['-DNORMALUNIX','-DM_SRC','-I'+str(doom),'-I'+str(src)]
opts.append(f"-fmacro-prefix-map={root}=.")
opts.append('-DMEGA_OPL2')
headers=max(p.stat().st_mtime for directory in (src,doom,platform) for p in directory.glob('*.h'))
modules = """
    doomdef doomstat dstrings tables f_finale f_wipe d_main d_items
    g_game m_menu m_misc m_argv m_bbox m_fixed m_swap m_cheat
    m_random am_map p_ceilng p_doors p_enemy p_floor p_inter p_lights
    p_map p_maputl p_plats p_pspr p_setup p_sight p_spec p_switch
    p_mobj p_telept p_tick p_saveg p_user r_bsp r_data r_draw
    r_main r_plane r_segs r_sky r_things wi_stuff v_video st_lib
    st_stuff hu_stuff hu_lib s_sound z_zone info sounds
""".split()
units=[doom/(n+'.c') for n in modules]
units.extend(platform/n for n in ['start.S','system.c','memory.c','video.c','input.c',
                                  'sound.c','everdrive.c','crash.c','files.c'])
units.extend(src/n for n in ['port.c','storage.c','audio.c','wad.c'])
units.append(src/'music.c')
build_stamp=datetime.now().strftime('%d.%m.%Y %H:%M')
def compile_one(p):
    obj=Path('platform' if p.parent==platform else '.')/(p.stem+'.o')
    stamp_flags=[f'-DAPP_TITLE="{NAME}"', f'-DBUILD_STAMP="{build_stamp}"'] if p.name=='port.c' else []
    if stamp_flags or not obj.exists() or obj.stat().st_mtime < max(headers,p.stat().st_mtime,Path(__file__).stat().st_mtime):
        flags=[] if p.parent==platform else game_flags
        r=subprocess.run([prefix+'gcc',*opts,*flags,*stamp_flags,'-c',str(p),'-o',str(obj)],capture_output=True)
        obj.with_suffix('.log').write_bytes(r.stderr)
        if r.returncode:
            print(r.stderr.decode(errors='replace')[:1400])
            return None
    return str(obj)
with concurrent.futures.ThreadPoolExecutor(5) as pool:
    objects=list(pool.map(compile_one,units))
if None in objects: raise SystemExit(1)
subprocess.run([prefix+'gcc',*opts,'-nostartfiles','-Wl,--gc-sections,-Map=game.map',
    '-T',str(platform/'game.ld'),*objects,'-lm','-lc','-lgcc','-lnosys','-o','game.elf'],check=True)
subprocess.run([prefix+'size','game.elf'],check=True)
subprocess.run([prefix+'objcopy','-O','binary','game.elf','game.bin'],check=True)
Path('symbols.txt').write_bytes(subprocess.check_output([prefix+'nm','game.elf']))
md=str(M68K) + '/'
subprocess.run([md+'as','-m68000','-o','game68.o','../../src/m68k/game.s'],check=True)
subprocess.run([md+'ld','-Ttext','0','-e','0x202','-o','game68.elf','game68.o'],check=True)
subprocess.run([md+'objcopy','-O','binary','game68.elf','game68.bin'],check=True)
rom=bytearray(Path('game68.bin').read_bytes())
rv=Path('game.bin').read_bytes()
assert rom[4096:4096+len(rv)]==rv and len(rom)-4096-len(rv)<60000
rom.extend(bytes((1<<(len(rom)-1).bit_length())-len(rom)))
rom[256:512]=b' '*256
rom[256:272]=b'SEGA MEGA DRIVE '
rom[272:288]=b'KRIKzz  2026.DEC'
rom[288:384]=NAME.upper().encode('ascii').ljust(48)*2
rom[384:398]=b'GM 00000001-00'
rom[400]=ord('J')
import struct
struct.pack_into('>4I',rom,416,0,len(rom)-1,0xff0000,0xffffff)
rom[496:499]=b'JUE'
struct.pack_into('>H',rom,398,(256*sum(rom[512::2])+sum(rom[513::2]))&65535)
Path(f'{NAME}.md').write_bytes(rom)
