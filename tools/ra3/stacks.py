# stacks.py <pid> [samples] [gap seconds]: every thread's stack of a running x64 process (dbghelp, the PDBs next to
# the modules), a few times, with each thread's CPU time: where a hung process is. Windows, Python 3 (ctypes), the
# Windows SDK's x64 dbghelp.dll. Functions with no public symbol (static, in an anonymous namespace) are named by the
# public one before them. (CustomSageEngine, multi-game 1.3.4)
import ctypes, sys, time, os
from ctypes import wintypes as W

k32 = ctypes.WinDLL('kernel32', use_last_error=True)
dbg = ctypes.WinDLL(r'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\dbghelp.dll', use_last_error=True)

class THREADENTRY32(ctypes.Structure):
    _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD), ('th32ThreadID', W.DWORD), ('th32OwnerProcessID', W.DWORD),
                ('tpBasePri', W.LONG), ('tpDeltaPri', W.LONG), ('dwFlags', W.DWORD)]

class ADDRESS64(ctypes.Structure):
    _fields_ = [('Offset', ctypes.c_uint64), ('Segment', W.WORD), ('Mode', ctypes.c_int)]

class STACKFRAME64(ctypes.Structure):
    _fields_ = [('AddrPC', ADDRESS64), ('AddrReturn', ADDRESS64), ('AddrFrame', ADDRESS64), ('AddrStack', ADDRESS64),
                ('AddrBStore', ADDRESS64), ('FuncTableEntry', ctypes.c_void_p), ('Params', ctypes.c_uint64 * 4),
                ('Far', W.BOOL), ('Virtual', W.BOOL), ('Reserved', ctypes.c_uint64 * 3), ('KdHelp', ctypes.c_ubyte * 256)]

class SYMBOL_INFO(ctypes.Structure):
    _fields_ = [('SizeOfStruct', W.ULONG), ('TypeIndex', W.ULONG), ('Reserved', ctypes.c_uint64 * 2), ('Index', W.ULONG),
                ('Size', W.ULONG), ('ModBase', ctypes.c_uint64), ('Flags', W.ULONG), ('Value', ctypes.c_uint64),
                ('Address', ctypes.c_uint64), ('Register', W.ULONG), ('Scope', W.ULONG), ('Tag', W.ULONG),
                ('NameLen', W.ULONG), ('MaxNameLen', W.ULONG), ('Name', ctypes.c_char * 512)]

class IMAGEHLP_LINE64(ctypes.Structure):
    _fields_ = [('SizeOfStruct', W.DWORD), ('Key', ctypes.c_void_p), ('LineNumber', W.DWORD), ('FileName', ctypes.c_char_p),
                ('Address', ctypes.c_uint64)]

class FILETIME(ctypes.Structure):
    _fields_ = [('lo', W.DWORD), ('hi', W.DWORD)]

