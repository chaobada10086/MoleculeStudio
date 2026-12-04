from pathlib import Path
import hashlib,subprocess,concurrent.futures,shutil
def build(studio,out,compiler):
    src=studio/'third_party/tachyon/src'
    objdir=out/'engine/tachyon'
    objdir.mkdir(parents=True,exist_ok=True)
    gcc=Path(compiler).with_name('gcc.exe')
    flags=['-O2','-std=gnu99','-DTHR','-DUSEPOSIXTHREADS','-DWIN32','-DUSESINGLEFLT']
    common=hashlib.sha256((str(gcc)+repr(flags)).encode()+b''.join(p.read_bytes() for p in sorted(src.glob('*.h')))).digest()
    def compile_unit(source):
        obj=objdir/(source.stem+'.o');stamp=obj.with_suffix('.sha256')
        key=hashlib.sha256(common+source.read_bytes()).hexdigest()
        if not obj.exists() or not stamp.exists() or stamp.read_text()!=key:
            extra=['-include','winsock2.h'] if source.name=='parallel.c' else []
            subprocess.run([gcc,*flags,*extra,'-c',source,'-o',obj],check=True)
            stamp.write_text(key)
        return obj
    shutil.copyfile(src.parent/'LICENSE',out/'Tachyon-LICENSE.txt')
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        return list(pool.map(compile_unit,sorted(p for p in src.glob('*.c') if p.name!='parvol.c')))
