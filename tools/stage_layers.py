"""Reads the per-stage scroll-layer setup out of the game program.

Each stage has a short setup routine in SHINOBI.PPB (table at 0x060A8BF4) that fills
three 48-byte layer records. Those routines are plain straight-line code, so a very
small SH-2 interpreter runs them and the finished records are read back from memory.
"""
B = 0x06040000                                   # SHINOBI.PPB load address
FUNC_TABLE, MAP_NAMES = 0x060A8BF4, 0x060CF09C
LAYERS, STATE = 0x060EA6D8, 0x060EA768
SET_PALETTES = 0x06005EAC                        # gives the three layers and the front one other palettes, -1 = none
d = b""

def rd(a, n):
    if B <= a < B + len(d):
        return int.from_bytes(d[a - B:a - B + n], "big")
    return 0

def sx(v,b): v&=(1<<b)-1; return v-(1<<b) if v>>(b-1) else v
M=0xffffffff
def run(pc,mem,calls,lim=2000):
    r=[0]*16; r[15]=0x6001000; T=0; pr=None; 
    def ld(a,n): 
        a&=M
        return int.from_bytes(bytes(mem.get(a+i,rd(a+i,1)) for i in range(n)),'big')
    def st(a,v,n):
        a&=M
        for i,b in enumerate((v&((1<<8*n)-1)).to_bytes(n,'big')): mem[a+i]=b
    slot=None
    def ex(pc):
        nonlocal T
        o=rd(pc,2); n=o>>8&15; m=o>>4&15; h=o>>12; l=o&15; i8=o&255
        if h==14: r[n]=sx(i8,8)&M
        elif h==7: r[n]=(r[n]+sx(i8,8))&M
        elif h==13: r[n]=ld((pc&~3)+4+i8*4,4)
        elif h==9: r[n]=sx(ld(pc+4+i8*2,2),16)&M
        elif h==6:
            if l==3: r[n]=r[m]
            elif l in(0,1,2): r[n]=sx(ld(r[m],1<<l),8<<l)&M
            elif l in(4,5,6): r[n]=sx(ld(r[m],1<<(l-4)),8<<(l-4))&M; r[m]+=1<<(l-4)
            elif l==13: r[n]=r[m]&0xffff
            elif l==12: r[n]=r[m]&0xff
            elif l==15: r[n]=sx(r[m],16)&M
            elif l==14: r[n]=sx(r[m],8)&M
            else: raise Exception('op %04x@%x'%(o,pc))
        elif h==2 and l in(0,1,2): st(r[n],r[m],1<<l)
        elif h==2 and l in(4,5,6): r[n]-=1<<(l-4); st(r[n],r[m],1<<(l-4))
        elif h==2 and l==9: r[n]&=r[m]
        elif h==2 and l==11: r[n]|=r[m]
        elif h==2 and l==10: r[n]^=r[m]
        elif h==2 and l==8: T=int(r[n]&r[m]==0)
        elif h==1: st(r[n]+(o&15)*4,r[m],4)
        elif h==5: r[n]=ld(r[m]+(o&15)*4,4)
        elif h==0 and l in(4,5,6): st(r[0]+r[n],r[m],1<<(l-4))
        elif h==0 and l in(12,13,14): r[n]=sx(ld(r[0]+r[m],1<<(l-12)),8<<(l-12))&M
        elif o==9: pass
        elif h==8 and n==0: st(r[m]+l,r[0],1)
        elif h==8 and n==1: st(r[m]+l*2,r[0],2)
        elif h==8 and n==4: r[0]=sx(ld(r[m]+l,1),8)&M
        elif h==8 and n==5: r[0]=sx(ld(r[m]+l*2,2),16)&M
        elif h==8 and n==8: T=int(r[0]==sx(i8,8)&M)
        elif h==12 and n==11: r[0]|=i8
        elif h==12 and n==9: r[0]&=i8
        elif h==12 and n==8: T=int(r[0]&i8==0)
        elif h==3 and l==12: r[n]=(r[n]+r[m])&M
        elif h==3 and l==8: r[n]=(r[n]-r[m])&M
        elif h==3 and l==0: T=int(r[n]==r[m])
        elif h==4 and i8 in(0,8,0x18,0x28): r[n]=(r[n]<<{0:1,8:2,0x18:8,0x28:16}[i8])&M
        elif h==4 and i8==0x22: r[n]-=4
        elif h==4 and i8==0x26: r[n]+=4
        else: raise Exception('op %04x@%x'%(o,pc))
    for _ in range(lim):
        o=rd(pc,2)
        if o==0xb: ex(pc+2); return r
        if o>>12==4 and o&255 in(0x0b,0x2b):
            t=r[o>>8&15]; ex(pc+2); calls.append((t,r[4],r[5],r[6]))
            if o&255==0x2b: return r
            pc+=4; continue
        if o>>12 in(10,11):
            ex(pc+2); t=pc+4+2*sx(o,12)
            if o>>12==11: calls.append((t,r[4],r[5],r[6])); pc+=4; continue
            pc=t; continue
        if o>>8 in(0x89,0x8b,0x8d,0x8f):
            tk=T==(1 if o>>8 in(0x89,0x8d) else 0); t=pc+4+2*sx(o,8)
            if o>>8>=0x8d: ex(pc+2); pc=t if tk else pc+4
            else: pc=t if tk else pc+2
            continue
        ex(pc); pc+=2
    raise Exception('limit')

def read_all(program):
    global d
    d = program
    out = {}
    for k in range(18):
        p = rd(MAP_NAMES + 4 * k, 4) - B
        name = d[p:d.index(b"\0", p)].decode("ascii")[:-4]
        mem, calls = {}, []
        run(rd(FUNC_TABLE + 4 * k, 4), mem, calls)
        def g(a, n):
            return int.from_bytes(bytes(mem.get(a + i, 0) for i in range(n)), "big")
        layers = []
        for q in range(3):
            b = LAYERS + 48 * q
            lp = g(b + 32, 4)
            w, h = rd(lp, 1), rd(lp + 1, 1)
            layers.append({"blocks_w": w, "blocks_h": h,
                           "cells": [rd(lp + 2 + i, 1) for i in range(w * h)],
                           "origin_x": g(b + 16, 4), "origin_y": g(b + 20, 4),
                           "scroll_rate_x": g(b + 24, 2), "scroll_rate_y": g(b + 26, 2),
                           "priority": g(STATE + 42 + 2 * q, 2)})
        # usually every layer has its own 256 colours. Stages 3-1 and 6-1 give the third layer those of the second
        for q in range(3):
            layers[q]["palette"] = q
        for f, *numbers in calls:
            if f == SET_PALETTES:
                for q in range(3):
                    if numbers[q] != 0xFFFFFFFF:
                        layers[q]["palette"] = numbers[q]
        out[name] = {"flags": g(STATE + 32, 2), "layers": layers,
                     "camera_min": [g(STATE, 4), g(STATE + 4, 4)],
                     "camera_max": [g(STATE + 8, 4), g(STATE + 12, 4)]}
    return out
