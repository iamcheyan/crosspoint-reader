#!/usr/bin/env python3
"""Package verified compact builds; never fetch or publish. Output must not exist.

Example: python scripts/package-compact-fonts.py --input /tmp/build --output /tmp/release
    --base-url https://example.org/releases/fonts-v1/ [--only NotoSansSC]
The caller must ensure the HTTPS URL is immutable and that the input came from
verify-compact-font-sources.py using the matching config, lock and converter.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
from urllib.parse import urlsplit
import zlib

import yaml
import font_preview

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'lib/EpdFont/scripts'))
from cpfont_version import FONTS_MANIFEST_VERSION

SIZES = [8, 10, 12, 14, 16, 18]
FAMILIES = {'NotoSansSC': 'chinese', 'NotoSerifSC': 'chinese',
            'NotoSansJP': 'japanese', 'NotoSerifJP': 'japanese', 'WenKaiSC': 'chinese',
            'DMSerifDisplay': 'latin'}
REGULAR_ONLY = {'DMSerifDisplay'}
SAFE = re.compile(r'[A-Za-z0-9_-]{1,47}\Z')


class UniqueLoader(yaml.SafeLoader):
    pass


def unique_mapping(loader, node, deep=False):
    result = {}
    for key, value in node.value:
        k = loader.construct_object(key, deep=deep)
        if k in result:
            raise ValueError(f'duplicate YAML key: {k}')
        result[k] = loader.construct_object(value, deep=deep)
    return result


UniqueLoader.add_constructor(yaml.resolver.BaseResolver.DEFAULT_MAPPING_TAG, unique_mapping)


def metadata(path):
    config = yaml.load(path.read_text(encoding='utf-8'), Loader=UniqueLoader)
    groups = config['scriptGroups']
    if groups != [{'tag': 'latin', 'label': 'English'}, {'tag': 'japanese', 'label': 'Japanese'},
                  {'tag': 'chinese', 'label': 'Chinese'}]:
        raise ValueError('unexpected script groups')
    families = {}
    for family in config['families']:
        name = family['name']
        if not isinstance(name, str) or not SAFE.fullmatch(name) or name not in FAMILIES or name in families:
            raise ValueError('unsafe, unknown, or duplicate family')
        styles = {'regular'} if name in REGULAR_ONLY else {'regular', 'bold'}
        if (family['sizes'] != SIZES or set(family['styles']) != styles or
                family['scripts'] != [FAMILIES[name]] or
                not isinstance(family['description'], str) or not family['description'].strip() or
                '\0' in family['description']):
            raise ValueError(f'invalid config for {name}')
        families[name] = family
    if set(families) != set(FAMILIES):
        raise ValueError('compact config family mismatch')
    return groups, families


def check_url(url):
    p = urlsplit(url)
    if (len(url.encode('utf-8')) > 256 or p.scheme != 'https' or not p.hostname or
            p.username is not None or p.password is not None or p.query or p.fragment or
            not url.endswith('/') or not re.fullmatch(r'https://[A-Za-z0-9.:-]+/[A-Za-z0-9_./~-]*/', url) or
            any(part in ('.', '..') for part in p.path.split('/'))):
        raise ValueError('base URL must be a safe HTTPS directory URL ending in /')
    try:
        p.port
    except ValueError as exc:
        raise ValueError('invalid URL port') from exc


def entry(path, maximum=0xffffffff):
    size = path.stat().st_size
    if not 0 < size <= maximum:
        raise ValueError(f'invalid file size: {path.name}')
    crc = 0
    digest = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(65536), b''):
            crc = zlib.crc32(block, crc)
            digest.update(block)
    return {'name': path.name, 'size': size, 'crc32': crc & 0xffffffff, 'sha256': digest.hexdigest()}


def package(input_dir, output, base_url, config, only=None):
    check_url(base_url)
    groups, families = metadata(config)
    if only and only not in families:
        raise ValueError('unknown family')
    selected = [only] if only else sorted(families)
    if not input_dir.is_dir() or input_dir.is_symlink():
        raise ValueError('invalid input directory')
    if output.exists() or output.is_symlink():
        raise ValueError('output already exists')
    if not output.parent.is_dir() or input_dir.resolve() in output.parent.resolve().parents or output.parent.resolve() == input_dir.resolve():
        raise ValueError('output parent must exist outside input')
    expected = {f'{name}/{name}_{size}.cpfont' for name in selected for size in SIZES}
    actual = set()
    for path in input_dir.rglob('*'):
        if path.is_symlink():
            raise ValueError(f'symlink in input: {path}')
        if path.is_file() and path.suffix.lower() == '.cpfont':
            actual.add(path.relative_to(input_dir).as_posix())
    if actual != expected:
        raise ValueError(f'font set mismatch: missing={sorted(expected-actual)}, unexpected={sorted(actual-expected)}')
    # Include the complete checked-in notice and full OFL, including the default fallback.
    license_bytes = (ROOT / 'licenses/fonts.txt').read_bytes()
    if not license_bytes or b'SIL OPEN FONT LICENSE Version 1.1' not in license_bytes:
        raise ValueError('missing font license notices')
    with tempfile.TemporaryDirectory(prefix='.compact-fonts-', dir=output.parent) as tmp:
        stage = Path(tmp) / 'release'
        stage.mkdir()
        manifest = {'version': FONTS_MANIFEST_VERSION, 'baseUrl': base_url,
                    'scriptGroups': [g for g in groups if g['tag'] in {FAMILIES[n] for n in selected}],
                    'families': []}
        for name in selected:
            styles = ['regular'] if name in REGULAR_ONLY else ['regular', 'bold']
            family_license = license_bytes
            if name == 'DMSerifDisplay':
                upstream = (ROOT / 'scripts/DMSerifDisplay-OFL.txt').read_bytes()
                if hashlib.sha256(upstream).hexdigest() != 'a3e5cdd67d4571dd0a24fcc968de0efde7ae97ef752daf0906e4767619dd7231':
                    raise ValueError('DM Serif Display license does not match locked source')
                family_license = upstream + b'\n\n' + license_bytes
            files = []
            for size in SIZES:
                source = input_dir / name / f'{name}_{size}.cpfont'
                dest = stage / source.name
                # Validate the copied bytes, not a potentially changing input.
                if not 0 < source.stat().st_size <= 64 * 1024 * 1024:
                    raise ValueError(f'invalid file size: {source.name}')
                shutil.copyfile(source, dest)
                if not 0 < dest.stat().st_size <= 64 * 1024 * 1024:
                    raise ValueError(f'invalid file size: {dest.name}')
                if set(font_preview.validate_cpfont(dest)) != set(styles):
                    raise ValueError(f'incorrect styles: {source}')
                files.append(entry(dest, 64 * 1024 * 1024))
            license_path = stage / f'{name}-LICENSE.txt'
            license_path.write_bytes(family_license)
            files.append(entry(license_path, 192 * 1024))
            preview = stage / f'{name}.bmp'
            font_preview.render_preview(stage / f'{name}_12.cpfont', preview,
                                        font_preview.SAMPLES[FAMILIES[name]])
            preview_entry = entry(preview)
            if not 62 <= preview_entry['size'] <= 62 + 48 * 128:
                raise ValueError('preview exceeds device limit')
            manifest['families'].append({'name': name, 'description': families[name]['description'],
                                         'styles': styles, 'scripts': families[name]['scripts'],
                                         'files': files, 'preview': preview_entry})
        arena = 1 + sum(len(g['label'].encode()) + 1 for g in manifest['scriptGroups'])
        for family in manifest['families']:
            arena += sum(len(s.encode()) + 1 for s in [family['name'], family['description'], family['preview']['name']])
            arena += sum(len(f['name'].encode()) + 1 for f in family['files'])
        payload = (json.dumps(manifest, ensure_ascii=False, indent=2) + '\n').encode()
        if arena > 40 * 1024 or len(payload) > 192 * 1024:
            raise ValueError('device manifest budget exceeded')
        (stage / 'fonts.json').write_bytes(payload)
        lines = []
        for path in sorted(stage.iterdir()):
            digest = hashlib.sha256()
            with path.open('rb') as f:
                for block in iter(lambda: f.read(65536), b''):
                    digest.update(block)
            lines.append(f'{digest.hexdigest()}  {path.name}\n')
        (stage / 'SHA256SUMS').write_text(''.join(lines), encoding='ascii')
        # Reserve the destination without replacing a concurrently created path.
        output.mkdir()
        try:
            for path in stage.iterdir():
                os.rename(path, output / path.name)
        except BaseException:
            shutil.rmtree(output)
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--base-url', required=True, help='caller-verified immutable HTTPS release directory')
    parser.add_argument('--config', type=Path, default=ROOT / 'scripts/sd-fonts-compact.yaml')
    parser.add_argument('--only', choices=sorted(FAMILIES))
    args = parser.parse_args()
    try:
        package(args.input, args.output, args.base_url, args.config, args.only)
    except (OSError, ValueError, KeyError, TypeError, yaml.YAMLError) as exc:
        parser.exit(1, f'error: {exc}\n')


if __name__ == '__main__':
    main()
