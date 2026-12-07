#!/usr/bin/env python3
#
# Copyright (c) 2026 luke8086
# Distributed under the terms of MIT License
#
# File: mkwcwidth.py - Generate range tables for custom wcwidth
#

import ctypes
import ctypes.util
import sys


LC_CTYPE = 0
RUNE_COUNT = 0x10FFFF + 1


def get_libc():
    libc = ctypes.CDLL(ctypes.util.find_library("c"))
    libc.setlocale.restype = ctypes.c_char_p
    libc.wcwidth.argtypes = (ctypes.c_wchar,)

    return libc


def get_utf8_libc():
    libc = get_libc()

    if not libc.setlocale(LC_CTYPE, b"C.UTF-8"):
        sys.exit("C.UTF-8 locale not available")

    return libc


def get_all_widths(libc):
    ret = [libc.wcwidth(chr(n)) for n in range(RUNE_COUNT)]
    ret = [(1 if w < 0 else w) for w in ret]

    return ret


def get_ranges_for_width(all_widths, width):
    ret = []
    start = None

    for n in range(RUNE_COUNT + 1):
        in_range = n < RUNE_COUNT and all_widths[n] == width

        if in_range and start is None:
            start = n
        elif not in_range and start is not None:
            ret.append((start, n - 1))
            start = None

    return ret


def print_ranges_table(name, ranges):
    print("static const uint32_t %s[][2] = {" % name)

    for start, end in ranges:
        print("    { 0x%05x, 0x%05x }," % (start, end))

    print("};\n")


def main():
    libc = get_utf8_libc()
    all_widths = get_all_widths(libc)

    print_ranges_table("ranges_0", get_ranges_for_width(all_widths, 0))
    print_ranges_table("ranges_2", get_ranges_for_width(all_widths, 2))


if __name__ == "__main__":
    main()
