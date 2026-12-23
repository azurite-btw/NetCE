#!/usr/bin/env python3
"""Splits a group into its variables, because bundles hold single files: split_group.py <8xg file> <folder>"""
import pathlib
import sys

data = pathlib.Path(sys.argv[1]).read_bytes()
folder = pathlib.Path(sys.argv[2])
folder.mkdir(parents=True, exist_ok=True)
at, end = 55, 55 + int.from_bytes(data[53:55], "little")
while at < end:
    size = int.from_bytes(data[at:at + 2], "little") + int.from_bytes(data[at + 2:at + 4], "little") + 4
    entry = data[at:at + size]
    if entry[4] != 0x15:
        sys.exit("[error] The group holds something else than AppVars")
    name = entry[5:13].rstrip(b"\0").decode("ascii")
    checksum = (sum(entry) & 0xFFFF).to_bytes(2, "little")
    (folder / f"{name}.8xv").write_bytes(data[:53] + size.to_bytes(2, "little") + entry + checksum)
    at += size
