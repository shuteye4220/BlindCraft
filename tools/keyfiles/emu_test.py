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
print('my gid key matches:', scrypt.gid_key() == k)
key = b'1234567890123'
for order in ('be', 'le'):
    c = scrypt.Ctx(key, order)
    emu.init(key)
    st = list(struct.unpack('<5I', emu.read(Emu.CTX0, 20)))
    print(order, 'state matches:', st == c.state)
    sched = list(struct.unpack('<52H', emu.read(Emu.SCHED0, 104)))
    print(order, 'schedule == enc:', sched == c.enc, ' == dec:', sched == c.dec)
    same = 0
    for i in range(20):
        b = rnd(8)
        if emu.idea_block(b) == c._idea(b, c.dec):
            same += 1
    print(order, 'IDEA block matches:', same, 'of 20')
    # Whole decryption on random data, and decryption of my own encryption.
    agree = 0
    for i in range(20):
        data = rnd(64 * (1 + i % 3) + 8)
        n, after = emu.decrypt(key, data)
        mine = c.decrypt(data)
        agree += (n == 0 and mine is None) or (mine is not None and n == len(mine) and after.startswith(mine))
    print(order, 'random decryptions agree:', agree, 'of 20')
    for plain in (b'1234567890123', b'BlindCraft player', bytes(range(200))):
        blob = c.encrypt(plain)
        n, after = emu.decrypt(key, blob)
        print(order, 'StarCraft decrypts my', len(plain), 'bytes:', n == len(plain) and after[:n] == plain)
sys.exit(0 if ok else 1)
