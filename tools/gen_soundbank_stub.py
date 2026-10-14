#!/usr/bin/env python3
"""
gen_soundbank_stub.py - keeps port/shim/soundbank.h in step with the game sources.

The original game includes "soundbank.h", a header that the GBA audio tool (mmutil) generates
from the music and sound-effect files.  This port has no audio, so port/shim/soundbank.h is a
stand-in that only defines the names (MOD_xxx songs, SFX_xxx effects) the game refers to.
A new upstream version can use names the stand-in does not know yet, which stops the build
with "'MOD_something' undeclared".  This script finds every MOD_ / SFX_ name used in the game
sources and adds the missing ones to the stand-in.  Names that are already there keep their
numbers; new ones are appended at the end, in alphabetical order.  Running it twice changes
nothing the second time.

usage: gen_soundbank_stub.py [project_root]      (default: the current directory)
"""
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '.'
header = os.path.join(root, 'port', 'shim', 'soundbank.h')

NAME = re.compile(r'\b((?:MOD|SFX)_[A-Z0-9_]+)\b')
SKIP = {'MOD_COUNT_STUB', 'SFX_COUNT_STUB', 'SFX_PLACEHOLDER'}

old = open(header).read()
mods = [n for n, _ in re.findall(r'\b(MOD_[A-Z0-9_]+)\s*=\s*(\d+)', old) if n not in SKIP]
sfxs = [n for n, _ in re.findall(r'\b(SFX_[A-Z0-9_]+)\s*=\s*(\d+)', old) if n not in SKIP]

found = set()
for top in ('src', 'include', 'levels', 'graphics'):
    for dirpath, _dirs, files in os.walk(os.path.join(root, top)):
        for f in files:
            if f.endswith(('.c', '.h')):
                with open(os.path.join(dirpath, f), errors='ignore') as fh:
                    found.update(NAME.findall(fh.read()))

new_mods = sorted(n for n in found if n.startswith('MOD_') and n not in SKIP and n not in mods)
new_sfxs = sorted(n for n in found if n.startswith('SFX_') and n not in SKIP and n not in sfxs)
mods += new_mods
sfxs += new_sfxs

out = []
out.append('/* soundbank.h - stub replacing the mmutil-generated header (audio removed). */')
out.append('#ifndef SOUNDBANK_STUB_H')
out.append('#define SOUNDBANK_STUB_H')
out.append('enum { SFX_PLACEHOLDER = 0 };')
out.append('/* IDs are only compared/stored by the game; their values no longer index real audio. */')
out.append('enum {')
for i, n in enumerate(mods):
    out.append('    %s = %d,' % (n, i))
out.append('    MOD_COUNT_STUB')
out.append('};')
out.append('enum {')
for i, n in enumerate(sfxs):
    out.append('    %s = %d,' % (n, i))
out.append('    SFX_COUNT_STUB')
out.append('};')
out.append('/* number of songs in the (removed) soundbank; the game only range-checks against it */')
out.append('#define MSL_NSONGS MOD_COUNT_STUB')
out.append('#endif')
text = '\n'.join(out) + '\n'

if text != old:
    with open(header, 'w') as fh:
        fh.write(text)
if new_mods or new_sfxs:
    print('soundbank stub: added %d song name(s) and %d effect name(s): %s'
          % (len(new_mods), len(new_sfxs), ' '.join(new_mods + new_sfxs)))
else:
    print('soundbank stub: already complete (%d songs, %d effects)' % (len(mods), len(sfxs)))
