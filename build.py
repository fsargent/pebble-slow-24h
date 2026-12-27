"""Build a single watchface or simulated fixtures for the screenshot gallery."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import zipfile

root = Path(__file__).resolve().parent
designs = ['1', '2', '3', '4', '5']


def build(number, demo):
    stage = root / 'build' / ('demo' if demo else 'release') / (('preview-' + number) if demo else 'singlehanded')
    stage.mkdir(parents=True, exist_ok=True)
    manifest = json.loads((root / 'package.json').read_text())
    app = manifest['pebble']
    (stage / 'package.json').write_text(json.dumps(manifest, indent=2))
    shutil.copy(root / 'wscript', stage)
    shutil.copytree(root / 'resources', stage / 'resources', dirs_exist_ok=True)
    if (stage / 'src').exists():
        shutil.rmtree(stage / 'src')
    shutil.copytree(root / 'src', stage / 'src')
    (stage / 'src/c/design.h').write_text(f'#define DEFAULT_DESIGN {number}\n#define DEMO {int(demo)}\n')
    (stage / 'src/pkjs/design.json').write_text(json.dumps({'id': int(number), 'demo': demo}))
    subprocess.run(['pebble', 'build', '--sdk', '4.44'], cwd=stage, check=True)
    bundle = stage / 'build' / (stage.name + '.pbw')
    with zipfile.ZipFile(bundle) as archive:
        info = json.loads(archive.read('appinfo.json'))
        for key in ('uuid', 'manifestVersion', 'usesPermissions'):
            if info.get(key) != app[key]:
                raise ValueError(f'Unexpected {key}: {info.get(key)}')
        assert info['versionLabel'] == manifest['version']
        assert all(f'{plat}/pebble-app.bin' in archive.namelist() for plat in app['targetPlatforms'])
    label = 'demo-' + number if demo else info['versionLabel']
    dest = stage.parent / f"SingleHanded-{label}.pbw"
    shutil.copyfile(bundle, dest)
    print(dest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--demo', action='store_true', help='Use simulated data for screenshots')
    args = parser.parse_args()
    for number in designs if args.demo else ['1']:
        build(number, args.demo)
