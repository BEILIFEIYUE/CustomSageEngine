# dbgcrash.py <report file> <exe> [args...]: runs the program under a minimal debugger; at each first-chance access
# violation (and at a second-chance exception of any kind) writes the faulting thread's stack (dbghelp, the PDBs next to
# the modules) to the report file. Windows, x64, Python 3 (ctypes), the Windows SDK's x64 dbghelp.dll; the program's
# standard output and error are the script's. Where a crash is when the game's own crash report does not say (CustomSageEngine,
# multi-game 1.3.5: the crash after a failed load of a Command & Conquer 3 save).
import ctypes, sys, os, subprocess
from ctypes import wintypes as W
k32 = ctypes.WinDLL('kernel32', use_last_error=True)
dbg = ctypes.WinDLL(r'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\dbghelp.dll', use_last_error=True)

class STARTUPINFOW(ctypes.Structure):
    _fields_ = [('cb', W.DWORD), ('lpReserved', W.LPWSTR), ('lpDesktop', W.LPWSTR), ('lpTitle', W.LPWSTR),
                ('dwX', W.DWORD), ('dwY', W.DWORD), ('dwXSize', W.DWORD), ('dwYSize', W.DWORD),
                ('dwXCountChars', W.DWORD), ('dwYCountChars', W.DWORD), ('dwFillAttribute', W.DWORD),
                ('dwFlags', W.DWORD), ('wShowWindow', W.WORD), ('cbReserved2', W.WORD), ('lpReserved2', ctypes.c_void_p),
                ('hStdInput', W.HANDLE), ('hStdOutput', W.HANDLE), ('hStdError', W.HANDLE)]
class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [('hProcess', W.HANDLE), ('hThread', W.HANDLE), ('dwProcessId', W.DWORD), ('dwThreadId', W.DWORD)]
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

k32.CreateProcessW.argtypes = [W.LPCWSTR, W.LPWSTR, ctypes.c_void_p, ctypes.c_void_p, W.BOOL, W.DWORD, ctypes.c_void_p,
                               W.LPCWSTR, ctypes.POINTER(STARTUPINFOW), ctypes.POINTER(PROCESS_INFORMATION)]
