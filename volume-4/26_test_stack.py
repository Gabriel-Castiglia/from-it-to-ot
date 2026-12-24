#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
"""26_test_stack.py - Which test the conformance tool was in at a given line of its log.

Usage: python3 26_test_stack.py <file.log> <number>     the stack of open Start: blocks
       python3 26_test_stack.py <file.log> --errors     each line with *** and its stack

Each log line starts with <number><TAB>. That number (not the physical line of the file)
is the one that the summary and the reports cite. The hierarchy of the tests comes from the
indentation after the TAB, and some Start: blocks are never closed with End:.
"""
import re
import sys

MARK = re.compile(r"^(\d+)\t(\s*)(Start|End):\s*(.+?)\s*-*\s*$")    # n, indentation, type, name
NUMBERED = re.compile(r"^(\d+)\t(.*)$")


def read_it(path):
    # errors="replace": an odd byte in a dump must not stop the search
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().splitlines()


def stack(lines, until):
    """Blocks open at the line numbered 'until': a list of (number, name)."""
    open_ones = []                                  # (number, name, indentation)
    for l in lines:
        m = MARK.match(l)
        if not m:
            continue
        n, indent, type_, name = int(m[1]), len(m[2]), m[3], m[4]
        if n > until:
            break
        if type_ == "Start":
            # pruning by indentation: a Start at the same level or further out closes the
            # ones left open (blocks without an End do not pollute the stack)
            while open_ones and open_ones[-1][2] >= indent:
                open_ones.pop()
            open_ones.append((n, name, indent))
        else:
            # End: closes the last block with that name and everything inside it
            for k in range(len(open_ones) - 1, -1, -1):
                if open_ones[k][1] == name:
                    del open_ones[k:]
                    break
    return [(n, name) for n, name, _ in open_ones]


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    lines = read_it(sys.argv[1])
    if sys.argv[2] == "--errors":
        for l in lines:
            m = NUMBERED.match(l)
            if m and "***" in m[2]:
                n = int(m[1])
                trail = " > ".join(name for _, name in stack(lines, n))
                print(f"{n:>7}  {m[2].strip()}\n         in: {trail}")
        return 0
    for level, (n, name) in enumerate(stack(lines, int(sys.argv[2]))):
        print("  " * level + f"> {name}   (L{n})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
