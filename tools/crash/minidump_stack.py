"""Crash stack from a minidump without a debugger.

  python minidump_stack.py <CrashMZ-*.dmp> [module.exe ...]

Prints the exception and, for the thread that crashed (or the first thread of a dump taken from a
running process), the instruction pointer and every value on
its stack that points into a loaded module (likely return addresses, plus some noise), as
"module+0xRVA". With the module's .exe/.dll given, it also prints them as "0x<preferred base +
RVA>" for llvm-symbolizer:

  llvm-symbolizer --obj=customsageengine.exe 0x14012abcd ...

(the .pdb next to the .exe is found by llvm-symbolizer). Only the Python standard library is used.
"""
import struct
import sys


def read_string(d, rva):
    n = struct.unpack_from('<I', d, rva)[0]
    return d[rva + 4:rva + 4 + n].decode('utf-16-le', 'replace')


def image_base(path):
    with open(path, 'rb') as f:
        h = f.read(4096)
    pe = struct.unpack_from('<I', h, 0x3C)[0]
    magic = struct.unpack_from('<H', h, pe + 24)[0]
    return struct.unpack_from('<Q', h, pe + 24 + 24)[0] if magic == 0x20B else struct.unpack_from('<I', h, pe + 24 + 28)[0]


def main():
    d = open(sys.argv[1], 'rb').read()
    bases = {}
    for p in sys.argv[2:]:
        bases[p.replace('\\', '/').split('/')[-1].lower()] = image_base(p)
    if d[:4] != b'MDMP':
        sys.exit('not a minidump')
    nstreams, dir_rva = struct.unpack_from('<II', d, 8)
    streams = {}
    for i in range(nstreams):
        t, size, rva = struct.unpack_from('<III', d, dir_rva + 12 * i)
        streams.setdefault(t, (size, rva))

    modules = []
    if 4 in streams:
        _, rva = streams[4]
        n = struct.unpack_from('<I', d, rva)[0]
        for i in range(n):
            o = rva + 4 + 108 * i
            base, size = struct.unpack_from('<QI', d, o)
            name = read_string(d, struct.unpack_from('<I', d, o + 20)[0])
            modules.append((base, size, name.replace('\\', '/').split('/')[-1]))

    def where(addr):
        for base, size, name in modules:
            if base <= addr < base + size:
                return name, addr - base
        return None, None

    def show(addr):
        name, off = where(addr)
        if name is None:
            return '0x%x' % addr
        b = bases.get(name.lower())
        return '%s+0x%x%s' % (name, off, ' -> 0x%x' % (b + off) if b is not None else '')

    threads = {}
    if 3 in streams:
        _, rva = streams[3]
        n = struct.unpack_from('<I', d, rva)[0]
        for i in range(n):
            o = rva + 4 + 48 * i
            tid = struct.unpack_from('<I', d, o)[0]
            start, msize, mrva = struct.unpack_from('<QII', d, o + 24)
            csize, crva = struct.unpack_from('<II', d, o + 40)
            threads[tid] = (start, msize, mrva, crva)

    ctx_rva = None
    tid = None
    if 6 in streams:
        _, rva = streams[6]
        tid = struct.unpack_from('<I', d, rva)[0]
        code, flags, _, addr = struct.unpack_from('<IIQQ', d, rva + 8)
        nparams = struct.unpack_from('<I', d, rva + 8 + 24)[0]
        params = struct.unpack_from('<%dQ' % min(nparams, 15), d, rva + 8 + 32) if nparams else ()
        ctx_rva = struct.unpack_from('<I', d, rva + 8 + 152 + 4)[0]
        print('exception 0x%08x at %s, parameters %s' % (code, show(addr), ' '.join('0x%x' % p for p in params)))
    if tid is None and threads:
        # a dump taken from a running process (no exception): the first thread, normally the main one
        tid = next(iter(threads))
        print('no exception: thread %u (the first one)' % tid)
    if tid is None or tid not in threads:
        sys.exit('no exception thread')
    start, msize, mrva, tctx = threads[tid]
    ctx = ctx_rva or tctx
    rsp, rbp = struct.unpack_from('<QQ', d, ctx + 0x98)
    rip = struct.unpack_from('<Q', d, ctx + 0xF8)[0]
    print('thread %u: rip %s, rsp 0x%x' % (tid, show(rip), rsp))
    stack = d[mrva:mrva + msize]
    first = max(0, rsp - start)
    count = 0
    for o in range(first - first % 8, len(stack) - 7, 8):
        v = struct.unpack_from('<Q', stack, o)[0]
        name, off = where(v)
        if name and off > 0x1000:
            print('  [rsp+0x%x] %s' % (start + o - rsp, show(v)))
            count += 1
            if count >= 60:
                break


if __name__ == '__main__':
    main()
