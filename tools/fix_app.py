#!/usr/bin/env python3
"""Prepares an app for the installer: fix_app.py <8ek file>

The OS copies as many bytes of the app's data as the header says to a small area just below the stack, and
crashes if they do not fit. NetCE's startup code copies the data itself, to another place, so the OS must not.
"""
import sys

DATA_SIZE = 0x18  # From the "eZ8" at the start of the header.

data = bytearray(open(sys.argv[1], "rb").read())
start = data.find(b"eZ8", 0, 0x200)
if start < 0:
    sys.exit("[error] " + sys.argv[1] + " has no app header")
at = start + DATA_SIZE
data[at:at + 3] = bytes(3)
open(sys.argv[1], "wb").write(data)
