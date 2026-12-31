"""A rough Pentium (P5) clock count of a trace of addresses: pairing rules and the manual's clocks, perfect caches and branch prediction.
A division takes 39 clocks (19 if the game asks for single precision), but only the next floating-point instruction waits for it."""
DIVIDE=39
from capstone import *
from capstone.x86 import *
md=Cs(CS_ARCH_X86,CS_MODE_32); md.detail=True
SIMPLE={'mov','add','sub','and','or','xor','cmp','test','inc','dec','lea','push','pop','nop'}
def info(code,a):
    i=next(md.disasm(code,a)); m=i.mnemonic; ops=i.operands
    mem=any(o.type==X86_OP_MEM for o in ops); dmem=bool(ops) and ops[0].type==X86_OP_MEM; r,w=i.regs_access(); base=lambda x:{'al':'a','ah':'a','ax':'a','eax':'a','bl':'b','bh':'b','bx':'b','ebx':'b','cl':'c','ch':'c','cx':'c','ecx':'c','dl':'d','dh':'d','dx':'d','edx':'d'}.get(x,x)
    R={base(i.reg_name(x)) for x in r}-{'esp','eflags','fpsw'}; W={base(i.reg_name(x)) for x in w}-{'esp','eflags','fpsw'}
    p66=0x66 in i.prefix; disp_imm=mem and any(o.type==X86_OP_IMM for o in ops) and any(o.type==X86_OP_MEM and o.mem.disp for o in ops)
    c=1;pair='N'
    if m in SIMPLE:
        pair='UV'
        if m in('add','sub','and','or','xor','inc','dec') and mem: c=3 if dmem else 2
        if m in('cmp','test') and mem: c=2
        if disp_imm: pair='N'
        if m in('push','pop') and mem: c=2; pair='N'
        if m=='test' and ops[1].type==X86_OP_IMM and not(ops[0].type==X86_OP_REG and i.reg_name(ops[0].reg) in('eax','al')): pair='N'
    elif m in('shl','sal','shr','sar','rol','ror'):
        if ops[1].type==X86_OP_IMM: pair='U'; c=3 if mem else 1
        else: c=4
    elif m.startswith('j'): pair='V'
    elif m=='call': pair='V'
    elif m.startswith('ret'): c=2 if not ops else 3
    elif m in('movsx','movzx'): c=3
    elif m=='imul': c=10
    elif m.startswith('set'): c=1 if not mem else 2
    elif m.startswith('rep'): c=0
    elif m=='sahf': c=2
    elif m in('fnstsw',): c=5
    elif m.startswith('fdiv'): c=1
    elif m.startswith('fist'): c=6
    elif m.startswith('fst'): c=2
    elif m.startswith('fcom'): c=1
    elif m=='fxch': c=0
    elif m.startswith('fadd') or m.startswith('fsub') or m.startswith('fmul'): c=2
    elif m.startswith('fld') or m.startswith('fild'): c=1 if m!='fild' else 3
    elif m in('cld','std'): c=2
    elif m in('in','out'): c=0
    elif m in('mul','cdq'): c=11 if m=='mul' else 2
    else: c=2
    if p66: c+=1
    return dict(m=m,fp=m[0]=='f',div=m.startswith('fdiv'),c=c,p=pair,R=R,W=W,fl=m in('cmp','test','add','sub','and','or','xor','inc','dec'),mem=mem,addr={base(i.reg_name(x)) for o in ops if o.type==X86_OP_MEM for x in(o.mem.base,o.mem.index) if x}-{'esp'})
def clocks(trace,read):
    cache={}; t=0; busy=0; prev=None; k=0; n=len(trace); per={}; lastW=set()
    def get(a):
        if a not in cache: cache[a]=info(read(a),a)
        return cache[a]
    while k<n:
        u=get(trace[k]); c=u['c']
        if u['fp'] and busy>t: per[trace[k]]=per.get(trace[k],0)+busy-t; t=busy
        if u['div']: busy=t+DIVIDE
        agi=1 if u['addr']&lastW else 0; W=set(u['W'])
        if u['p'] in('UV','U') and k+1<n:
            v=get(trace[k+1])
            if v['p'] in('UV','V') and not(u['W']&(v['R']|v['W'])):
                c=max(c,v['c']); 
                if u['c']>1 and v['c']>1 and u['mem'] and v['mem']: c=u['c']+v['c']-1
                per[trace[k]]=per.get(trace[k],0)+c+agi; t+=c+agi; lastW=W|v['W']; k+=2; continue
        per[trace[k]]=per.get(trace[k],0)+c+agi; t+=c+agi; lastW=W; k+=1
    return t,per
