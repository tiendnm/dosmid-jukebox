"""Writes random, very dense MIDI files to test timing and drawing. Usage: python stress.py 800 1500 3000"""
import random, struct, sys

def varlen(n):
    out = [n & 127]
    n >>= 7
    while n:
        out.insert(0, (n & 127) | 128)
        n >>= 7
    return bytes(out)

for rate in map(int, sys.argv[1:] or ["800"]):   # notes per second, 15 seconds long
    random.seed(rate)
    events = [(0, bytes([0xC0 | c, c * 8])) for c in range(16)]
    for i in range(rate * 15):
        t, c, n = int(i * 960 / rate), random.randrange(16), random.randint(28, 96)
        events.append((t, bytes([0x90 | c, n, random.randint(40, 127)])))
        events.append((t + random.randint(30, 200), bytes([0x80 | c, n, 0])))
    events.sort(key=lambda e: e[0])
    data, last = b"\0\xff\x51\3" + (500000).to_bytes(3, "big"), 0
    for t, e in events:
        data += varlen(t - last) + e
        last = t
    data += b"\0\xff\x2f\0"
    with open(f"N{rate}.MID", "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480) + b"MTrk" + struct.pack(">I", len(data)) + data)
