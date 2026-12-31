"""Loads our Windows DLLs into an emulated processor (pip install unicorn pefile capstone), with stand-ins for Windows and a pretend card, and
counts instructions and Pentium clocks. Used by direct3d.py and opengl.py."""
import pefile,struct,sys,collections,bisect,os
import clocks
from unicorn import *; from unicorn.x86_const import *
R=os.environ.get('REPO',os.path.join(os.path.dirname(os.path.abspath(__file__)),'../..'))+'/driver/windows/build/'      # REPO: another copy, to compare with
u=Uc(UC_ARCH_X86,UC_MODE_32); u.mem_map(0,0x200000); u.mem_map(0x20000000,0x8000000); u.mem_map(0x70000000,0x10000)
heap=[0x20000000]; stubs={}; names=[]; mods={}; stream=bytearray(); st=dict(taken=0,ready=0,token=0,swaps=0,left=0)
def alloc(n): a=heap[0]; heap[0]+=(n+0xffff)&~0xffff; return a
def rd(a,n=1): r=struct.unpack('<%dI'%n,u.mem_read(a,4*n)); return r[0] if n==1 else r
def wr(a,*v): u.mem_write(a,struct.pack('<%dI'%len(v),*[x&0xffffffff for x in v]))
def cs(a):
    s=b''
    while True:
        c=bytes(u.mem_read(a+len(s),1))
        if c==b'\0': return s.decode('latin1')
        s+=c
tls={}
def hwnd(*a): return 0x77
F={ # name: (nargs, fn)
'CreateCompatibleDC':(1,0),'CreateDIBSection':(6,0),'DeleteDC':(1,1),'DeleteObject':(1,1),'GdiFlush':(0,1),'GetObjectA':(3,0),'SelectObject':(2,0),'CharUpperA':(1,lambda a:a),'ClientToScreen':(2,1),'ClipCursor':(1,1),'DrawIconEx':(9,1),'GetCursor':(0,0),'GetCursorPos':(1,1),'GetForegroundWindow':(0,0),'GetIconInfo':(2,0),'GetSystemMetrics':(1,32),'KillTimer':(2,1),'MessageBoxA':(4,1),'OffsetRect':(3,1),'ScreenToClient':(2,1),'SetTimer':(4,1),'SetWindowPos':(7,1),'ShowCursor':(1,0),
'CloseHandle':(1,1),'GetWindowsDirectoryA':(2,0),'CreateEventA':(4,5),'CreateFileA':(7,lambda n,*a:8 if os.environ.get('LOG') and 'LOG' in cs(n) else -1),'CreateThread':(6,0),'DeleteCriticalSection':(1,1),'EnterCriticalSection':(1,1),'ExitProcess':(1,0),'ExitThread':(1,0),'FlushFileBuffers':(1,1),'GetACP':(0,1252),'GetCPInfo':(2,0),'GetCommandLineA':(0,lambda:0x1000),'GetCommandLineW':(0,lambda:0x1100),'GetCurrentThreadId':(0,7),'GetEnvironmentVariableA':(3,lambda n,p,k:(u.mem_write(p,b'2\0'),1)[1] if os.environ.get('LOG') and cs(n)=='DDRAWISA' else 0),'GetFileType':(1,2),'GetLastError':(0,0),'GetModuleFileNameA':(3,lambda h,p,n:(u.mem_write(p,b'C:\\G\\G.EXE\0'),10)[1]),'GetModuleFileNameW':(3,lambda h,p,n:(u.mem_write(p,'C:\\G\0'.encode('utf-16le')),4)[1]),'GetModuleHandleA':(1,0),'GetOEMCP':(0,437),'GetProcAddress':(2,0),'GetStdHandle':(1,3),'GetTickCount':(0,1234),'GetVersion':(0,0xC0000004),'InitializeCriticalSection':(1,1),'LeaveCriticalSection':(1,1),'LoadLibraryA':(1,0),'MultiByteToWideChar':(6,1),'ResumeThread':(1,0),'SetConsoleCtrlHandler':(2,1),'SetEnvironmentVariableA':(2,1),'SetFilePointer':(4,0),'SetLastError':(1,0),'SetStdHandle':(2,1),'SetUnhandledExceptionFilter':(1,0),'TlsAlloc':(0,1),'TlsFree':(1,1),'TlsGetValue':(1,lambda i:tls.get(i,0)),'TlsSetValue':(2,lambda i,v:(tls.__setitem__(i,v),1)[1]),'UnhandledExceptionFilter':(1,0),'VirtualAlloc':(4,lambda a,n,t,p:a or alloc(n)),'VirtualFree':(3,1),'VirtualQuery':(3,0),'WideCharToMultiByte':(8,1),'WriteFile':(5,lambda h,p,n,w,o:(wr(w,n),os.environ.get('LOG') and h==8 and sys.stdout.write(bytes(u.mem_read(p,n)).decode()),1)[2]),'CreateMutexA':(3,9),'DisableThreadLibraryCalls':(1,1),'ReadFile':(5,0),'GetClientRect':(2,lambda w,r:(wr(r,0,0,640,480),1)[1]),'WindowFromDC':(1,0x77)}
u.mem_write(0x1000,b'game\0'); u.mem_write(0x1100,'game\0'.encode('utf-16le'))
def stub(name):
    if name not in stubs: stubs[name]=0x70000000+16*len(names); names.append(name)
    return stubs[name]
