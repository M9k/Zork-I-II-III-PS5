#!/usr/bin/env python3
# zork-I-II-III-ps5 - Sanity checks on the native app build, before packaging.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: check-eboot.py <llvm-pie.elf> <eboot.elf>
#
# The pinned ps5-native-app-boilerplate converter assumes the RELRO segment
# starts with .got. If the program has a .data.rel.ro section (initialised
# const data holding pointers), the eboot's RW segment ends up shifted and
# misaligned and the console refuses to start the app. Catch both here.

import struct
import sys


def read_elf(path):
    data = open(path, "rb").read()
    if data[:4] != b"\x7fELF" or data[4] != 2:
        raise SystemExit(f"{path}: not a 64-bit ELF")
    (phoff, shoff) = struct.unpack_from("<QQ", data, 0x20)
    (phentsize, phnum, shentsize, shnum, shstrndx) = struct.unpack_from("<HHHHH", data, 0x36)
    phdrs = [struct.unpack_from("<IIQQQQQQ", data, phoff + i * phentsize) for i in range(phnum)]
    sections = []
    if shoff and shnum:
        shdrs = [struct.unpack_from("<IIQQQQIIQQ", data, shoff + i * shentsize) for i in range(shnum)]
        strtab = shdrs[shstrndx]
        names = data[strtab[4]:strtab[4] + strtab[5]]
        for sh in shdrs:
            end = names.index(b"\0", sh[0])
            sections.append((names[sh[0]:end].decode(), sh[5]))
    return phdrs, sections


def main():
    pie, eboot = sys.argv[1:3]
    errors = []

    _, sections = read_elf(pie)
    for name, size in sections:
        if name.startswith(".data.rel.ro") and size:
            errors.append(f"{pie}: {name} ({size} bytes) - avoid const data holding pointers")

    phdrs, _ = read_elf(eboot)
    for (ptype, flags, offset, vaddr, paddr, filesz, memsz, align) in phdrs:
        if ptype == 1 and align > 1 and offset % align != vaddr % align:
            errors.append(f"{eboot}: PT_LOAD at vaddr 0x{vaddr:x} has file offset "
                          f"0x{offset:x} (not congruent modulo 0x{align:x})")

    if errors:
        print("\n".join("error: " + e for e in errors), file=sys.stderr)
        raise SystemExit(1)
    print("eboot layout ok")


if __name__ == "__main__":
    main()
