"""Build a single watchface or simulated fixtures for the screenshot gallery."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import zipfile
import zones
from palette import swatches

root = Path(__file__).resolve().parent
designs = [str(i) for i in range(16, 24)]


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
    zone_data = zones.generate(json.loads((root / 'cities.json').read_text()), stage / 'src/c/zones.h')
    subprocess.run([root / 'node_modules/.bin/fctx-compiler', 'resources/DejaVuSans.ttf',
                    '-c', '0123456789', '-o', 'resources', '-n', 'ZoomDigits'], cwd=stage, check=True)
    subprocess.run([root / 'node_modules/.bin/fctx-compiler', 'resources/DejaVuSans.ttf',
                    '-c', 'ABCDEFGHIJKLMNOPQRSTUVWXYZ ', '-o', 'resources', '-n', 'CityLetters'], cwd=stage, check=True)
    # Pebble's webpack resolves the upstream ES5 distribution directly.
    # Node's package exports only expose the unminified entry for host tests.
    lunar = stage / 'src/pkjs/moon.js'
    lunar.write_text(lunar.read_text().replace("require('astronomy-engine')",
                                               "require('astronomy-engine/astronomy.min.js')"))
    (stage / 'src/c/design.h').write_text(f'#define DEFAULT_DESIGN {number}\n#define DEMO {int(demo)}\n')
    browser = (root / 'node_modules/astronomy-engine/astronomy.browser.min.js').read_text()
    moon_source = (root / 'src/pkjs/moon.js').read_text()
    settings = {'astronomy': browser, 'preview': (root / 'src/preview.js').read_text(),
                'moon': moon_source, 'zones': zone_data, 'picker': (root / 'src/zone-picker.js').read_text(),
                'dial': (root / 'src/dial-picker.js').read_text(), 'swatches': swatches(),
                'id': int(number), 'demo': demo,
                'css': (root / 'src/pkjs/settings.css').read_text()}
    (stage / 'src/pkjs/design.json').write_text(json.dumps(settings))
    subprocess.run(['pebble', 'build', '--sdk', '4.44'], cwd=stage, check=True)
    bundle = stage / 'build' / (stage.name + '.pbw')
    with zipfile.ZipFile(bundle) as archive:
        info = json.loads(archive.read('appinfo.json'))
        for key in ('uuid', 'manifestVersion', 'usesPermissions'):
            if info.get(key) != app[key]:
                raise ValueError(f'Unexpected {key}: {info.get(key)}')
        if info['watchapp'].get('watchface') is not True:
            raise ValueError('Expected a watchface')
        assert info['versionLabel'] == manifest['version']
        assert all(f'{plat}/pebble-app.bin' in archive.namelist() for plat in app['targetPlatforms'])
    label = 'demo-' + number if demo else info['versionLabel']
    dest = stage.parent / f"SingleHanded-{label}.pbw"
    # Retain the SDK's debug bundle locally. The source map duplicates
    # the companion and the settings page in the store download.
    if demo:
        shutil.copyfile(bundle, dest)
    else:
        with zipfile.ZipFile(bundle) as src, zipfile.ZipFile(dest, 'w') as out:
            for item in src.infolist():
                if item.filename == 'pebble-js-app.js.map':
                    continue
                data = src.read(item)
                if item.filename == 'pebble-js-app.js':
                    data = data.removesuffix(b'//# sourceMappingURL=pebble-js-app.js.map')
                    item.compress_type = zipfile.ZIP_DEFLATED
                out.writestr(item, data)
    print(dest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--demo', action='store_true', help='Use simulated data for screenshots')
    args = parser.parse_args()
    for number in designs + ['30'] if args.demo else ['18']:
        build(number, args.demo)
