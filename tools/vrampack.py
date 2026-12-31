"""maxrects packer: rects (w,h,id) into bins (id,W,H); returns {id:(bin,x,y)} , leftover"""
def pack(rects,bins,margin=0):
    free={b:[(margin,0,W-margin,H)] for b,W,H in bins}; out={};left=[]
    for w,h,i in sorted(rects,key=lambda r:(-max(r[0],r[1]),-r[0]*r[1])):
        best=None
        for b,W,H in bins:
            for (x,y,fw,fh) in free[b]:
                if w<=fw and h<=fh:
                    s=(min(fw-w,fh-h),max(fw-w,fh-h))
                    if best is None or s<best[0]: best=(s,b,x,y)
        if not best: left.append(i); continue
        _,b,x,y=best; out[i]=(b,x,y); nf=[]
        for (fx,fy,fw,fh) in free[b]:
            if x>=fx+fw or x+w<=fx or y>=fy+fh or y+h<=fy: nf.append((fx,fy,fw,fh)); continue
            if x>fx: nf.append((fx,fy,x-fx,fh))
            if x+w<fx+fw: nf.append((x+w,fy,fx+fw-x-w,fh))
            if y>fy: nf.append((fx,fy,fw,y-fy))
            if y+h<fy+fh: nf.append((fx,y+h,fw,fy+fh-y-h))
        nf=list(set(nf)); free[b]=[a for a in nf if not any(a is not c and a!=c and a[0]>=c[0] and a[1]>=c[1] and a[0]+a[2]<=c[0]+c[2] and a[1]+a[3]<=c[1]+c[3] for c in nf)]
    return out,left
