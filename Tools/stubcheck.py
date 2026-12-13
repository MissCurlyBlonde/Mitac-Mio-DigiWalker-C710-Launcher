import re,subprocess,sys
src=sys.argv[1]
extra=open('./extra.h').read() if __import__('os').path.exists('./extra.h') else ''
orig_extra=extra
consts=set(re.findall(r'#define (\w+) ',extra)); funcs=set(re.findall(r'extern int (\w+)\(',extra))
for it in range(40):
    open('./extra.h','w').write('\n'.join('#define %s %d'%(c,1000+i) for i,c in enumerate(sorted(consts)))+'\n'+'\n'.join('extern int %s();'%f for f in sorted(funcs))+'\n')
    p=subprocess.run(['gcc','-fsyntax-only','-fshort-wchar','-std=gnu11','-Wno-int-conversion','-Wno-incompatible-pointer-types','-Wno-implicit-function-declaration','-include','./windows.h','-include','./extra.h','-I.','-I'+__import__('os').path.dirname(__import__('os').path.abspath(src)),src],capture_output=True,text=True,env={'LC_ALL':'C','PATH':'/usr/bin:/bin'})
    new=False
    for m in re.finditer(r"error: '(\w+)' undeclared",p.stderr):
        n=m.group(1)
        if re.fullmatch(r'[A-Z][A-Z0-9_]*',n) and n not in consts: consts.add(n);new=True
        elif n not in funcs and n not in consts: funcs.add(n);new=True
    if not new: break
errs=[l for l in p.stderr.splitlines() if 'error' in l or ('redefined' in l and src in l)]
# v18: the same macro name defined twice with different values (v17 redefined BAR_H = 30 as 4 and shifted the whole screen) is an error
seen={}
from launcher_source import read_launcher
raw_src = read_launcher(src, encoding='latin-1') if __import__('os').path.basename(src) == 'C710auto.c' else open(src,encoding='latin-1').read()
for n,l in enumerate(raw_src.splitlines(keepends=True),1):
    m=re.match(r'\s*#\s*define\s+(\w+)(\([^)]*\))?[ \t]*(.*)',l)
    if m:
        v=re.sub(r'/\*.*?\*/','',m.group(3)).strip()
        if m.group(1) in seen and seen[m.group(1)][1]!=v:
            errs.append('error: macro %s defined twice with different values: line %d (%s) and line %d (%s)'%(m.group(1),seen[m.group(1)][0],seen[m.group(1)][1],n,v))
        seen.setdefault(m.group(1),(n,v))
# v18: the layout constants the whole screen depends on must keep their values (BAR_H=30 is the top bar; 4 shifted everything in v17)
for k,v in {'SCR_W':'320','SCR_H':'240','BAR_H':'30','FOOT_H':'22','GAP':'6'}.items():
    if k not in seen or seen[k][1]!=v:
        errs.append('error: layout constant %s should be %s but is %s'%(k,v,seen.get(k,(0,'missing'))[1]))
print(len(errs),'errors for',src)
print('\n'.join(errs[:40]))
open('./extra.h','w').write(orig_extra)   # v18: the run adds guessed names to extra.h; put it back so it never gets delivered changed
