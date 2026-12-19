#!/usr/bin/env python3
"""Create and check paired Engineering A assignments offline. Never accesses a board."""
import argparse
from binascii import crc_hqx
from dataclasses import dataclass, replace
from pathlib import Path
import re
import struct

FIELDS = struct.Struct('>4sBBII12s12s')
MAX_REVISION = 0xffffe


def uid(value):
    if not re.fullmatch('[0-9a-fA-F]{24}', value) or int(value, 16) in (0, (1 << 96) - 1):
        raise ValueError('Expected a nonblank UID of three 8-digit words in UART order')
    return bytes.fromhex(value)


@dataclass(frozen=True)
class Assignment:
    assembly: int
    revision: int
    a: bytes
    b: bytes
    primary: str

    def __post_init__(self):
        if not 1 <= self.assembly <= 0xffffffff or not 1 <= self.revision <= MAX_REVISION:
            raise ValueError('Invalid assembly or exhausted configuration revision')
        if self.a == self.b or self.primary not in ('A', 'B'):
            raise ValueError('Require distinct UIDs and exactly one primary')
        uid(self.a.hex())
        uid(self.b.hex())

    def record(self, node):
        body = FIELDS.pack(b'EIH1', {'A': 1, 'B': 2}[node], 1 if self.primary == 'A' else 2,
                           self.revision, self.assembly, self.a, self.b)
        return body + struct.pack('>H', crc_hqx(body, 0xffff))

    def renew(self):
        return replace(self, revision=self.revision + 1)

    def transfer(self, isolated):
        if isolated != self.primary:
            raise ValueError('Isolate and retire the current primary before transferring authority')
        return replace(self.renew(), primary='B' if isolated == 'A' else 'A')

    def write(self, directory):
        directory.mkdir(mode=0o700, exist_ok=False)
        for node in ('A', 'B'):
            (directory / f'{node}.bin').write_bytes(self.record(node))

    @classmethod
    def load(cls, directory):
        a = (directory / 'A.bin').read_bytes()
        b = (directory / 'B.bin').read_bytes()
        if len(a) != FIELDS.size + 2:
            raise ValueError('Wrong assignment length')
        _, _, role, revision, assembly, uid_a, uid_b = FIELDS.unpack(a[:-2])
        pair = cls(assembly, revision, uid_a, uid_b, 'A' if role == 1 else 'B')
        if a != pair.record('A') or b != pair.record('B'):
            raise ValueError('Invalid, swapped or inconsistent assignment pair')
        return pair


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    new = commands.add_parser('new', help='First commissioning only, A primary')
    new.add_argument('--assembly', type=int, required=True)
    new.add_argument('--uid-a', required=True)
    new.add_argument('--uid-b', required=True)
    new.add_argument('--out', type=Path, required=True)
    swap = commands.add_parser('transfer', help='Offline reassignment after isolation')
    swap.add_argument('--previous', type=Path, required=True)
    swap.add_argument('--isolated', required=True, choices=['A', 'B'])
    swap.add_argument('--out', type=Path, required=True)
    renew = commands.add_parser('renew', help='Advance revision for journal service, preserving roles')
    renew.add_argument('--previous', type=Path, required=True)
    renew.add_argument('--out', type=Path, required=True)
    verify = commands.add_parser('verify', help='Compare one SWD readback to the paired records')
    verify.add_argument('--pair', type=Path, required=True)
    verify.add_argument('--node', required=True, choices=['A', 'B'])
    verify.add_argument('--uid', required=True, help='Independently observed UID in UART order')
    verify.add_argument('--readback', required=True, type=Path)
    args = parser.parse_args()
    try:
        if args.action == 'new':
            pair = Assignment(args.assembly, 1, uid(args.uid_a), uid(args.uid_b), 'A')
            pair.write(args.out)
        elif args.action == 'transfer':
            pair = Assignment.load(args.previous).transfer(args.isolated)
            pair.write(args.out)
        elif args.action == 'renew':
            pair = Assignment.load(args.previous).renew()
            pair.write(args.out)
        else:
            pair = Assignment.load(args.pair)
            if uid(args.uid) != (pair.a if args.node == 'A' else pair.b):
                raise ValueError('Observed UID does not match physical node')
            if args.readback.samefile(args.pair / f'{args.node}.bin'):
                raise ValueError('Supply a separate SWD readback file')
            if args.readback.read_bytes() != pair.record(args.node):
                raise ValueError('Readback does not match assignment')
            print(f'Node {args.node} UID and record match')
        print(f'Assembly {pair.assembly} revision {pair.revision} primary {pair.primary}')
    except (ValueError, OSError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
