#!/usr/bin/env python3
"""
level_check.py - independent check of every level's compressed data.

Decodes the level streams straight from the assembler data files (levels/*/*.s) with a
from-scratch Python implementation of the RLE format and compares, value by value, with what the
game's real C decoder produced (tests/level_dump.c). Also checks that each stream is consumed
exactly (no unread words, no read past the end).

usage: level_check.py <dump.bin> [project_root]
"""
import re, struct, sys, glob, os

dump = sys.argv[1]
root = sys.argv[2] if len(sys.argv) > 2 else '.'

# ---- level table: id -> (l1 symbol, l2 symbol, sprite symbol)
inc = open(os.path.join(root, 'levels/includes.c')).read()
rows = re.findall(r'\{\s*(\w+_l1_level_data)\s*,\s*(\w+_l2_level_data)\s*,\s*(\w+_spr_data)\s*,', inc)

# ---- raw data: label -> list of integers (words or half-words)
def parse_s(path):
    data, label, kind = {}, None, None
    for line in open(path, errors='ignore'):
        line = line.split('@')[0].strip()
        m = re.match(r'^(\w+):$', line)
        if m: label = m.group(1); data[label] = ([], None); continue
        m = re.match(r'^\.(word|hword|byte)\s+(.*)$', line)
        if m and label:
            k = m.group(1)
            vals = [int(t.strip(), 0) for t in m.group(2).split(',') if t.strip()]
            data[label][0].extend(vals)
            data[label] = (data[label][0], k)
    return data

streams = {}
for p in glob.glob(os.path.join(root, 'levels/**/*.s'), recursive=True):
    streams.update(parse_s(p))

class Dec:
    """Bit-exact model of the format: 4-bit (value width-1), value, 4-bit (run width-1), run-1; MSB first."""
    def __init__(s, words): s.w, s.p, s.bs, s.bl, s.value, s.length = words, 0, 0, 0, 0, -1
    def need(s, n):
        if s.bl < n:
            s.bs = ((s.bs << 32) & (2**64 - 1)) | s.w[s.p]; s.p += 1; s.bl += 32
    def packet(s):
        s.need(4); vl = ((s.bs >> (s.bl - 4)) & 15) + 1; s.bl -= 4
        s.need(vl); s.value = (s.bs >> (s.bl - vl)) & ((1 << vl) - 1); s.bl -= vl
        s.need(4); ll = ((s.bs >> (s.bl - 4)) & 15) + 1; s.bl -= 4
        s.need(ll); s.length = (s.bs >> (s.bl - ll)) & ((1 << ll) - 1); s.bl -= ll
    def block(s):
        if s.length < 0: s.packet()
        s.length -= 1
        return s.value

buf = open(dump, 'rb').read()
off, bad, levels = 0, 0, 0
print("level  width x height   layer  blocks compared   words used / in stream   result")
while off < len(buf):
    lid, w, h, u0, u1 = struct.unpack_from('<5I', buf, off); off += 20
    used = (u0, u1)
    for layer in range(2):
        n = w * h
        game = struct.unpack_from('<%dH' % n, buf, off); off += 2 * n
        words, kind = streams[rows[lid][layer]]
        assert kind == 'word', (lid, layer, kind)
        d = Dec(words)
        exp = [d.block() for _ in range(n)]
        ok_vals = list(game) == exp
        total = len(words)
        ok_used = (used[layer] == d.p) and d.p <= total
        status = "OK" if ok_vals and ok_used else "MISMATCH"
        note = ""
        if not ok_vals:
            i = next(k for k in range(n) if game[k] != exp[k])
            note = " first diff at col %d row %d: game %d, model %d" % (i // h, i % h, game[i], exp[i])
        if d.p != total: note += " (stream has %d words, decoder needs %d)" % (total, d.p)
        print("%4d   %5d x %-3d     L%d   %9d        %5d / %-5d          %s%s" % (lid, w, h, layer + 1, n, used[layer], total, status, note))
        if status != "OK": bad += 1
    levels += 1
print("\n%d levels, %d layer streams compared: %s" % (levels, levels * 2, "ALL IDENTICAL" if not bad else "%d PROBLEMS" % bad))
sys.exit(1 if bad else 0)
