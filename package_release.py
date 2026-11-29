#!/usr/bin/env python3
"""Vendor real upstream libraries and produce both release archives. Python 3.8+, stdlib only."""
import argparse
import hashlib
import pathlib
import shutil
import tempfile
import urllib.request
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent
DEPS = {
    'ESP32_USB_STREAM': ('USB_STREAM.h', 'https://downloads.arduino.cc/libraries/github.com/esp-arduino-libs/ESP32_USB_STREAM-0.1.0.zip'),
    'JPEGDEC': ('JPEGDEC.h', 'https://downloads.arduino.cc/libraries/github.com/bitbank2/JPEGDEC-1.7.0.zip'),
}

def source_dir(base, header):
    matches = sorted({p.parent.parent for p in base.rglob(header) if p.parent.name == 'src' and (p.parent.parent/'library.properties').is_file()})
    if len(matches) != 1:
        raise RuntimeError(f'{header}: expected exactly one library under {base}; found {len(matches)}. Select its parent lib folder or remove duplicates.')
    return matches[0]

def digest(path):
    h = hashlib.sha256()
    for f in sorted(p for p in path.rglob('*') if p.is_file()):
        h.update(f.relative_to(path).as_posix().encode()); h.update(b'\0'); h.update(hashlib.sha256(f.read_bytes()).digest())
    return h.hexdigest()

def copy_lib(src, dest):
    if dest.exists(): shutil.rmtree(dest)
    shutil.copytree(src, dest, ignore=shutil.ignore_patterns('.git','.pio','__pycache__','.DS_Store'))

def zip_dir(src, out):
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for f in sorted(src.rglob('*')):
            if f.is_file(): z.write(f, (pathlib.Path(src.name)/f.relative_to(src)).as_posix())
    with zipfile.ZipFile(out) as z:
        bad=z.testzip()
        if bad: raise RuntimeError(f'Invalid archive: {bad}')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--local-lib', type=pathlib.Path, help='lib folder from an already working PlatformIO project (recommended)')
    p.add_argument('--download', action='store_true', help='download pinned Arduino registry archives instead')
    args=p.parse_args()
    if not args.local_lib and not args.download:
        raw=input('Path to working project lib folder (Enter = download pinned versions): ').strip().strip('"')
        if raw: args.local_lib=pathlib.Path(raw)
        else: args.download=True
    if args.local_lib and args.download: p.error('Choose one source')
    with tempfile.TemporaryDirectory() as tmp:
        tmp=pathlib.Path(tmp); deps=tmp/'deps';deps.mkdir()
        provenance=[]
        for name,(header,url) in DEPS.items():
            if args.local_lib:
                src=source_dir(args.local_lib.expanduser().resolve(), header)
                origin='Local working project, '+src.name
            else:
                arc=tmp/(name+'.zip'); unpack=tmp/name;unpack.mkdir()
                print('Downloading',url,flush=True)
                with urllib.request.urlopen(url, timeout=60) as response, arc.open('wb') as f: shutil.copyfileobj(response,f)
                with zipfile.ZipFile(arc) as z:
                    for item in z.infolist():
                        target=(unpack/item.filename).resolve()
                        if unpack.resolve() not in target.parents and target != unpack.resolve(): raise RuntimeError('Unsafe ZIP path')
                    z.extractall(unpack)
                src=source_dir(unpack,header);origin=url+' | archive sha256 '+hashlib.sha256(arc.read_bytes()).hexdigest()
            target=deps/name;copy_lib(src,target)
            if not any(f.is_file() and f.name.lower().startswith(('license','licence','copying')) for f in target.iterdir()):
                raise RuntimeError(f'{name}: upstream LICENSE missing. Use full unmodified library folder.')
            version=next((line.partition('=')[2].strip() for line in (target/'library.properties').read_text(encoding='utf-8',errors='replace').splitlines() if line.startswith('version=')), 'unknown')
            provenance.append(f'{name} | {version} | {origin} | tree SHA256 {digest(target)}')
        # Both dependencies have been validated; only now populate both distributions.
        for name in DEPS:
            for base in [ROOT/'ArduinoIDE'/'libraries', ROOT/'PlatformIO'/'lib']:
                # Avoid duplicate Arduino/Pio libraries under old -master names.
                header=DEPS[name][0]
                for old in base.iterdir():
                    if old.is_dir() and old.name!=name and (old/'src'/header).is_file():
                        raise RuntimeError(f'Remove duplicate library manually: {old}')
                copy_lib(deps/name,base/name)
        for project in ['ArduinoIDE','PlatformIO']:
            (ROOT/project/'DEPENDENCIES_REQUIRED.txt').unlink(missing_ok=True)
            (ROOT/project/'THIRD_PARTY_VERSIONS.txt').write_text('\n'.join(provenance)+'\n',encoding='utf-8')
        out=ROOT/'releases';out.mkdir(exist_ok=True)
        for project in ['ArduinoIDE','PlatformIO']:
            file=out/f'RobotX_CV_{project}.zip';zip_dir(ROOT/project,file)
            print('Created',file)
        print('Both release archives contain all five libraries. Framework installation is still required.')

if __name__=='__main__':
    try: main()
    except Exception as exc: raise SystemExit('Packaging failed: '+str(exc))
