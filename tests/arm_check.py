import sys, pathlib, subprocess
a=pathlib.Path(sys.argv[1]);sys.path.insert(0,str(a/'ihu')); import toolchain as t
out=pathlib.Path('check');out.mkdir(exist_ok=True)
spec=t.parse_spec([str(a/'ihu/openihu/spec/coredll.spec'),'view/coredll_more.spec'])
(out/'imports_coredll.h').write_text('#pragma once\n'+''.join('%s ihu_x_%s(%s);\n#define %s ihu_x_%s\n'%(r,f,', '.join(args) or 'void',f,f) for d,r,f,args in spec))
for src in ['video.c','map_video.c','screen.c','shell.cpp','main.cpp','carplay.c','android.c','display.c','map.c']:
 subprocess.run(['clang','-target','thumbv7-windows-msvc','-fno-exceptions','-fno-rtti','-fno-threadsafe-statics','-ffreestanding','-O2','-Icheck','-I'+str(a/'view'),'-I'+str(a/'ihu/openihu/include'),'-I'+str(a/'ihu/libc'),'-DAPP_NAME="Lysview"','-DAPP_VERSION="Lysview Dual 2.0.2-D04"','-c','view/'+src,'-o','check/'+src+'.obj'],check=True)
