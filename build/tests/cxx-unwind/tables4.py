# tables4.py IN OUT MODE -- turn the FuncInfo3 tables of every exported *4 function into FuncInfo4 tables (hand-made; clang has no FH4)
# MODE: r0 funclet returns the continuation address; r1 one address in the table; r2a/r2b two addresses, funclet returns 0 / 1
import pefile,struct,sys
inp,out,mode=sys.argv[1:4]
pe=pefile.PE(inp);b=bytearray(open(inp,'rb').read());off=pe.get_offset_from_rva
u32=lambda r:struct.unpack_from('<I',b,off(r))[0]; i32=lambda r:struct.unpack_from('<i',b,off(r))[0]
exp={e.name.decode():e.address for e in pe.DIRECTORY_ENTRY_EXPORT.symbols}
iat={i.name.decode():i.address-pe.OPTIONAL_HEADER.ImageBase for d in pe.DIRECTORY_ENTRY_IMPORT for i in d.imports}
def thunk(name):
    t=next(s for s in pe.sections if s.Name.startswith(b'.text'));d=b[t.PointerToRawData:t.PointerToRawData+t.SizeOfRawData];i=-1
    while (i:=d.find(b'\xff\x25',i+1))>=0:
        r=t.VirtualAddress+i
        if r+6+struct.unpack_from('<i',d,i+2)[0]==iat[name]: return r
fh3,fh4=thunk('__CxxFrameHandler3'),thunk('__CxxFrameHandler4');assert fh3 and fh4
pd=pe.OPTIONAL_HEADER.DATA_DIRECTORY[3];fns=[]
for r in range(pd.VirtualAddress,pd.VirtualAddress+pd.Size,12):
    s,e,x=u32(r),u32(r+4),u32(r+8);fl=b[off(x)]>>3;h=None
    if fl&3:
        h=x+4+2*((b[off(x)+2]+1)&~1)
        if u32(h)!=fh3: h=None
    fns.append((s,e,h))
room=exp['fh4_room'];pos=room
def put(d):
    global pos
    r=pos;b[off(r):off(r)+len(d)]=d;pos+=len(d);assert pos<room+16384;return r
def U(v):
    assert v>=0
    if v<1<<7: return bytes([v<<1])
    if v<1<<14: return bytes([(v&63)<<2|1,v>>6])
    if v<1<<21: return bytes([(v&31)<<3|3,(v>>5)&255,v>>13])
    return bytes([(v&15)<<4|7,(v>>4)&255,(v>>12)&255,(v>>20)&255])
R=lambda v:struct.pack('<I',v)
def lea(s,e):                                   # the "lea rax, continuation" of a catch funclet
    d=b[off(s):off(e)];i=d.rfind(b'\x48\x8d\x05')
    return (s+i,s+i+7+struct.unpack_from('<i',d,i+3)[0]) if i>=0 else None
n=0
for name,addr in sorted(exp.items()):
    if not name.endswith('4') : continue
    root=next(f for f in fns if f[0]==addr);
    if not root[2]: print('no table:',name);continue
    fi=u32(root[2]+4);magic,ms,um,nt,tm,ni,im=[u32(fi+4*k) for k in range(7)];flags=u32(fi+36);assert magic==0x19930522
    uw=[(i32(um+8*k),u32(um+8*k+4)) for k in range(ms)];ips=[(u32(im+8*k),i32(im+8*k+4)) for k in range(ni)]
    tb=[]
    for k in range(nt):
        lo,hi,ch,nc,ha=[i32(tm+20*k+4*q) for q in range(5)];tb.append((lo,hi,ch,[tuple(u32(ha+20*c+4*q) for q in range(5)) for c in range(nc)]))
    for s,e,h in fns:
        if not h or u32(h+4)!=fi: continue
        hits=[(t,c) for t in tb for c in t[3] if c[3]==s]
        if s==addr: base,top,frame=-1,ms-1,None
        else: assert len(hits)==1;t,c=hits[0];base,top,frame=t[1]+1,t[2],c[4]
        L=lambda st:-1 if st<=base else st-base-1               # state number inside this function or funclet
        mine=[t for t in tb if t[0]>base and t[2]<=top] if s!=addr else tb
        # a try block nested in a catch block belongs to the funclet only
        if s==addr: mine=[t for t in tb if not any(o is not t and o[1]<t[0]<=o[2] for o in tb)]
        body=b'';at=[]
        for st in range(base+1,top+1):
            to,act=uw[st];o=len(body);at.append(o);d=o-at[L(to)] if L(to)>=0 else o+1
            body+=U(d<<2|(3 if act else 0))+(R(act) if act else b'')
        umap=put(U(len(at))+body) if at else 0
        tbody=b''
        for lo,hi,ch,cs in mine:
            hb=U(len(cs))
            for adj,ti,co,hd,pf in cs:
                fe=next(f for f in fns if f[0]==hd);l=lea(fe[0],fe[1]);m=mode if l else 'r0'
                hb+=bytes([(1 if adj else 0)|(2 if ti else 0)|(4 if co else 0)|{'r0':0,'r1':0x10,'r2a':0x20,'r2b':0x20}[m]])
                hb+=(U(adj) if adj else b'')+(R(ti) if ti else b'')+(U(co) if co else b'')+R(hd)
                if m!='r0':
                    bad=s                                  # the wrong address: the function's first byte
                    # table entries are relative to the function that owns the try block
                    if m=='r1': hb+=U(l[1]-s)
                    else: hb+=U(l[1]-s)+U(bad-s+1) if m=='r2a' else U(bad-s+1)+U(l[1]-s)
                    if b[off(l[0])]==0x48: b[off(l[0]):off(l[0])+7]=b'\xb8'+R({'r1':0,'r2a':0,'r2b':1}[m])+b'\x66\x90'
            tbody+=U(L(lo))+U(L(hi))+U(L(hi+1))+R(put(hb))
        tmap=put(U(len(mine))+tbody) if mine else 0
        ib=b'';last=s;k=0
        for ip,st in sorted(ips):
            if s<=ip<e: ib+=U(ip-last)+U(L(st)+1);last=ip;k+=1
        imap=put(U(k)+ib)
        hdr=(1 if frame is not None else 0)|(8 if umap else 0)|(0x10 if tmap else 0)|(0x20 if flags&1 else 0)
        f4=put(bytes([hdr])+(R(umap) if umap else b'')+(R(tmap) if tmap else b'')+R(imap)+(U(frame) if frame is not None else b''))
        b[off(h):off(h)+8]=R(fh4)+R(f4);n+=1
open(out,'wb').write(b);print(out,mode,n,'functions/funclets,',pos-room,'bytes of tables')