k32.WaitForDebugEvent.argtypes = [ctypes.c_void_p, W.DWORD]
k32.ContinueDebugEvent.argtypes = [W.DWORD, W.DWORD, W.DWORD]
k32.OpenThread.restype = W.HANDLE
k32.GetStdHandle.restype = W.HANDLE
k32.CloseHandle.argtypes = [W.HANDLE]
k32.GetThreadContext.argtypes = [W.HANDLE, ctypes.c_void_p]
dbg.SymInitialize.argtypes = [W.HANDLE, ctypes.c_char_p, W.BOOL]
dbg.SymFromAddr.argtypes = [W.HANDLE, ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint64), ctypes.POINTER(SYMBOL_INFO)]
dbg.SymGetLineFromAddr64.argtypes = [W.HANDLE, ctypes.c_uint64, ctypes.POINTER(W.DWORD), ctypes.POINTER(IMAGEHLP_LINE64)]
dbg.StackWalk64.argtypes = [W.DWORD, W.HANDLE, W.HANDLE, ctypes.POINTER(STACKFRAME64), ctypes.c_void_p, ctypes.c_void_p,
                            ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
dbg.SymRefreshModuleList.argtypes = [W.HANDLE]

report = open(sys.argv[1], 'w')
cmd = subprocess.list2cmdline(sys.argv[2:])
si = STARTUPINFOW(); si.cb = ctypes.sizeof(STARTUPINFOW)
si.dwFlags = 0x100  # STARTF_USESTDHANDLES
si.hStdInput = k32.GetStdHandle(-10); si.hStdOutput = k32.GetStdHandle(-11); si.hStdError = k32.GetStdHandle(-12)
pi = PROCESS_INFORMATION()
buf = ctypes.create_unicode_buffer(cmd)
if not k32.CreateProcessW(None, buf, None, None, True, 0x2, None, None, ctypes.byref(si), ctypes.byref(pi)):
    report.write('CreateProcess failed %d\n' % ctypes.get_last_error()); sys.exit(1)
hp = pi.hProcess
symsReady = False
fta = ctypes.cast(dbg.SymFunctionTableAccess64, ctypes.c_void_p)
gmb = ctypes.cast(dbg.SymGetModuleBase64, ctypes.c_void_p)
def name(addr):
    s = SYMBOL_INFO(); s.SizeOfStruct = 88; s.MaxNameLen = 500
    d = ctypes.c_uint64(0); t = '0x%x' % addr
    if dbg.SymFromAddr(hp, addr, ctypes.byref(d), ctypes.byref(s)):
        t = '%s+0x%x' % (s.Name.decode('latin1'), d.value)
    ln = IMAGEHLP_LINE64(); ln.SizeOfStruct = ctypes.sizeof(IMAGEHLP_LINE64); d2 = W.DWORD(0)
    if dbg.SymGetLineFromAddr64(hp, addr, ctypes.byref(d2), ctypes.byref(ln)):
        t += '  (%s:%d)' % (os.path.basename(ln.FileName.decode('latin1')), ln.LineNumber)
    return t
raw = ctypes.create_string_buffer(1232 + 16)
ctx = (ctypes.addressof(raw) + 15) & ~15
def stack(tid):
    ht = k32.OpenThread(0x1F03FF, False, tid)
    ctypes.memset(ctx, 0, 1232)
    ctypes.c_uint32.from_address(ctx + 0x30).value = 0x10000B
    out = []
    if not k32.GetThreadContext(ht, ctypes.c_void_p(ctx)):
        out.append('(no context %d)' % ctypes.get_last_error())
    else:
        f = STACKFRAME64()
        f.AddrPC.Offset, f.AddrPC.Mode = ctypes.c_uint64.from_address(ctx + 0xF8).value, 3
        f.AddrFrame.Offset, f.AddrFrame.Mode = ctypes.c_uint64.from_address(ctx + 0xA0).value, 3
        f.AddrStack.Offset, f.AddrStack.Mode = ctypes.c_uint64.from_address(ctx + 0x98).value, 3
        for i in range(50):
            if not dbg.StackWalk64(0x8664, hp, ht, ctypes.byref(f), ctypes.c_void_p(ctx), None, fta, gmb, None) or f.AddrPC.Offset == 0:
                break
            out.append('    ' + name(f.AddrPC.Offset))
    k32.CloseHandle(ht)
    return out
ev = ctypes.create_string_buffer(256)
reported = 0
while True:
    if not k32.WaitForDebugEvent(ev, 0xFFFFFFFF):
        break
    code, pid, tid = [ctypes.c_uint32.from_buffer(ev, o).value for o in (0, 4, 8)]
    cont = 0x00010002  # DBG_CONTINUE
    if code == 3 or code == 6:   # create process / load dll: close the file handle
        h = ctypes.c_void_p.from_buffer(ev, 16).value
        if h: k32.CloseHandle(h)
    elif code == 1:   # exception
        exc = ctypes.c_uint32.from_buffer(ev, 16).value
        addr = ctypes.c_uint64.from_buffer(ev, 32).value
        first = ctypes.c_uint32.from_buffer(ev, 168).value
        if exc in (0x80000003, 0x4000001F):   # breakpoints
            cont = 0x00010002
        else:
            cont = 0x80010001  # DBG_EXCEPTION_NOT_HANDLED
            if (exc == 0xC0000005 or not first) and reported < 6:
                if not symsReady:
                    dbg.SymSetOptions(0x2 | 0x4 | 0x10); dbg.SymInitialize(hp, None, True); symsReady = True
                else:
                    dbg.SymRefreshModuleList(hp)
                reported += 1
                info = [ctypes.c_uint64.from_buffer(ev, 48 + 8 * i).value for i in range(2)]
                report.write('exception 0x%08x at %s (%s chance) info %x %x thread %d\n' % (exc, name(addr), 'first' if first else 'second', info[0], info[1], tid))
                report.write('\n'.join(stack(tid)) + '\n')
                report.flush()
    elif code == 5:   # exit process
        report.write('exit code %d\n' % ctypes.c_uint32.from_buffer(ev, 16).value)
        k32.ContinueDebugEvent(pid, tid, cont)
        break
    k32.ContinueDebugEvent(pid, tid, cont)
report.close()