k32.OpenProcess.restype = W.HANDLE
k32.OpenThread.restype = W.HANDLE
k32.CreateToolhelp32Snapshot.restype = W.HANDLE
k32.SuspendThread.argtypes = [W.HANDLE]
k32.ResumeThread.argtypes = [W.HANDLE]
k32.GetThreadContext.argtypes = [W.HANDLE, ctypes.c_void_p]
k32.GetThreadTimes.argtypes = [W.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
k32.CloseHandle.argtypes = [W.HANDLE]
k32.Thread32First.argtypes = [W.HANDLE, ctypes.c_void_p]
k32.Thread32Next.argtypes = [W.HANDLE, ctypes.c_void_p]
dbg.SymInitialize.argtypes = [W.HANDLE, ctypes.c_char_p, W.BOOL]
dbg.SymFromAddr.argtypes = [W.HANDLE, ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint64), ctypes.POINTER(SYMBOL_INFO)]
dbg.SymGetLineFromAddr64.argtypes = [W.HANDLE, ctypes.c_uint64, ctypes.POINTER(W.DWORD), ctypes.POINTER(IMAGEHLP_LINE64)]
dbg.StackWalk64.argtypes = [W.DWORD, W.HANDLE, W.HANDLE, ctypes.POINTER(STACKFRAME64), ctypes.c_void_p, ctypes.c_void_p,
                            ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
dbg.SymGetModuleBase64.argtypes = [W.HANDLE, ctypes.c_uint64]
dbg.SymGetModuleBase64.restype = ctypes.c_uint64
dbg.SymRefreshModuleList.argtypes = [W.HANDLE]

pid = int(sys.argv[1])
samples = int(sys.argv[2]) if len(sys.argv) > 2 else 3
gap = float(sys.argv[3]) if len(sys.argv) > 3 else 2.0

hp = k32.OpenProcess(0x1F0FFF, False, pid)
if not hp:
    print('OpenProcess failed', ctypes.get_last_error()); sys.exit(1)
dbg.SymSetOptions(0x2 | 0x4 | 0x10)
if not dbg.SymInitialize(hp, None, True):
    print('SymInitialize failed', ctypes.get_last_error())

fta = ctypes.cast(dbg.SymFunctionTableAccess64, ctypes.c_void_p)
gmb = ctypes.cast(dbg.SymGetModuleBase64, ctypes.c_void_p)

def name(addr):
    s = SYMBOL_INFO(); s.SizeOfStruct = 88; s.MaxNameLen = 500
    disp = ctypes.c_uint64(0)
    text = '0x%x' % addr
    if dbg.SymFromAddr(hp, addr, ctypes.byref(disp), ctypes.byref(s)):
        text = '%s+0x%x' % (s.Name.decode('latin1'), disp.value)
    ln = IMAGEHLP_LINE64(); ln.SizeOfStruct = ctypes.sizeof(IMAGEHLP_LINE64)
    d2 = W.DWORD(0)
    if dbg.SymGetLineFromAddr64(hp, addr, ctypes.byref(d2), ctypes.byref(ln)):
        text += '  (%s:%d)' % (os.path.basename(ln.FileName.decode('latin1')), ln.LineNumber)
    return text

def threads():
    snap = k32.CreateToolhelp32Snapshot(4, 0)
    te = THREADENTRY32(); te.dwSize = ctypes.sizeof(THREADENTRY32)
    out = []
    ok = k32.Thread32First(snap, ctypes.byref(te))
    while ok:
        if te.th32OwnerProcessID == pid:
            out.append(te.th32ThreadID)
        ok = k32.Thread32Next(snap, ctypes.byref(te))
    k32.CloseHandle(snap)
    return out

def cpu(ht):
    a, b, c, d = FILETIME(), FILETIME(), FILETIME(), FILETIME()
    k32.GetThreadTimes(ht, ctypes.byref(a), ctypes.byref(b), ctypes.byref(c), ctypes.byref(d))
    return ((c.hi << 32 | c.lo) + (d.hi << 32 | d.lo)) / 1e7

raw = ctypes.create_string_buffer(1232 + 16)
ctxaddr = (ctypes.addressof(raw) + 15) & ~15
def walk(ht):
    ctypes.memset(ctxaddr, 0, 1232)
    ctypes.c_uint32.from_address(ctxaddr + 0x30).value = 0x10000B
    if not k32.GetThreadContext(ht, ctypes.c_void_p(ctxaddr)):
        return ['(GetThreadContext failed %d)' % ctypes.get_last_error()]
    rip = ctypes.c_uint64.from_address(ctxaddr + 0xF8).value
    rsp = ctypes.c_uint64.from_address(ctxaddr + 0x98).value
    rbp = ctypes.c_uint64.from_address(ctxaddr + 0xA0).value
    f = STACKFRAME64()
    f.AddrPC.Offset, f.AddrPC.Mode = rip, 3
    f.AddrFrame.Offset, f.AddrFrame.Mode = rbp, 3
    f.AddrStack.Offset, f.AddrStack.Mode = rsp, 3
    out = []
    for i in range(60):
        if not dbg.StackWalk64(0x8664, hp, ht, ctypes.byref(f), ctypes.c_void_p(ctxaddr), None, fta, gmb, None):
            break
        if f.AddrPC.Offset == 0:
            break
        out.append(name(f.AddrPC.Offset))
    return out

for n in range(samples):
    if n:
        time.sleep(gap)
    dbg.SymRefreshModuleList(hp)
    print('=== sample %d' % n)
    for tid in threads():
        ht = k32.OpenThread(0x1F03FF, False, tid)
        if not ht:
            continue
        k32.SuspendThread(ht)
        try:
            st = walk(ht)
            t = cpu(ht)
        finally:
            k32.ResumeThread(ht)
            k32.CloseHandle(ht)
        print('--- thread %d cpu %.2fs' % (tid, t))
        for line in st[:40]:
            print('   ', line)
    sys.stdout.flush()
