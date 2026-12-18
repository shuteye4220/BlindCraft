"""Feeds BlindCraft's C++ key files (from mkkeys) to StarCraft's own checks."""
import subprocess
import sys

from emu import Emu

emu = Emu(sys.argv[1])
mkkeys = sys.argv[2]
ok = True
for cd, owner in (('1234567890123', 'BlindCraft player'), ('ABCDEFGHJKMNPQRTVWXY234678', 'X')):
    gid, clh, ccd = (bytes.fromhex(h) for h in subprocess.check_output([mkkeys, cd, owner]).split())
    g_ok, g_text = emu.gid_check(gid)
    c_ok, c_text = emu.gid_check(clh)
    n, mark = emu.decrypt(cd.encode(), ccd)
    brood_war = n == 6 and mark[:6] == b'sgubon'
    print(f'key {cd}: font.gid check {g_ok} -> {g_text!r}; font.clh check {c_ok} -> {c_text!r}; '
          f'font.ccd marker {brood_war}')
    ok &= bool(g_ok) and g_text == cd.encode() and bool(c_ok) and c_text == owner.encode() and brood_war
# The 64-byte placeholders from alpha.17 must fail the check (so they get replaced).
p_ok, _ = emu.gid_check(bytes(64))
print('placeholder passes check:', bool(p_ok))
ok &= not p_ok
print('ALL GOOD' if ok else 'MISMATCH')
sys.exit(0 if ok else 1)
