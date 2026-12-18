# StarCraft's CD-key files

Blizzard's StarCraft and Brood War CD installers ask for a CD key and owner
name, then store three small encrypted files in the game's data:

| File | Holds | Encrypted with |
|---|---|---|
| `font\font.gid` | the CD key | a fixed 19-byte key (below) |
| `font\font.clh` | the owner's name | the same fixed key |
| `font\font.ccd` | the text `sgubon` (Brood War marker) | the CD key itself |

StarCraft 1.16.1 loads all three right after opening `StarDat.mpq` and
`patch_rt.mpq` (gamedata.cpp/grid.cpp, function at `0x4d9eb0`):

- `font.gid` and `font.clh` must exist, or it stops with "Data File Error".
- It opens `BrooDat.mpq`, that is runs as Brood War, only if `font.ccd`
  decrypts with the key in `font.gid` to `sgubon` (function at `0x4d9d60`).
  Otherwise it runs as the original StarCraft, which on Brood War's patch
  stops with Data File Errors such as `arr\mapdata.dat` or
  `arr\sfxdata.dat` ("the command length is incorrect").
- The key itself is only decoded when needed (for example, for Battle.net).

BlindCraft's install assistant asks for the player's own CD key and writes
the three files into `patch_rt.mpq`, as Blizzard's installer did into
`StarDat.mpq`. The key is stored nowhere else and never logged.

## The format

Worked out from StarCraft 1.16.1's routines (functions at `0x4816b0`,
`0x4818c0`, `0x42ae90`, `0x44e550`) and implemented in
`src/core/StarKey.cpp`.

- **Random numbers:** the Microsoft C library's `rand()`
  (`seed = seed * 214013 + 2531011`, result `(seed >> 16) & 0x7fff`).
- **Hash:** SHA-0's structure (no rotation in the message schedule), message
  words read little-endian, and rotations done as `x << n | x >> (32 - n)`
  with an *arithmetic* right shift, so set high bits leak in.
- **Fixed key for gid/clh:** `rand()` seeded with `0x150b`. Take the low
  byte of each result, skip zero bytes, and stop at 19 bytes.
- **Setup for a key K:**
  1. Make 112 pad bytes from `rand()` seeded with `0x4fa7`.
  2. Hash K, repeated to 64 bytes, from SHA's usual start values, and XOR the
     20-byte result (its five words, little-endian) over the pad.
  3. The IDEA key is pad bytes 0–15, read as eight little-endian 16-bit
     words.
  4. The starting hash state is the hash of pad bytes 48–111.
- **Container:** one or more 64-byte blocks, then an 8-byte trailer. For
  each block j, the keystream is the current hash state (20 bytes,
  little-endian):
  - Decrypting byte k: `plain[k] = in[k] - keystream[(63 - k) % 20]`.
  - If j % 8 == 0, each 8-byte piece is first IDEA-decrypted (standard IDEA,
    little-endian 16-bit words).
  - If j % 16 == 0, the plaintext block is hashed into the state.
- **Trailer:** the first state word after the last block (little-endian),
  a zero byte, the number of bytes used in the last block, and two zero
  bytes.

## How it was checked

`.github/workflows/keyfiles.yml` takes StarCraft.exe 1.16.1 out of
Blizzard's BW-1161 patch for the run, without keeping or shipping it. It runs
StarCraft's own routines in the Unicorn emulator (`tools/keyfiles/emu.py`)
and checks that:

- StarCraft's hash and IDEA match the Python reference
  (`tools/keyfiles/scrypt.py`) on random input;
- StarCraft decrypts what the reference encrypts;
- the files BlindCraft's C++ code writes pass StarCraft's own `font.gid`
  check, decode to the CD key and owner name, and carry a valid Brood War
  marker.

The unit tests in `tests/test_core.cpp` pin known answers from that check.
