#!/usr/bin/env python3
# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

"""Symbols of a CODA-W build, for crash reports.

Run on the machine that built the app, after the build: the executables
record where their PDBs were written, and that is where they are found.

  make-symbols-windows.py --app windows/coda/x64/Release --dump-syms dump_syms.exe \\
      --out symbols [--symstore symstore.exe --product "Collabora Office" --version 2604.7.123.0]

writes
  symbols/breakpad/<pdb>/<id>/<name>.sym and symbols/symbols.zip: Breakpad
      symbols of every shipped .exe and .dll (with function names and lines
      where there is a PDB, otherwise the unwind data and exports), for the
      crash report server (scripts/upload-symbols.py);
  symbols/symstore/: a Microsoft symbol store of the binaries and their PDBs,
      for WinDbg and Visual Studio, when --symstore is given. It is meant to
      be merged into a served store such as https://symbols.collaboraoffice.com/
      without 000Admin and the refs.ptr files, which describe this store only.

dump_syms is Mozilla's (https://github.com/mozilla/dump_syms); symstore.exe
comes with the Debugging Tools of the Windows SDK.
"""

import argparse
import os
import struct
import subprocess
import sys
import zipfile

BINARY_EXTENSIONS = ('.exe', '.dll')


def pdb_path(binary):
    """The PDB path recorded in the CodeView debug entry of a PE file, or None."""
    with open(binary, 'rb') as f:
        data = f.read()
    if data[:2] != b'MZ':
        return None
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    if data[pe:pe + 4] != b'PE\0\0':
        return None
    optional = pe + 24
    magic = struct.unpack_from('<H', data, optional)[0]
    # the data directories follow the fixed part of the optional header
    directories = optional + (112 if magic == 0x20b else 96)
    debug_rva, debug_size = struct.unpack_from('<II', data, directories + 6 * 8)
    if not debug_rva:
        return None
    # the debug directory is found through the sections
    sections = optional + struct.unpack_from('<H', data, pe + 20)[0]
    count = struct.unpack_from('<H', data, pe + 6)[0]
    offset = None
    for i in range(count):
        s = sections + i * 40
        size, address, _, raw = struct.unpack_from('<IIII', data, s + 8)
        if address <= debug_rva < address + max(size, 1):
            offset = raw + debug_rva - address
            break
    if offset is None:
        return None
    for i in range(debug_size // 28):
        entry = offset + i * 28
        kind = struct.unpack_from('<I', data, entry + 12)[0]
        raw_size, _, raw_pointer = struct.unpack_from('<III', data, entry + 16)
        if kind == 2 and data[raw_pointer:raw_pointer + 4] == b'RSDS':
            name = data[raw_pointer + 24:raw_pointer + raw_size].split(b'\0', 1)[0]
            return name.decode('utf-8', 'replace')
    return None


def shipped_binaries(app):
    for root, dirs, files in os.walk(app):
        for name in sorted(files):
            if name.lower().endswith(BINARY_EXTENSIONS):
                yield os.path.join(root, name)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--app', required=True, help='the app tree, e.g. windows/coda/x64/Release')
    parser.add_argument('--dump-syms', required=True, help="Mozilla's dump_syms executable")
    parser.add_argument('--out', required=True, help='output directory')
    parser.add_argument('--symstore', help='symstore.exe: also make a Microsoft symbol store')
    parser.add_argument('--product', default='Collabora Office', help='product name in the symbol store')
    parser.add_argument('--version', default='', help='version in the symbol store')
    args = parser.parse_args()

    breakpad = os.path.join(args.out, 'breakpad')
    os.makedirs(breakpad, exist_ok=True)

    with_pdb, without_pdb, failed = [], [], []
    store_files = []
    for binary in shipped_binaries(args.app):
        pdb = pdb_path(binary)
        if pdb and not os.path.exists(pdb):
            pdb = None
        # given the binary, dump_syms finds the PDB where the binary says it is
        result = subprocess.run([args.dump_syms, '--store', breakpad, binary],
                                stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        name = os.path.relpath(binary, args.app)
        if result.returncode != 0:
            failed.append((name, result.stderr.decode('utf-8', 'replace').strip()[-300:]))
            continue
        store_files.append(binary)
        if pdb:
            with_pdb.append(name)
            store_files.append(pdb)
        else:
            without_pdb.append(name)

    archive = os.path.join(args.out, 'symbols.zip')
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        for root, dirs, files in os.walk(breakpad):
            for name in files:
                path = os.path.join(root, name)
                z.write(path, os.path.relpath(path, breakpad).replace(os.sep, '/'))

    print('%d binaries with PDB, %d without, %d failed; %s' % (
        len(with_pdb), len(without_pdb), len(failed), archive))
    if without_pdb:
        print('without PDB: ' + ', '.join(without_pdb))
    for name, error in failed:
        print('dump_syms failed for %s: %s' % (name, error), file=sys.stderr)

    if args.symstore:
        store = os.path.join(args.out, 'symstore')
        response = os.path.join(args.out, 'symstore-files.txt')
        with open(response, 'w', encoding='utf-8') as f:
            for path in store_files:
                f.write(os.path.abspath(path) + '\n')
        command = [args.symstore, 'add', '/compress', '/f', '@' + os.path.abspath(response),
                   '/s', os.path.abspath(store), '/t', args.product]
        if args.version:
            command += ['/v', args.version]
        if subprocess.run(command, stdout=subprocess.DEVNULL).returncode != 0:
            sys.exit('symstore.exe add failed')
        print('symbol store: ' + store)

    if failed:
        sys.exit(1)


if __name__ == '__main__':
    main()

# vim: set shiftwidth=4 softtabstop=4 expandtab:
