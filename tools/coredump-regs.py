#!/usr/bin/env python3
# Registres de faute d'un .psp2dmp de la Vita, que vita-parse-core n'affiche pas :
# DFSR/DFAR, IFSR/IFAR et DACR, lus à la fin de la note THREAD_REG_INFO de
# chaque thread arrêté sur une exception. Optionnellement (--trce), cherche le
# tampon de traces vita-jit « TRCE » (patch 0018) sur la pile de ce thread.
#
# Autonome (pas de pyelftools) : ELF32 little-endian, brut ou gzip.
# Usage : coredump-regs.py <dump.psp2dmp> [--trce] [--last N]
#
# Décalages dans l'entrée THREAD_REG_INFO (taille 0x178, firmware 3.65), établis
# sur le dump du run 31 (DFAR = adresse fautive, DFSR cohérent) :
#   0x08..0x44 r0..r15, 0x48 cpsr, 0x160 DACR, 0x168 IFSR, 0x16c IFAR,
#   0x170 DFSR, 0x174 DFAR. Le DACR et l'IFSR/IFAR sont des déductions.
import gzip, struct, sys

def load(path):
    with open(path, 'rb') as f:
        raw = f.read()
    if raw[:2] == b'\x1f\x8b':
        raw = gzip.decompress(raw)
    assert raw[:4] == b'\x7fELF', 'pas un ELF'
    phoff, = struct.unpack_from('<I', raw, 0x1c)
    phentsize, phnum = struct.unpack_from('<HH', raw, 0x2a)
    notes, segs = {}, []
    for i in range(phnum):
        t, off, va, _, fs, _, _, _ = struct.unpack_from('<8I', raw, phoff + i * phentsize)
        d = raw[off:off + fs]
        if t == 4:
            o = 0
            while o + 12 <= len(d):
                nsz, dsz, _ = struct.unpack_from('<III', d, o); o += 12
                name = d[o:o + nsz].rstrip(b'\0').decode('latin-1'); o += (nsz + 3) & ~3
                notes[name] = d[o:o + dsz]; o += (dsz + 3) & ~3
        elif t == 1:
            segs.append((va, d))
    return notes, segs

def entries(note):
    num, = struct.unpack_from('<I', note, 4)
    off = 8
    for _ in range(num):
        sz, = struct.unpack_from('<I', note, off)
        yield note[off:off + sz]
        off += sz

FS = {0b00001: 'alignment', 0b00100: 'icache maintenance', 0b01100: 'translation table walk L1',
      0b01110: 'translation table walk L2', 0b00101: 'translation (section)',
      0b00111: 'translation (page)', 0b00011: 'access flag (section)', 0b00110: 'access flag (page)',
      0b01001: 'domain (section)', 0b01011: 'domain (page)', 0b01101: 'permission (section)',
      0b01111: 'permission (page)', 0b01000: 'synchronous external abort', 0b00010: 'debug event'}
DOM = {0: 'no access', 1: 'client', 2: 'reserved', 3: 'manager'}

def fsr(v):
    fs = ((v >> 6) & 0x10) | (v & 0xf)
    return '%s, domaine %d%s' % (FS.get(fs, 'FS=0x%x' % fs), (v >> 4) & 0xf, ', écriture' if v & 0x800 else ', lecture')

def main():
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__ or 'usage : coredump-regs.py <dump> [--trce] [--last N]')
    path = args[0]
    last = int(args[args.index('--last') + 1]) if '--last' in args else 20
    notes, segs = load(path)
    stacks, names = {}, {}
    for t in entries(notes['THREAD_INFO']):
        tid, = struct.unpack_from('<I', t, 4)
        names[tid] = t[8:40].split(b'\0')[0].decode('latin-1')
        stacks[tid] = struct.unpack_from('<II', t, 0x38)
        stop, = struct.unpack_from('<I', t, 0x74)
        if not stop:
            stacks.pop(tid)
    for r in entries(notes['THREAD_REG_INFO']):
        tid, = struct.unpack_from('<I', r, 4)
        if len(r) < 0x178:
            continue
        g = lambda o: struct.unpack_from('<I', r, o)[0]
        dacr = g(0x160)
        if tid not in stacks:
            # Runs 31 et 32 : le domaine VM (d2 = manager) était ouvert sur un
            # autre thread que le fautif ; le DACR de chaque thread est utile.
            print('thread %s 0x%08x : PC 0x%08x  DACR 0x%08x (d2=%s)' % (names[tid], tid, g(0x44), dacr, DOM[(dacr >> 4) & 3]))
            continue
        print('thread %s 0x%08x : PC 0x%08x  LR 0x%08x' % (names[tid], tid, g(0x44), g(0x40)))
        print('  DFSR 0x%08x (%s)  DFAR 0x%08x' % (g(0x170), fsr(g(0x170)), g(0x174)))
        print('  IFSR 0x%08x  IFAR 0x%08x' % (g(0x168), g(0x16c)))
        print('  DACR 0x%08x : %s' % (dacr, ' '.join('d%d=%s' % (d, DOM[(dacr >> 2 * d) & 3]) for d in range(16))))
        if '--trce' in args:
            trce(segs, stacks[tid], last)

def trce(segs, stack, last):
    base, size = stack
    for va, d in segs:
        if va + len(d) <= base or va >= base + size:
            continue
        i = d.find(struct.pack('<I', 0x54524345))
        while i >= 0:
            if i % 4 == 0 and i + 8 + 64 * 24 <= len(d):
                pos, = struct.unpack_from('<I', d, i + 4)
                ev = [struct.unpack_from('<6I', d, i + 8 + 24 * k) for k in range(64)]
                ev = sorted(e for e in ev if any(e))
                ops = {1: 'open', 2: 'close', 3: 'sync', 4: 'alloc', 5: 'patch', 6: 'begin', 7: 'end', 8: 'reopen'}
                print('  TRCE à 0x%08x, pos %d, %d entrées ; les %d dernières :' % (va + i, pos, len(ev), last))
                print('    %6s %-10s %-6s %5s %-10s %s' % ('seq', 'tid', 'op', 'depth', 'addr', 'arg'))
                for s, t, o, dp, a, g in ev[-last:]:
                    print('    %6d 0x%08x %-6s %5d 0x%08x 0x%08x' % (s, t, ops.get(o, o), dp, a, g))
            i = d.find(struct.pack('<I', 0x54524345), i + 4)

if __name__ == '__main__':
    main()