def on_stub(uc,a,s,d):
    n=names[(a-0x70000000)//16]; k,f=F[n]; sp=uc.reg_read(UC_X86_REG_ESP); ar=rd(sp,k+1) if k else (rd(sp),)
    v=f(*ar[1:]) if callable(f) else f
    if os.environ.get('V'): print(n,[hex(x) for x in ar[1:]],v)
    uc.reg_write(UC_X86_REG_EAX,(v or 0)&0xffffffff); uc.reg_write(UC_X86_REG_ESP,sp+4+4*k); uc.reg_write(UC_X86_REG_EIP,ar[0])
u.mem_write(0x70000000,b'\xf4'*0x10000)
u.hook_add(UC_HOOK_CODE,on_stub,None,0x70000000,0x7000ffff)
def load(f):
    p=pefile.PE(R+f+'.dll'); b=p.OPTIONAL_HEADER.ImageBase; u.mem_map(b,(p.OPTIONAL_HEADER.SizeOfImage+0xffff)&~0xffff); u.mem_write(b,p.get_memory_mapped_image()); m=mods[f]={(e.name or b'').decode():b+e.address for e in p.DIRECTORY_ENTRY_EXPORT.symbols}
    for d in p.DIRECTORY_ENTRY_IMPORT:
        lib=d.dll.decode().lower()[:-4]
        for i in d.imports: wr(i.address,mods[lib][i.name.decode()] if lib in mods else stub(i.name.decode()))
    call(b+p.OPTIONAL_HEADER.AddressOfEntryPoint,b,1,0); return m
def on_in(uc,port,size,_):
    r=port-0x320
    if port==0x71: return 0
    if not 0<=r<32: return 0xffff
    if r==0: return 0
    if r==0x1c: st['ready']+=1000; return st['ready']&0xffff
    return {0x10:0x4733,0x12:2,0x14:5|st['token']<<8,0x16:len(stream)//16&0xffff,0x18:st['swaps']&0xffff}[r]
def on_out(uc,port,size,v,_):
    r=port-0x320
    if r==0x10: st['token']=v>>8&255
    elif r==0:
        stream.extend(struct.pack('<I',v&0xffffffff))
        if st['left']: st['left']-=1
        else: st['left']=v&0xffff; st['swaps']+=(v>>24)==2
u.hook_add(UC_HOOK_INSN,on_in,None,1,0,UC_X86_INS_IN); u.hook_add(UC_HOOK_INSN,on_out,None,1,0,UC_X86_INS_OUT)
u.hook_add(UC_HOOK_MEM_INVALID,lambda uc,k,a,s,v,_:print('bad access',hex(a),'eip',hex(uc.reg_read(UC_X86_REG_EIP))) or False)
u.reg_write(UC_X86_REG_FPCW,0x7f); u.reg_write(UC_X86_REG_FPTAG,0xffff)
def call(a,*args):
    sp=0x1f0000; raw=b''.join(struct.pack('<f',x) if isinstance(x,float) else struct.pack('<I',x&0xffffffff) for x in args)
    u.mem_write(sp,struct.pack('<I',0x500)+raw); u.reg_write(UC_X86_REG_ESP,sp); u.emu_start(a,0x500); return u.reg_read(UC_X86_REG_EAX)
def com(o,n,*args): return call(rd(rd(o)+4*n),o,*args)
trace=[]; on=[0]
u.hook_add(UC_HOOK_CODE,lambda uc,a,s,d:on[0] and trace.append(a),None,0x10000000,0x12ffffff)
def measure(f):
    trace.clear(); on[0]=1; b=len(stream); f(); on[0]=0
    T,per=clocks.clocks(trace,lambda a:bytes(u.mem_read(a,16))); c=collections.Counter()
    for a,k in per.items(): c[{0x10:'glide2x',0x11:'opengl32',0x12:'ddraw'}[a>>24]]+=k
    return len(trace),T,dict(c),len(stream)-b,per
