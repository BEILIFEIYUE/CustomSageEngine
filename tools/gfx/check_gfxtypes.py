import re,sys,subprocess
sys.path.insert(0,'tools/gfx')
import rename_d3d, gen_gfxtypes as g
txt=open('EngineCore/Libraries/Source/WWVegas/WW3D2/gfx/gfxtypes.h').read()
pp=subprocess.run(['x86_64-w64-mingw32-g++','-x','c++','-E','-dD','-P','-I','Dependencies/x64-deps/min-dx8-sdk/d3d8-reference','-'],input='#include <windows.h>\n#include <d3d8.h>\n',capture_output=True,text=True).stdout
d=g.Defs(); d.parse(pp)
back={}
for n in list(d.macros)+list(d.enums)+list(d.structs)+list(d.typedefs)+list(d.member_of)+list(d.alias_of):
    back.setdefault(rename_d3d.rename(n),n)
L=['#include <windows.h>','#include <d3d8.h>','#include "gfxtypes.h"','#include <cstddef>','#include <cstdint>']
for m in re.finditer(r'^    (GFX\w+) = ',txt,re.M):
    n=m.group(1); L.append('static_assert((uint32_t)%s == (uint32_t)%s, "%s");'%(n,back[n],n))
for m in re.finditer(r'^#define (GFX\w+) (?!\()',txt,re.M):
    n=m.group(1)
    if n in back: L.append('static_assert((uint32_t)(%s) == (uint32_t)(%s), "%s");'%(n,back[n],n))
for m in re.finditer(r'^struct (GFX\w+) \{(.*?)^\};',txt,re.M|re.S):
    n=m.group(1); D=back[n]
    L.append('static_assert(sizeof(%s)==sizeof(%s),"%s");'%(n,D,n))
    for f in re.findall(r'\b(\w+)(?:\[[^\]]*\])*;',m.group(2)):
        L.append('static_assert(offsetof(%s,%s)==offsetof(%s,%s),"%s.%s");'%(n,f,D,f,n,f))
open('/tmp/gfxcheck.cpp','w').write('\n'.join(L)+'\n'); print(len(L))
