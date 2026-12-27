#!/usr/bin/env python3
# make_tape.py: An autostarting tape for the test in the simulator:
# 2 BORDER 2: BEEP 1,0: PRINT "HELLO"
# Copyright (c) 2026 Viktor (GitHub: Viktor318); GPL version 2 or later
import sys


def block(flag, data):
    body = bytes([flag]) + data
    parity = 0
    for byte in body:
        parity ^= byte
    body += bytes([parity])
    return len(body).to_bytes(2, "little") + body


def number(value):
    return (str(value).encode() + b"\x0e\0\0" + value.to_bytes(2, "little") +
            b"\0")


line = (b"\xe7" + number(2) + b":\xd7" + number(1) + b"," + number(0) +
        b':\xf5"HELLO"\r')
program = ((2).to_bytes(2, "big") + len(line).to_bytes(2, "little") + line)
length = len(program).to_bytes(2, "little")
header = b"\0" + b"proba     " + length + (2).to_bytes(2, "little") + length

with open(sys.argv[1], "wb") as tape:
    tape.write(block(0, header) + block(0xff, program))
