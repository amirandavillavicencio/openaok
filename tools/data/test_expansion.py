"""Metadata regression tests using generated fixtures, never game resources."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import shutil
import unittest
from unittest.mock import patch
import uuid
import zlib

import inspect_expansion as audit


def compressed(data):
    compressor = zlib.compressobj(wbits=-15)
    return compressor.compress(data) + compressor.flush()


def drs(resource_offset=88, resource_size=4):
    header = bytearray(64)
    struct.pack_into('<II', header, 56, 1, 88)
    return (header + struct.pack('<4sII', b' pls', 76, 1) +
            struct.pack('<III', 123, resource_offset, resource_size) + b'test')


class ExpansionAuditTests(unittest.TestCase):
    def setUp(self):
        scratch = Path(__file__).resolve().parents[2] / 'scratch' / 'expansion-tests'
        scratch.mkdir(parents=True, exist_ok=True)
        self.root = scratch / uuid.uuid4().hex
        if not self.root.resolve().is_relative_to(scratch.resolve()):
            raise RuntimeError('test cleanup target escaped workspace scratch directory')
        self.root.mkdir()
        self.addCleanup(shutil.rmtree, self.root)
        self.private = self.root / 'private-expansion'
        self.folder = self.private / 'fixture'
        self.folder.mkdir(parents=True)
        self.patch = patch.multiple(audit, ROOT=self.root, PRIVATE=self.private)
        self.patch.start()
        self.addCleanup(self.patch.stop)

    def write(self, name, data):
        path = self.folder / name
        path.write_bytes(data)
        return path

    def test_shared_signature_does_not_identify_dialect(self):
        path = self.write('empires2.dat', compressed(b'VER 5.7\0' + b'not a real DAT'))
        result = audit.dat_header(path)
        self.assertEqual(result['candidate_readers'], ['aok', 'aoc', 'up15'])
        self.assertIn('not identified', result['dialect'])

    def test_unknown_version_has_no_classic_reader(self):
        path = self.write('empires2.dat', compressed(b'VER 7.4\0'))
        self.assertEqual(audit.dat_header(path)['candidate_readers'], [])

    def test_truncated_header_rejected(self):
        path = self.write('empires2.dat', compressed(b'VER'))
        with self.assertRaises(ValueError):
            audit.dat_header(path)

    def test_bounded_inflation(self):
        path = self.write('empires2.dat', compressed(b'VER 5.7\0' + b'x' * 10000000))
        self.assertEqual(audit.dat_header(path)['signature'], 'VER 5.7')

    def test_drs_directory(self):
        path = self.write('graphics.drs', drs())
        self.assertEqual(audit.drs_tables(path), [
            {'type_raw': '20706c73', 'entries': 1, 'min_id': 123, 'max_id': 123}])

    def test_drs_resource_bounds(self):
        path = self.write('graphics.drs', drs(resource_offset=90))
        with self.assertRaises(ValueError):
            audit.drs_tables(path)

    def test_drs_directory_bounds(self):
        data = bytearray(drs())
        struct.pack_into('<I', data, 56, 0xffffffff)
        path = self.write('graphics.drs', data)
        with self.assertRaises(ValueError):
            audit.drs_tables(path)

    def test_read_only_report_and_hash(self):
        data = drs()
        path = self.write('graphics.drs', data)
        before = path.stat().st_mtime_ns
        report = audit.audit(self.folder)
        self.assertFalse(report['runtime_compatible'])
        self.assertEqual(report['files'][0]['sha256'], hashlib.sha256(data).hexdigest())
        self.assertEqual(path.read_bytes(), data)
        self.assertEqual(path.stat().st_mtime_ns, before)
        self.assertEqual(list(self.folder.iterdir()), [path])

    def test_outside_private_rejected(self):
        with self.assertRaises(ValueError):
            audit.audit(self.root)

    def test_malformed_file_reported(self):
        self.write('graphics.drs', b'bad')
        report = audit.audit(self.folder)
        self.assertEqual(report['errors'], ['graphics.drs'])
        json.dumps(report)

    def test_symlink_rejected_when_supported(self):
        path = self.folder / 'escape'
        try:
            path.symlink_to(self.root, target_is_directory=True)
        except (OSError, NotImplementedError):
            self.skipTest('unprivileged symlinks unavailable')
        with self.assertRaises(ValueError):
            audit.audit(self.folder)

    def test_cli_rejects_outside_private(self):
        result = subprocess.run([sys.executable, str(Path(audit.__file__)), str(self.root)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)
        self.assertIn('inside private-expansion', result.stderr)


if __name__ == '__main__':
    unittest.main()
