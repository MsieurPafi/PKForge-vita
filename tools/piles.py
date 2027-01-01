#!/usr/bin/env python3
"""Compte, dans des échantillons avec piles, la part du temps passée sous chaque fonction.

Usage : tools/piles.py <pkprobe ARM> <échantillons> <début_ms> <fin_ms> [regex]
Run fait avec PKPROBE_SAMPLE=<échantillons> et PKPROBE_SAMPLE_PILES=1. Avec une regex, seulement
ce qui se passe sous les fonctions qui y répondent. N=<nombre de lignes>. Approché : la pile garde
aussi des appels finis (host/echantillons.c), donc des noms sans rapport.
"""
import struct,sys,subprocess,bisect,collections,os,re
exe,ch,a,b=sys.argv[1:5]; a=float(a);b=float(b); pat=sys.argv[5] if len(sys.argv)>5 else None
sym=[]
for l in subprocess.run(['arm-linux-gnueabihf-nm','-C',exe],capture_output=True,text=True).stdout.splitlines():
    p=l.split(' ',2)
    if len(p)==3 and p[0] and p[1] in 'tTwW' and not p[2].startswith('$'): sym.append((int(p[0],16)&~1,p[2]))
sym.sort(); ad=[x for x,_ in sym]
def nom(pc):
    i=bisect.bisect_right(ad,pc)-1
    return sym[i][1] if i>=0 else '?'
d=open(ch+'.piles','rb').read(); T=8+254*4; tot=0; incl=collections.Counter()
for i in range(0,len(d)-T+1,T):
    ms,n=struct.unpack_from('<II',d,i)
    if not a<=ms<=b: continue
    f=[nom(x&~1) for x in struct.unpack_from(f'<{n}I',d,i+8)]
    if pat:
        q=[j for j,x in enumerate(f) if re.search(pat,x)]
        if not q: continue
        f=f[:q[-1]+1]
    tot+=1
    for x in set(f): incl[x]+=1
print(tot,'piles')
for x,k in incl.most_common(int(os.environ.get('N','70'))): print(f'{100*k/tot:5.1f} % {x[:150]}')
