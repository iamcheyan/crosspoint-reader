#!/usr/bin/env python3
"""Verify or populate the upstream SD font builder's cache from a SHA-256 lock."""
import argparse
import hashlib
import importlib.util
import os
import sys
from pathlib import Path
import tempfile
import urllib.request

import yaml

ROOT = Path(__file__).resolve().parent.parent
SCRIPTS = ROOT / 'lib/EpdFont/scripts'
CONFIG = ROOT / 'scripts/sd-fonts-compact.yaml'
LOCK = ROOT / 'scripts/sd-fonts-compact-lock.yaml'
FALLBACK = ROOT / 'lib/EpdFont/builtinFonts/source/NotoSans/NotoSans-Regular.ttf'
COMPACT_ROOT = ROOT / 'build/font-library-evidence/compact'


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fetch', action='store_true', help='download missing cache entries')
    parser.add_argument('--cache', type=Path, required=True, help='source cache outside the repository or under the ignored compact evidence directory')
    parser.add_argument('--output', type=Path, help='build into a new output directory')
    parser.add_argument('--only', help='comma-separated family names')
    args = parser.parse_args()
    cache = args.cache.resolve()
    if (cache == ROOT or ROOT in cache.parents) and cache != COMPACT_ROOT and COMPACT_ROOT not in cache.parents:
        raise SystemExit('Cache must be outside the repository or under the ignored compact evidence directory')
    config = yaml.safe_load(CONFIG.read_text())
    lock = yaml.safe_load(LOCK.read_text())
    if digest(FALLBACK) != lock['fallback_sha256']:
        raise SystemExit('Fallback SHA-256 mismatch')
    seen = set()
    for family in config['families']:
        if family.get('fallback'):
            raise SystemExit('Explicit fallbacks are not covered by this lock')
        for style, spec in family['styles'].items():
            key = family['name'] + '/' + style
            seen.add(key)
            entry = lock['sources'][key]
            if set(spec) != {'url'} or spec['url'] != entry['url']:
                raise SystemExit(f'{key}: config does not match lock')
            url = entry['url']
            path = cache / family['name'] / hashlib.sha256(url.encode()).hexdigest()[:12] / url.rsplit('/', 1)[-1]
            if not path.is_file() and args.fetch:
                path.parent.mkdir(parents=True, exist_ok=True)
                fd, tmp = tempfile.mkstemp(dir=path.parent, prefix='.font-')
                try:
                    with os.fdopen(fd, 'wb') as dst, urllib.request.urlopen(url, timeout=120) as src:
                        while chunk := src.read(1024 * 1024):
                            dst.write(chunk)
                    if digest(Path(tmp)) != entry['sha256']:
                        raise SystemExit(f'{key}: downloaded SHA-256 mismatch')
                    os.replace(tmp, path)
                finally:
                    Path(tmp).unlink(missing_ok=True)
            if not path.is_file() or digest(path) != entry['sha256']:
                raise SystemExit(f'{key}: missing or SHA-256 mismatch: {path}')
            print(f'{key}: OK {path}')
    if seen != set(lock['sources']):
        raise SystemExit('Lock and config source sets differ')
    print('default fallback: OK')
    if args.output:
        output = args.output.resolve()
        if (output.exists() or ((output == ROOT or ROOT in output.parents)
                                and output != COMPACT_ROOT and COMPACT_ROOT not in output.parents)):
            raise SystemExit('Output must be a new path outside the repository or under the ignored compact evidence directory')
        sys.path.insert(0, str(SCRIPTS))
        spec = importlib.util.spec_from_file_location('sd_font_builder', SCRIPTS / 'build-sd-fonts.py')
        builder = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = builder
        spec.loader.exec_module(builder)
        builder.DOWNLOAD_DIR = cache
        sys.argv = ['build-sd-fonts.py', '--config', str(CONFIG), '--output-dir', str(output), '--jobs', '1', '--timeout', '3600']
        if args.only:
            sys.argv += ['--only', args.only]
        builder.main()


if __name__ == '__main__':
    main()
