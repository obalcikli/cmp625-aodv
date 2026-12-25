#!/usr/bin/env python3
"""Paired statistical verification of the proposal claims.
Compares each configuration with its baseline run-by-run (same RngRun = same mobility),
reports mean difference, % change and paired t-test p-values.
Usage: python3 -s analysis/verify_claims.py [results_dir]
"""
import pandas as pd, numpy as np, sys
from scipy import stats
import os
R=(sys.argv[1] if len(sys.argv)>1 else os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','results'))+'/'
E={k:pd.read_csv(R+k+'/results.csv') for k in ['standard','destonly','speed','alpha_high','rwp']}
M=['pdr','nrl','rerr','delayMs','ctrlPackets','throughputKbps']
def paired(a,b,keys=('nNodes','minSpeed','maxSpeed','run')):
    k=list(keys); m=a.merge(b,on=k,suffixes=('_b','_t'))
    out={}
    for x in M:
        d=m[x+'_t']-m[x+'_b']; base=m[x+'_b'].mean()
        t,p=stats.ttest_rel(m[x+'_t'],m[x+'_b'])
        try: w=stats.wilcoxon(m[x+'_t'],m[x+'_b']).pvalue
        except ValueError: w=np.nan
        out[x]=(d.mean(), 100*d.mean()/base if base else np.nan, p, w, len(d))
    return out
def show(title,a,b,by='nNodes'):
    print('\n###',title)
    for n in sorted(a[by].unique())+['ALL']:
        aa=a if n=='ALL' else a[a[by]==n]; bb=b if n=='ALL' else b[b[by]==n]
        o=paired(aa,bb)
        s=f'  {by}={n!s:>4}: '+' | '.join(f"{x} {o[x][0]:+.2f} ({o[x][1]:+.1f}%) p={o[x][2]:.3g}" for x in ['pdr','nrl','rerr','delayMs'])
        print(s, f'n={o["pdr"][4]}')
def sel(df,**kw):
    for k,v in kw.items(): df=df[df[k]==v]
    return df
std,do,sp,ah,rw=E['standard'],E['destonly'],E['speed'],E['alpha_high'],E['rwp']
# sanity: reproducibility between experiments
a=sel(do,alpha=4.0)[['nNodes','run','pdr']]; b=sel(sp,alpha=4,minSpeed=10,maxSpeed=30)[['nNodes','run','pdr']]
mm=a.merge(b,on=['nNodes','run']); print('repro destonly vs speed(10-30) alpha4 identical:',np.allclose(mm.pdr_x,mm.pdr_y), len(mm))
a=sel(do,alpha=4.0)[['nNodes','run','pdr']]; b=sel(ah,alpha=4)[['nNodes','run','pdr']]; mm=a.merge(b,on=['nNodes','run'])
print('destonly a4 (maxDelay50) vs alpha_high a4 (maxDelay150) identical:',np.allclose(mm.pdr_x,mm.pdr_y))
base_std=sel(std,alpha=0.0)
for a_ in [0.5,1,2,4]: show(f'STANDARD mode alpha={a_} vs alpha=0', base_std, sel(std,alpha=a_))
base_do=sel(do,alpha=0.0)
for a_ in [0.5,1,2,4]: show(f'DESTONLY alpha={a_} vs destOnly alpha=0', base_do, sel(do,alpha=a_))
show('destOnly flag alone (alpha=0): destOnly vs standard AODV', base_std, base_do)
show('FULL V-AODV (destOnly, alpha=4) vs STANDARD AODV', base_std, sel(do,alpha=4.0))
show('FULL V-AODV (destOnly, alpha=16, maxDelay150) vs STANDARD AODV', base_std, sel(ah,alpha=16))
for a_ in [4,8,16]: show(f'ALPHA_HIGH (maxDelay150) alpha={a_} vs alpha=0', sel(ah,alpha=0), sel(ah,alpha=a_))
for s in [(10,10),(10,20),(10,30)]:
    b=sel(sp,alpha=0,minSpeed=s[0],maxSpeed=s[1])
    for a_ in [2,4]: show(f'SPEED {s} alpha={a_} vs 0', b, sel(sp,alpha=a_,minSpeed=s[0],maxSpeed=s[1]))
for a_ in [2,4]: show(f'RWP alpha={a_} vs 0', sel(rw,alpha=0), sel(rw,alpha=a_))
