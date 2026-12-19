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
        body = FIELDS.pack(b'EIH2', {'A': 1, 'B': 2}[node], 1 if self.primary == 'A' else 2,
                           self.revision, self.assembly, self.a, self.b)
        return body + struct.pack('>H', crc_hqx(body, 0xffff))

    def renew(self):
        return replace(self, revision=self.revision + 1)

    def transfer(self, isolated):
        if isolated != self.primary:
            raise ValueError('Isolate and retire the current primary before transferring authority')
        return replace(self.renew(), primary='B' if isolated == 'A' else 'A')

    def issue(self, register):
        # A single exclusive reservation per assembly and revision, even if
        # two operators race. An interrupted write blocks further issuance.
        root = register / str(self.assembly)
        if self.revision == 1:
            root.mkdir(mode=0o700, parents=True, exist_ok=False)
        else:
            previous = current(register, self.assembly, self.revision - 1)
            if self.a != previous.a or self.b != previous.b:
                raise ValueError('Cannot change the UID pair')
        directory = root / str(self.revision)
        directory.mkdir(mode=0o700, exist_ok=False)
        for node in ('A', 'B'):
            (directory / f'{node}.bin').write_bytes(self.record(node))
        if Assignment.load(directory) != self:
            raise ValueError('Incomplete assignment')
        return directory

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


def current(register, assembly, revision):
    root = register / str(assembly)
    revisions = sorted(int(p.name) for p in root.iterdir() if p.name.isdecimal())
    if not revisions or revisions[-1] != revision:
        raise ValueError('Expected the latest revision of the assembly')
    original = None
    for index, number in enumerate(revisions, 1):
        if number != index:
            raise ValueError('Gap in assembly history')
        pair = Assignment.load(root / str(number))
        if original is None:
            if pair.primary != 'A':
                raise ValueError('First commissioning requires A primary')
            original = pair
        if (pair.assembly != assembly or pair.revision != number or
                (pair.a, pair.b) != (original.a, original.b)):
            raise ValueError('Inconsistent assembly history')
    return pair


def verify_pair(args, pair):
    if (uid(args.uid_a), uid(args.uid_b)) != (pair.a, pair.b):
        raise ValueError('Observed UIDs do not match the two physical nodes')
    directory = args.register / str(pair.assembly) / str(pair.revision)
    for node, dump in [('A', args.readback_a), ('B', args.readback_b)]:
        if dump.samefile(directory / f'{node}.bin') or dump.read_bytes() != pair.record(node):
            raise ValueError(f'Supply a matching independent readback for node {node}')
    if current(args.register, pair.assembly, pair.revision) != pair:
        raise ValueError('Assignment changed during verification')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    new = commands.add_parser('new', help='First commissioning only, A primary')
    swap = commands.add_parser('transfer', help='Offline reassignment after isolation')
    swap.add_argument('--isolated', required=True, choices=['A', 'B'])
    renew = commands.add_parser('renew', help='Advance revision for journal service, preserving roles')
    verify = commands.add_parser('verify', help='Check both independent SWD readbacks together')
    for cmd in (new, swap, renew, verify):
        cmd.add_argument('--register', type=Path, required=True, help='Controlled assembly register')
        cmd.add_argument('--assembly', type=int, required=True)
        if cmd != new:
            cmd.add_argument('--revision', type=int, required=True, help='Expected current revision')
    for cmd in (new, verify):
        cmd.add_argument('--uid-a', required=True)
        cmd.add_argument('--uid-b', required=True)
    verify.add_argument('--readback-a', required=True, type=Path)
    verify.add_argument('--readback-b', required=True, type=Path)
    args = parser.parse_args()
    try:
        if args.action == 'new':
            pair = Assignment(args.assembly, 1, uid(args.uid_a), uid(args.uid_b), 'A')
        else:
            pair = current(args.register, args.assembly, args.revision)
            if args.action == 'transfer':
                pair = pair.transfer(args.isolated)
            elif args.action == 'renew':
                pair = pair.renew()
        if args.action == 'verify':
            verify_pair(args, pair)
            print('Both UIDs and readbacks match')
        else:
            print(f'Issued records in {pair.issue(args.register)}')
        print(f'Assembly {pair.assembly} revision {pair.revision} primary {pair.primary}')
    except (ValueError, OSError) as error:
        parser.error(str(error))


if __name__ == '__main__':
    main()
