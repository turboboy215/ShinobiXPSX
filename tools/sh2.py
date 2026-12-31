"""Small SH-2 interpreter, used to run the game's own loader routines and record
what they register. Only integer instructions the loaders use are implemented.

Set P (unpacked SHINOBI.PPB) and A (A.BIN) before creating a CPU.
hooks maps a routine address to a Python function(cpu); other calls outside
SHINOBI.PPB are skipped and return 0.
"""
P = A = b""
M=0xffffffff
def sx(v,b): v&=(1<<b)-1; return v-(1<<b) if v>>(b-1) else v
class Halt(Exception): pass
class CPU:
    def __init__(s,hooks,mem=None):
        s.m=mem if mem is not None else {}; s.r=[0]*16; s.r[15]=0x60ff000; s.T=0; s.macl=s.mach=0; s.hooks=hooks; s.n=0; s.skipped=set()
    def rb(s,a):
        a&=M; a&=0x1fffffff if a>>28==2 else M
        if a in s.m: return s.m[a]
        if 0x6040000<=a<0x6040000+len(P): return P[a-0x6040000]
        if 0x6004000<=a<0x6004000+len(A): return A[a-0x6004000]
        return 0
    def ld(s,a,n):
        v=0
        for i in range(n): v=v<<8|s.rb(a+i)
        return v
    def st(s,a,v,n):
        a&=M; a&=0x1fffffff if a>>28==2 else M
        for i in range(n): s.m[a+i]=v>>8*(n-1-i)&255
    def call(s,pc,lim=400000):
        s.r[15]-=0; depth=s.r[15]
        while True:
            s.n+=1
            if s.n>lim: raise Halt('limit at %x'%pc)
            o=s.ld(pc,2); h=o>>12; k=o&255
            if o==0xb: s.ex(pc+2); return
            if h==4 and k in(0x0b,0x2b):
                t=s.r[o>>8&15]; s.ex(pc+2); s.sub(t)
                if k==0x2b: return
                pc+=4; continue
            if h==0 and k in(0x23,0x03):   # braf/bsrf
                t=(pc+4+s.r[o>>8&15])&M; s.ex(pc+2)
                if k==3: s.sub(t); pc+=4
                else: pc=t
                continue
            if h in(10,11):
                t=pc+4+2*sx(o,12); s.ex(pc+2)
                if h==11: s.sub(t); pc+=4
                else: pc=t
                continue
            if o>>8 in(0x89,0x8b,0x8d,0x8f):
                tk=s.T==(1 if o>>8 in(0x89,0x8d) else 0); t=pc+4+2*sx(o,8)
                if o>>8>=0x8d: s.ex(pc+2); pc=t if tk else pc+4
                else: pc=t if tk else pc+2
                continue
            s.ex(pc); pc+=2
    def sub(s,t):
        if t in s.hooks: s.hooks[t](s); return
        if 0x6040000<=t<0x6040000+len(P): s.call(t); return
        s.skipped.add(t); s.r[0]=0
    def ex(s,pc):
        r=s.r; o=s.ld(pc,2); n=o>>8&15; m=o>>4&15; h=o>>12; l=o&15; i=o&255
        ld=s.ld; st=s.st
        if h==14: r[n]=sx(i,8)&M
        elif h==7: r[n]=(r[n]+sx(i,8))&M
        elif h==13: r[n]=ld((pc&~3)+4+i*4,4)
        elif h==9: r[n]=sx(ld(pc+4+i*2,2),16)&M
        elif h==6:
            if l==3: r[n]=r[m]
            elif l<3: r[n]=sx(ld(r[m],1<<l),8<<l)&M
            elif l<7:
                v=sx(ld(r[m],1<<(l-4)),8<<(l-4))&M
                if n!=m: r[m]=(r[m]+(1<<(l-4)))&M
                r[n]=v
            elif l==7: r[n]=~r[m]&M
            elif l==8: v=r[m]; r[n]=v&0xffff0000|(v&255)<<8|v>>8&255
            elif l==9: v=r[m]; r[n]=(v<<16|v>>16)&M
            elif l==10: v=-r[m]-s.T; s.T=int(v<0); r[n]=v&M
            elif l==11: r[n]=-r[m]&M
            elif l==12: r[n]=r[m]&255
            elif l==13: r[n]=r[m]&0xffff
            elif l==14: r[n]=sx(r[m],8)&M
            else: r[n]=sx(r[m],16)&M
        elif h==2:
            if l<3: st(r[n],r[m],1<<l)
            elif l in(4,5,6): v=r[m]; r[n]=(r[n]-(1<<(l-4)))&M; st(r[n],v,1<<(l-4))
            elif l==8: s.T=int(r[n]&r[m]==0)
            elif l==9: r[n]&=r[m]
            elif l==10: r[n]^=r[m]
            elif l==11: r[n]|=r[m]
            elif l==13: r[n]=(r[m]<<16|r[n]>>16)&M
            elif l==14: s.macl=(r[n]&0xffff)*(r[m]&0xffff)
            elif l==15: s.macl=sx(r[n],16)*sx(r[m],16)&M
            else: raise Halt('op %04x@%x'%(o,pc))
        elif h==1: st(r[n]+l*4,r[m],4)
        elif h==5: r[n]=ld(r[m]+l*4,4)
        elif h==0:
            if l in(4,5,6): st(r[0]+r[n],r[m],1<<(l-4))
            elif l in(12,13,14): r[n]=sx(ld(r[0]+r[m],1<<(l-12)),8<<(l-12))&M
            elif l==7: s.macl=r[n]*r[m]&M
            elif i==0x1a: r[n]=s.macl
            elif i==0x0a: r[n]=s.mach
            elif i==0x29: r[n]=s.T
            elif o in(9,): pass
            elif o==8: s.T=0
            elif o==0x18: s.T=1
            elif i in(2,0x12,0x22,0x2a): r[n]=0
            else: raise Halt('op %04x@%x'%(o,pc))
        elif h==3:
            a,b=r[n],r[m]; sa,sb=sx(a,32),sx(b,32)
            if l==12: r[n]=(a+b)&M
            elif l==8: r[n]=(a-b)&M
            elif l==0: s.T=int(a==b)
            elif l==2: s.T=int(a>=b)
            elif l==3: s.T=int(sa>=sb)
            elif l==6: s.T=int(a>b)
            elif l==7: s.T=int(sa>sb)
            elif l==14: v=a+b+s.T; s.T=v>>32; r[n]=v&M
            elif l==10: v=a-b-s.T; s.T=int(v<0); r[n]=v&M
            elif l==13: v=sa*sb; s.macl=v&M; s.mach=v>>32&M
            elif l==5: v=a*b; s.macl=v&M; s.mach=v>>32
            else: raise Halt('op %04x@%x'%(o,pc))
        elif h==8:
            if n==0: st(r[m]+l,r[0],1)
            elif n==1: st(r[m]+l*2,r[0],2)
            elif n==4: r[0]=sx(ld(r[m]+l,1),8)&M
            elif n==5: r[0]=sx(ld(r[m]+l*2,2),16)&M
            elif n==8: s.T=int(r[0]==sx(i,8)&M)
            else: raise Halt('op %04x@%x'%(o,pc))
        elif h==12:
            if n==8: s.T=int(r[0]&i==0)
            elif n==9: r[0]&=i
            elif n==10: r[0]^=i
            elif n==11: r[0]|=i
            elif n==7: r[0]=(pc&~3)+4+i*4
            else: raise Halt('op %04x@%x'%(o,pc))
        elif h==4:
            v=r[n]
            if i in(0,0x20): s.T=v>>31; r[n]=v<<1&M
            elif i==1: s.T=v&1; r[n]=v>>1
            elif i==0x21: s.T=v&1; r[n]=sx(v,32)>>1&M
            elif i in(8,0x18,0x28): r[n]=v<<{8:2,0x18:8,0x28:16}[i]&M
            elif i in(9,0x19,0x29): r[n]=v>>{9:2,0x19:8,0x29:16}[i]
            elif i==4: s.T=v>>31; r[n]=(v<<1|v>>31)&M
            elif i==5: s.T=v&1; r[n]=v>>1|(v&1)<<31
            elif i==0x24: r[n]=(v<<1|s.T)&M; s.T=v>>31
            elif i==0x25: r[n]=v>>1|s.T<<31; s.T=v&1
            elif i==0x10: r[n]=(v-1)&M; s.T=int(r[n]==0)
            elif i==0x11: s.T=int(sx(v,32)>=0)
            elif i==0x15: s.T=int(sx(v,32)>0)
            elif i in(0x22,0x12,0x02,0x13,0x03): r[n]=(v-4)&M; st(r[n],s.macl if i==0x12 else 0,4)
            elif i in(0x26,0x16,0x06,0x17,0x07):
                if i==0x16: s.macl=ld(v,4)
                r[n]=(v+4)&M
            elif i in(0x0e,0x1e,0x2e,0x2a,0x1a,0x0a): pass
            else: raise Halt('op %04x@%x'%(o,pc))
        else: raise Halt('op %04x@%x'%(o,pc))
