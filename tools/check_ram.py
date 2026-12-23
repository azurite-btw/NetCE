#!/usr/bin/env python3
"""Fails if the program needs more RAM at launch than allowed: check_ram.py <map file> <bytes>"""
import re
import sys

text = open(sys.argv[1]).read()
low, high = (int(re.search(rf"0x([0-9a-f]+)\s+{name} = ", text)[1], 16) for name in ("LOAD_ADDR", "___data_high"))
if high - low > int(sys.argv[2]):
    sys.exit(f"[error] NetCE needs {high - low} bytes of RAM for itself, more than MAX_PROGRAM_RAM ({sys.argv[2]})")
