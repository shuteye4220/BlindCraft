"""Runs StarCraft 1.16.1's own key-file routines in Unicorn so scrypt.py and
the C++ port can be checked against them. Needs StarCraft.exe 1.16.1 (taken
from Blizzard's BW-1161 patch in CI); nothing from it is kept or shipped."""
import struct

import pefile
from unicorn import UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32, Uc
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDI,
                               UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP)

STUBS = 0x10000000
STACK = 0x20000000
HEAP = 0x30000000
PTD = 0x40000000
SENTINEL = 0x50000000
GETPTD = 0x4059E4  # CRT per-thread data (holds rand's seed at +0x14)


class Emu:
    def __init__(self, path):
        pe = pefile.PE(path)
        self.base = pe.OPTIONAL_HEADER.ImageBase
        size = (pe.OPTIONAL_HEADER.SizeOfImage + 0xFFF) & ~0xFFF
        self.uc = uc = Uc(UC_ARCH_X86, UC_MODE_32)
        uc.mem_map(self.base, size)
        uc.mem_write(self.base, pe.get_memory_mapped_image()[:size])
        for addr, length in ((STUBS, 0x100000), (STACK, 0x100000), (HEAP, 0x100000), (PTD, 0x1000),
                             (SENTINEL, 0x1000)):
            uc.mem_map(addr, length)
        uc.mem_write(SENTINEL, b'\xc3')
        # Every import points at its own stub; the ones these routines reach are emulated.
        self.stub_names = {}
        n = 0
        for entry in getattr(pe, 'DIRECTORY_ENTRY_IMPORT', []):
            for imp in entry.imports:
                stub = STUBS + n * 16
                n += 1
                name = imp.name.decode() if imp.name else f'{entry.dll.decode()}#{imp.ordinal}'
                self.stub_names[stub] = name
                uc.mem_write(imp.address, struct.pack('<I', stub))
                uc.mem_write(stub, b'\xc3')
        uc.hook_add(UC_HOOK_CODE, self._hook, begin=STUBS, end=STUBS + 0x100000)
        uc.hook_add(UC_HOOK_CODE, self._getptd, begin=GETPTD, end=GETPTD)

    def _pop_args(self, n):
        uc = self.uc
        esp = uc.reg_read(UC_X86_REG_ESP)
        ret = struct.unpack('<I', uc.mem_read(esp, 4))[0]
        args = struct.unpack(f'<{n}I', uc.mem_read(esp + 4, 4 * n)) if n else ()
        return esp, ret, args

    def _hook(self, uc, address, size, _):
        name = self.stub_names.get(address, '?')
        if name == 'GetSystemTimeAsFileTime':
            esp, ret, (p,) = self._pop_args(1)
            uc.mem_write(p, bytes(8))
            uc.reg_write(UC_X86_REG_ESP, esp + 8)
        elif name.endswith('#465'):  # Storm SErrSetLastError(code)
            esp, ret, _ = self._pop_args(1)
            uc.reg_write(UC_X86_REG_ESP, esp + 8)
        else:
            raise RuntimeError(f'StarCraft called an unemulated import: {name}')
        uc.reg_write(UC_X86_REG_EAX, 0)
        uc.reg_write(UC_X86_REG_EIP, ret)

    def _getptd(self, uc, address, size, _):
        esp = uc.reg_read(UC_X86_REG_ESP)
        ret = struct.unpack('<I', uc.mem_read(esp, 4))[0]
        uc.reg_write(UC_X86_REG_ESP, esp + 4)
        uc.reg_write(UC_X86_REG_EAX, PTD)
        uc.reg_write(UC_X86_REG_EIP, ret)

    def call(self, func, stack_args=(), **regs):
        uc = self.uc
        esp = STACK + 0xF0000
        for a in reversed(stack_args):
            esp -= 4
            uc.mem_write(esp, struct.pack('<I', a))
        esp -= 4
        uc.mem_write(esp, struct.pack('<I', SENTINEL))
        uc.reg_write(UC_X86_REG_ESP, esp)
        names = {'eax': UC_X86_REG_EAX, 'ebx': UC_X86_REG_EBX, 'ecx': UC_X86_REG_ECX,
                 'edx': UC_X86_REG_EDX, 'esi': UC_X86_REG_ESI, 'edi': UC_X86_REG_EDI}
        for k, v in regs.items():
            uc.reg_write(names[k], v)
        uc.emu_start(func, SENTINEL, count=50_000_000)
        return uc.reg_read(UC_X86_REG_EAX)

    def write(self, addr, data):
        self.uc.mem_write(addr, bytes(data))

    def read(self, addr, n):
        return bytes(self.uc.mem_read(addr, n))

    # --- StarCraft's routines -------------------------------------------
    CTX0 = 0x6CA550
    SCHED0 = 0x68F580

    def sha_transform(self, state, block):
        self.write(self.CTX0, struct.pack('<5I', *state) + bytes(8) + bytes(block))
        self.call(0x42AE90, (self.CTX0,))
        return list(struct.unpack('<5I', self.read(self.CTX0, 20)))

    def init(self, key):
        self.write(HEAP, key + b'\0')
        self.call(0x4816B0, (0,), eax=HEAP)

    def idea_block(self, block8):  # fcn.0044e550 with the schedule init() left
        self.write(HEAP + 0x100, block8)
        self.call(0x44E550, (HEAP + 0x200,), eax=HEAP + 0x100, edx=self.SCHED0)
        return self.read(HEAP + 0x200, 8)

    def decrypt(self, key, data):  # fcn.004818c0: returns (length or 0, data after)
        self.write(HEAP, key + b'\0')
        self.write(HEAP + 0x1000, data)
        n = self.call(0x4818C0, (len(data),), eax=HEAP, ecx=HEAP + 0x1000)
        return n, self.read(HEAP + 0x1000, len(data))

    def gid_key(self):  # fcn.00480a40(20) into ebx
        self.write(HEAP + 0x3000, bytes(32))
        self.call(0x480A40, (20,), ebx=HEAP + 0x3000)
        return self.read(HEAP + 0x3000, 20).split(b'\0')[0]

    def gid_check(self, blob):  # fcn.004d9ba0: the startup check on font.gid/font.clh
        self.write(HEAP + 0x5000, blob + bytes(64))
        ok = self.call(0x4D9BA0, esi=HEAP + 0x5000, edi=len(blob))
        return ok, self.read(HEAP + 0x5000, len(blob)).split(b'\0')[0]
