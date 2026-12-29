"""Read-only metadata audit of a PRIVATE copy; never imports it into the game.

Usage: python tools/data/inspect_expansion.py private-expansion/forgotten
Redirect stdout to private-expansion/report.json to keep the report private.
No external packages, installers, executable loading or archive extraction.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[2]
PRIVATE = ROOT / 'private-expansion'


def dat_header(path):
    with path.open('rb') as stream:
        compressed = stream.read(65536)
    header = zlib.decompressobj(-15).decompress(compressed, 8)
    if len(header) != 8 or header[7] != 0:
        raise ValueError('invalid or truncated DAT header')
    signature = header[:7].decode('ascii')
    return {'signature': signature,
            'candidate_readers': ['aok', 'aoc', 'up15'] if signature == 'VER 5.7' else [],
            'dialect': 'not identified: signature alone is insufficient'}


def drs_tables(path):
    """Bounds-check classic DRS directories without decoding any resource."""
    size = path.stat().st_size
    with path.open('rb') as stream:
        header = stream.read(64)
        if len(header) != 64:
            raise ValueError('truncated DRS header')
        count, first = struct.unpack_from('<II', header, 56)
        directory_end = 64 + count * 12
        if directory_end > size or count > 256 or not directory_end <= first <= size:
            raise ValueError('invalid classic DRS directory')
        tables = []
        seen = set()
        total = 0
        for index in range(count):
            stream.seek(64 + index * 12)
            kind, offset, entries = struct.unpack('<4sII', stream.read(12))
            total += entries
            if (total > 1000000 or offset < directory_end or
                    offset + entries * 12 > first):
                raise ValueError('invalid DRS table bounds')
            low = high = None
            for entry in range(entries):
                stream.seek(offset + entry * 12)
                resource, start, length = struct.unpack('<III', stream.read(12))
                if start < first or start + length > size:
                    raise ValueError('DRS resource outside data section')
                key = (kind, resource)
                if key in seen:
                    raise ValueError('duplicate DRS resource id within type')
                seen.add(key)
                low = resource if low is None else min(low, resource)
                high = resource if high is None else max(high, resource)
            tables.append({'type_raw': kind.hex(), 'entries': entries,
                           'min_id': low, 'max_id': high})
    return tables


def audit(folder):
    # Inspect only a copy beneath this repository, including resolved junctions.
    private = PRIVATE.resolve()
    if not private.is_relative_to(ROOT.resolve()):
        raise ValueError('private-expansion must not point outside the workspace')
    folder = folder.resolve()
    if not folder.is_relative_to(private) or not folder.is_dir():
        raise ValueError('input must be a directory inside private-expansion')
    records = []
    errors = []
    # os.walk does not follow symlink directories; reject all links/reparse points.
    import os
    import stat
    for parent, dirs, files in os.walk(folder, followlinks=False):
        for name in sorted(dirs + files):
            path = Path(parent) / name
            attrs = path.lstat()
            if (path.is_symlink() or
                    getattr(attrs, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT or
                    not path.resolve().is_relative_to(folder)):
                raise ValueError('links/junctions are not accepted in private inputs')
        dirs.sort()
        for name in sorted(files):
            path = Path(parent) / name
            record = {'path': path.relative_to(folder).as_posix(), 'bytes': path.stat().st_size}
            digest = hashlib.sha256()
            with path.open('rb') as stream:
                for chunk in iter(lambda: stream.read(1024 * 1024), b''):
                    digest.update(chunk)
            record['sha256'] = digest.hexdigest()
            try:
                if path.suffix.lower() == '.dat' and path.name.lower().startswith('empires'):
                    record['dat'] = dat_header(path)
                elif path.suffix.lower() == '.drs':
                    record['drs_tables'] = drs_tables(path)
            except (ValueError, zlib.error, struct.error) as error:
                record['error'] = str(error)
                errors.append(record['path'])
            records.append(record)
    return {'schema': 1, 'runtime_compatible': False,
            'status': 'metadata_only', 'redistribution_permission': 'not established',
            'errors': errors, 'files': records}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    args = parser.parse_args()
    try:
        report = audit(args.folder)
        print(json.dumps(report, indent=2, ensure_ascii=True))
        return 1 if report['errors'] else 0
    except (OSError, ValueError) as error:
        print('audit failed: ' + str(error), file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())
