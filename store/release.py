"""Publish an already tested SingleHanded PBW to RePebble."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import time
import zipfile

import requests

ROOT = Path(__file__).resolve().parents[1]
os.chdir(ROOT)
APP = '69d3225fb11d3300099f6ac7'
UUID = '77147518-8df5-4869-b412-13aa8acd3eb1'
BASE = 'https://appstore-api.repebble.com'
VERSION = json.loads(Path('package.json').read_text())['version']
PBW = Path(f'build/release/SingleHanded-{VERSION}.pbw')
OUT = Path('build/store' + VERSION.replace('.', ''))
NOTES = Path(f'store/{VERSION}.txt').read_text().strip()
DESCRIPTION = Path('store/description.txt').read_text().strip()
IMAGES = [OUT / 'gallery' / f'gabbro_{i}.png' for i in range(5)]

def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def check_package():
    with zipfile.ZipFile(PBW) as package:
        info = json.loads(package.read('appinfo.json'))
        require(info['uuid'] == UUID and info['versionLabel'] == VERSION and
                info['watchapp']['watchface'], 'Wrong watchface or version')
        require(package.read('pebble-js-app.js') and not package.testzip(), 'Incomplete PBW')
        for platform in ('chalk', 'gabbro'):
            require(package.read(platform + '/pebble-app.bin'), platform)
        for image in IMAGES:
            data = image.read_bytes()
            require(data.startswith(b'\x89PNG\r\n\x1a\n') and
                    struct.unpack('>II', data[16:24]) == (260, 260), str(image))
    print(PBW, hashlib.sha256(PBW.read_bytes()).hexdigest(), flush=True)


def listing():
    response = requests.get(BASE + '/api/v1/apps/id/' + APP, params={'check': time.time_ns()}, timeout=30)
    response.raise_for_status()
    app, = response.json()['data']
    require(app['id'] == APP and app['uuid'] == UUID and app['visible'], 'Unexpected listing')
    print('RePebble', app['title'], app['latest_release']['version'], flush=True)
    return app


def verify_binary(app):
    response = requests.get(app['latest_release']['pbw_file'], timeout=45)
    response.raise_for_status()
    require(response.content == PBW.read_bytes(), 'Published PBW differs from tested build')


def publish(upload):
    if upload:
        subprocess.run(['pebble', 'publish', '--api-base', BASE, '--pbw', PBW,
                        '--non-interactive', '--is-published', '--no-gif-all-platforms',
                        '--release-notes', NOTES, '--replace-screenshots', '--screenshots',
                        *IMAGES], check=True)
    subprocess.run(['pebble', 'app-update', '--api-base', BASE, '--app-id', APP,
                    '--name', 'SingleHanded', '--description', DESCRIPTION], check=True,
                   stdout=(OUT / 'repebble.json').open('w'))


def matches_listing(app):
    return app['title'] == 'SingleHanded' and app['description'].strip() == DESCRIPTION


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--publish', action='store_true', help='Publish to RePebble')
    args = parser.parse_args()
    check_package()
    current = listing()
    version = current['latest_release']['version']
    require(tuple(map(int, version.split('.'))) <= tuple(map(int, VERSION.split('.'))),
            'Refusing downgrade')
    if version == VERSION:
        verify_binary(current)
        if matches_listing(current):
            print('RePebble already published and verified')
            return
    if args.publish:
        publish(version != VERSION)
        new = listing()
        require(new['latest_release']['version'] == VERSION and matches_listing(new),
                'Verify listing after store refresh')
        verify_binary(new)
        print('Verified public RePebble download')


if __name__ == '__main__':
    main()
