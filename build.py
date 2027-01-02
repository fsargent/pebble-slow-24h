"""Build a single watchface or simulated fixtures for the screenshot gallery."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import zipfile
import zones
from palette import swatches

root = Path(__file__).resolve().parent
designs = [str(i) for i in range(16, 24)]


def find_pebble():
    return [shutil.which('pebble')] if shutil.which('pebble') else ['uvx', '--offline', '--from', 'pebble-tool', 'pebble']


def minify_css(css):
    css = re.sub(r'/\*.*?\*/', '', css, flags=re.S)
    css = re.sub(r'\s+', ' ', css).strip()
    css = re.sub(r'\s*([{};,>~+])\s*', r'\1', css)
    return css.replace(';}', '}')


def find_uglifyjs():
    for candidate in (
        shutil.which('uglifyjs'),
        Path.home() / '.local/share/pebble-sdk/SDKs/4.44/node_modules/.bin/uglifyjs',
        Path.home() / 'Library/Application Support/Pebble SDK/SDKs/4.44/node_modules/.bin/uglifyjs',
    ):
        if candidate and Path(candidate).is_file():
            return str(candidate)
    return None


def minify_js(data, single_quotes=False):
    tool = find_uglifyjs()
    if not tool:
        return data
    raw = data.encode('utf-8') if isinstance(data, str) else data
    args = [tool, '-c', '-m']
    if single_quotes:
        args += ['-b', 'beautify=false,quote_style=1']
    res = subprocess.run(args, input=raw, capture_output=True)
    if res.returncode == 0 and res.stdout:
        return res.stdout.decode('utf-8') if isinstance(data, str) else res.stdout
    return data


def minify_expr(source):
    # Preserve standalone function expressions/declarations for direct embedding.
    wrapped = 'var __e=(' + source.strip().rstrip(';') + ');'
    out = minify_js(wrapped, single_quotes=True).strip().rstrip(';')
    if out.startswith('var __e='):
        return out[8:]
    return source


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
    (stage / 'src/c/design.h').write_text(f'#define DEFAULT_DESIGN {number}\n#define DEMO {int(demo)}\n')
    moon_source = minify_js((root / 'src/pkjs/moon.js').read_text(), single_quotes=True)
    settings = {'preview': minify_expr((root / 'src/preview.js').read_text()),
                'moon': moon_source, 'zones': zone_data,
                'picker': minify_expr((root / 'src/zone-picker.js').read_text()),
                'dial': minify_expr((root / 'src/dial-picker.js').read_text()), 'swatches': swatches(),
                'id': int(number), 'demo': demo,
                'css': minify_css((root / 'src/pkjs/settings.css').read_text())}
    (stage / 'src/pkjs/design.json').write_text(json.dumps(settings, separators=(',', ':')))
    subprocess.run([*find_pebble(), 'build', '--sdk', '4.44'], cwd=stage, check=True)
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
    # Retain the SDK's debug bundle locally. Strip the source map and deflate
    # every archive entry for the store download.
    if demo:
        shutil.copyfile(bundle, dest)
    else:
        with zipfile.ZipFile(bundle) as src, zipfile.ZipFile(dest, 'w', compression=zipfile.ZIP_DEFLATED,
                                                             compresslevel=9) as out:
            for item in src.infolist():
                if item.filename == 'pebble-js-app.js.map':
                    continue
                data = src.read(item)
                if item.filename == 'pebble-js-app.js':
                    data = data.removesuffix(b'//# sourceMappingURL=pebble-js-app.js.map')
                    data = minify_js(data)
                item.compress_type = zipfile.ZIP_DEFLATED
                out.writestr(item, data, compresslevel=9)
    print(dest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--demo', action='store_true', help='Use simulated data for screenshots')
    args = parser.parse_args()
    for number in designs + ['30'] if args.demo else ['18']:
        build(number, args.demo)
