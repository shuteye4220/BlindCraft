import os
import struct
import sys

import scrypt
from emu import Emu

emu = Emu(sys.argv[1])
rnd = os.urandom
ok = True
for i in range(50):
    st = list(struct.unpack('<5I', rnd(20)))
    blk = rnd(64)
    if emu.sha_transform(st, blk) != scrypt.sha_transform(st, blk):
        print('SHA mismatch', i)
        ok = False
        break
else:
    print('SHA: 50 random blocks match')
k = emu.gid_key()
print('gid key:', k, len(k))
emu.init(b'1234567890123')
print('ctx0 after init:', [hex(x) for x in struct.unpack('<7I', emu.read(Emu.CTX0, 28))])
print('schedule:', emu.read(Emu.SCHED0, 0x4e * 4).hex())
for i in range(3):
    b = rnd(8)
    print('idea', b.hex(), '->', emu.idea_block(b).hex())
sys.exit(0 if ok else 1)
