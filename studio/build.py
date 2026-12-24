"""Build Studio and its matching engine. Header/source fingerprints prevent stale ABI objects.
Use --clean-engine to force recompilation. --exe names the executable in out/Studio.
Use --cas-csv with an EPA DSSTox 2021r1 CSV to build the optional offline CAS database.
"""
from pathlib import Path
import subprocess, json, hashlib, sys, concurrent.futures, shutil, os
root=Path(__file__).resolve().parents[1]
base=root/'engine'; snap=base; studio=root/'studio'
out=Path(sys.argv[sys.argv.index('--output-dir')+1]).resolve() if '--output-dir' in sys.argv else root/'out/Studio'
out.mkdir(parents=True,exist_ok=True)
aux_state_path=out/'aux_build_state.json'
aux_state=json.loads(aux_state_path.read_text(encoding='utf-8')) if aux_state_path.exists() else {}
clean_all='--clean-all' in sys.argv or '--clean-engine' in sys.argv
def _hash_inputs(paths, extra=''):
    h=hashlib.sha256(extra.encode('utf-8'))
    for p in paths:
        p=Path(p)
        if p.is_file():
            h.update(str(p).encode('utf-8'))
            h.update(p.read_bytes())
    return h.hexdigest()
def run_cached(key, target, inputs, extra, runner):
    digest=_hash_inputs(inputs, extra)
    if not clean_all and Path(target).is_file() and aux_state.get(key)==digest:
        return False
    runner()
    aux_state[key]=digest
    return True
csc=Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
run_cached('BrushWorkspace.exe', out/'BrushWorkspace.exe',
           [studio/'BrushEngine.cs', studio/'BrushWorkspace.cs'], str(csc),
           lambda: subprocess.run([str(csc),'/nologo','/target:winexe','/optimize+',
                '/reference:System.Drawing.dll,System.Windows.Forms.dll,System.Web.Extensions.dll,System.Xml.Linq.dll',
                '/out:'+str(out/'BrushWorkspace.exe'),str(studio/'BrushEngine.cs'),str(studio/'BrushWorkspace.cs')],check=True))
run_cached('DatabaseWorkspace.exe', out/'DatabaseWorkspace.exe',
           [studio/'DatabaseWorkspace.cs'], str(csc),
           lambda: subprocess.run([str(csc),'/nologo','/target:winexe','/optimize+',
                '/reference:System.Drawing.dll,System.Windows.Forms.dll,System.Web.Extensions.dll',
                '/out:'+str(out/'DatabaseWorkspace.exe'),str(studio/'DatabaseWorkspace.cs')],check=True))
engine=out/'engine'; engine.mkdir(parents=True,exist_ok=True)
(out/"ChemistryJobs").mkdir(exist_ok=True)
shutil.copyfile(studio/'chemistry_3d.py',out/'chemistry_3d.py')
shutil.copyfile(studio/'chemistry_open.py',out/'chemistry_open.py')
shutil.copyfile(studio/'iupac_zh.py',out/'iupac_zh.py')
# Preserve the developer's local dictionary. Package only public data in a clean build.
if not (out/'cas_zh_dict.sqlite').exists() or out != root/'out/Studio':
    shutil.copyfile(studio/'assets/cas_zh_public.sqlite',out/'cas_zh_dict.sqlite')
shutil.copyfile(studio/'database_service.py',out/'database_service.py')
shutil.copyfile(studio/'database_web.html',out/'database_web.html')
shutil.copyfile(studio/'database_web_format.js',out/'database_web_format.js')
shutil.copyfile(studio/'database_web.css',out/'database_web.css')
shutil.copyfile(studio/'nmr_spin.py',out/'nmr_spin.py')
shutil.copyfile(studio/'projection_stereo.py',out/'projection_stereo.py')
shutil.copyfile(studio/'branched_alkyl_layout.py',out/'branched_alkyl_layout.py')
(out/'chemistry_runtime').mkdir(exist_ok=True)
if '--cas-csv' in sys.argv:
    from tools.build_cas_lookup import build as build_cas_lookup
    cas_csv=Path(sys.argv[sys.argv.index('--cas-csv')+1]).resolve()
    build_cas_lookup(cas_csv,out/'chemistry_runtime'/'cas_lookup.sqlite3')
shutil.copy2(studio/'OPEN_CHEMISTRY_NOTICES.md', out/'chemistry_runtime'/'THIRD_PARTY_NOTICES.md')
shutil.copy2(studio/'physical_properties.py', out/'physical_properties.py')
# A running chemistry worker keeps the native property libraries loaded.
# Leave identical runtime files in place; changed files must still copy or fail.
def copy_runtime(src,dst):
    import filecmp
    if os.path.isfile(dst) and filecmp.cmp(src,dst,shallow=False):
        return dst
    return shutil.copy2(src,dst)

shutil.copytree(studio/'property_runtime', out/'property_runtime', dirs_exist_ok=True, copy_function=copy_runtime, ignore=shutil.ignore_patterns('__pycache__', '*.pyc', '.gitignore'))
shutil.copyfile(studio/'ai_assistant.py',out/'ai_assistant.py')
for name in ('ai_fragment_edit.py','ai_graph_edit.py'):
    shutil.copyfile(studio/name,out/name)
shutil.copyfile(studio/'ai_attachments.py',out/'ai_attachments.py')
shutil.copyfile(studio/'ai_ocsr_bridge.py',out/'ai_ocsr_bridge.py')
shutil.copytree(studio/'trace_runtime',out/'trace_runtime',dirs_exist_ok=True,copy_function=copy_runtime,ignore=shutil.ignore_patterns('__pycache__'))
shutil.copyfile(studio/'trace_image.py',out/'trace_image.py')
shutil.copyfile(studio/'ai_vector.py',out/'ai_vector.py')
shutil.copyfile(studio/'ai_scene.py',out/'ai_scene.py')
shutil.copyfile(studio/'ai_database.py',out/'ai_database.py')
shutil.copyfile(studio/'ai_local_sources.py',out/'ai_local_sources.py')
for name in ('ocsr_native.py', 'ocsr_geometry_utils.py', 'ocsr_geometry.py', 'ocsr_projection.py', 'ocsr_glyphs.onnx', 'ocsr_junctions.onnx', 'ocsr_formula.onnx', 'ocsr_sequence.onnx', 'ocsr_indices.onnx', 'ocsr_salt_words.onnx', 'ocsr_salt_words.json', 'ocsr_condensed_sequence.onnx'):
    shutil.copyfile(studio/name,out/name)
shutil.copyfile(studio/'ocsr_service.py',out/'ocsr_service.py')
shutil.copyfile(studio/'ocsr_client.py',out/'ocsr_client.py')
subprocess.run([sys.executable,str(studio/'tools/export_ai_ring_catalog.py')],check=True)
subprocess.run([sys.executable,str(studio/'tools/export_ai_tool_reference.py')],check=True)
for name in ('ai_library.py','ai_ring_catalog.json','AI_TOOL_REFERENCE.json','AI_TOOL_API.md','AI 使用说明.md'):shutil.copyfile(studio/name,out/name)
shutil.copyfile(studio/'nicknames.json',out/'nicknames.json')
plugin_source=studio/'ai_plugins'
if (studio/'bio_templates').exists():
    shutil.copytree(studio/'bio_templates',out/'bio_templates',dirs_exist_ok=True)
shutil.copytree(studio/'reagent_templates',out/'reagent_templates',dirs_exist_ok=True)
shutil.copyfile(studio/'reagents.json',out/'reagents.json')
if (studio/'drug_library').exists():
    shutil.copytree(studio/'drug_library',out/'drug_library',dirs_exist_ok=True)
plugin_target=out/'ai_plugins'
if plugin_source.exists():
    if plugin_target.exists():shutil.rmtree(plugin_target)
    shutil.copytree(plugin_source,plugin_target,ignore=shutil.ignore_patterns('__pycache__','*.pyc'))
# Built-in AI drawing skill ships with Core so it can be exported from Settings even
# when no AI addon is installed. The installer is copied next to the executable so the
# manual update button can start the exact same downloader; nothing auto-runs it.
skill_source=root/'skills'/'moleculestudio-draw'
if skill_source.exists():
    skill_target=out/'skills'/'moleculestudio-draw'
    if skill_target.exists():shutil.rmtree(skill_target)
    shutil.copytree(skill_source,skill_target,ignore=shutil.ignore_patterns('__pycache__','*.pyc'))
installer_source=root/'dist'/'MoleculeStudio-OnlineSetup.exe'
if installer_source.exists():shutil.copyfile(installer_source,out/'MoleculeStudio-OnlineSetup.exe')
backend=out/'chemistry_backend.ini'
if not backend.exists():backend.write_text('[Backend]\nPython='+sys.executable+'\n',encoding='utf-16')
compiler_arg=(sys.argv[sys.argv.index('--compiler')+1] if '--compiler' in sys.argv else os.environ.get('MOLECULE_STUDIO_CXX', 'g++'))
compiler=shutil.which(compiler_arg)
if not compiler: raise SystemExit('MinGW-w64 g++ not found. Use --compiler C:/path/to/mingw64/bin/g++.exe or set MOLECULE_STUDIO_CXX.')
compiler=str(Path(compiler).resolve())
compiler_version=subprocess.run([compiler,'--version'],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace',check=True).stdout.strip()
run_cached('OcsrGeometry.dll', out/'OcsrGeometry.dll',
           [studio/'ocsr_native.cpp'], compiler+compiler_version+'-std=c++17-O3',
           lambda: subprocess.run([compiler,'-std=c++17','-O3','-ffp-contract=off','-shared','-static',
                str(studio/'ocsr_native.cpp'),'-o',str(out/'OcsrGeometry.dll')],check=True))
run_cached('BrushSwatch.dll', out/'BrushSwatch.dll',
           [studio/'brush_swatch.cpp', snap/'third_party/tinyxml2/tinyxml2.cpp', snap/'third_party/tinyxml2/tinyxml2.h'], compiler+compiler_version+'-std=c++11-O2',
           lambda: subprocess.run([compiler,'-std=c++11','-O2','-shared','-static','-I'+str(snap),
                str(studio/'brush_swatch.cpp'),str(snap/'third_party/tinyxml2/tinyxml2.cpp'),
                '-lgdiplus','-lgdi32','-o',str(out/'BrushSwatch.dll')],check=True))
run_cached('MoleculeStudioThumb.dll', out/'MoleculeStudioThumb.dll',
           [studio/'cdxml_thumbnail.cpp', snap/'third_party/tinyxml2/tinyxml2.cpp', snap/'third_party/tinyxml2/tinyxml2.h'], compiler+compiler_version+'-std=c++11-O2',
           lambda: subprocess.run([compiler,'-std=c++11','-O2','-shared','-static','-I'+str(snap),str(studio/'cdxml_thumbnail.cpp'),
                str(snap/'third_party/tinyxml2/tinyxml2.cpp'),'-lgdiplus','-lshlwapi','-lole32','-lgdi32','-luuid',
                '-o',str(out/'MoleculeStudioThumb.dll')],check=True))
jobs=int(sys.argv[sys.argv.index('--jobs')+1]) if '--jobs' in sys.argv else min(6,os.cpu_count() or 1)
if jobs<1: raise SystemExit('--jobs must be positive')
if not Path(compiler).with_name('windres.exe').exists(): raise SystemExit('windres.exe must be next to g++.exe')
manifest=json.loads((base/'pre_run_manifest.json').read_text(encoding='utf-8'))
keep={'session.cpp','translate.cpp','native_guard.cpp','ring_geometry.cpp','chemistry_actions.cpp'}
sources=[s.replace(chr(92),'/') for s in manifest['linked_sources']]
sources=[s for s in sources if not s.startswith('tests/') and ('/integration/' not in s or Path(s).name in keep)]
overrides={s:studio/'engine'/Path(s).name for s in sources if (studio/'engine'/Path(s).name).exists()}
overrides.update({'next/core/commands.cpp':studio/'engine/core_commands.cpp','next/core/document.cpp':studio/'engine/core_document.cpp'})
overrides.update({'next/arrows_curves/tools.cpp':studio/'engine/arrows_tools.cpp','next/arrows_curves/preset.cpp':studio/'engine/arrows_preset.cpp'})
overrides['next/arrows_curves/geometry.cpp']=studio/'engine/arrows_geometry.cpp'
overrides['next/arrows_curves/model.cpp']=studio/'engine/arrows_model.cpp'
overrides['next/graphics/render_bridge.cpp']=studio/'engine/graphics_render_bridge.cpp'
overrides['next/render/geometry.cpp']=studio/'engine/render_geometry.cpp'
overrides['next/bonds/geometry.cpp']=studio/'engine/bonds_geometry.cpp'
overrides['next/bonds/adapters.cpp']=studio/'engine/bonds_adapters.cpp'
overrides['next/bonds/spec.cpp']=studio/'engine/bonds_spec.cpp'
overrides['next/graphics/tables.cpp']=studio/'engine/tables.cpp'
overrides['next/experimental/tools.cpp']=studio/'engine/experimental_tools.cpp'
overrides['next/experimental/render_bridge.cpp']=studio/'engine/experimental_render_bridge.cpp'
headers=sorted(list(snap.rglob('*.hpp'))+list(snap.rglob('*.h'))+[studio/'nickname_forms.hpp',studio/'condensed_group.hpp',studio/'center_branches.hpp',studio/'interop.hpp',studio/'clipboard_image.hpp',studio/'arrow_interop.hpp',studio/'compound_catalog.hpp',studio/'reference_compounds.inc',studio/'polyatomic_ion_entries.hpp',studio/'inorganic_entries.inc']+list((studio/'engine').glob('*.hpp'))+list((studio/'engine').glob('*.inc')))
hash_headers=hashlib.sha256()
for p in headers: hash_headers.update(str(p.relative_to(root)).encode());hash_headers.update(p.read_bytes())
header_digest=hash_headers.hexdigest()
state_path=engine/'build_state.json'
state=json.loads(state_path.read_text()) if state_path.exists() else {}
flags=['-std=c++11','-O2','-g1','-I'+str(snap),'-I'+str(studio)]
dx11='--dx11' in sys.argv
studio_flags=flags+((['-DMOLECULE_STUDIO_DX11','-DMOLECULE_STUDIO_DX11_DEFAULT']) if dx11 else [])
records={}
def compile_engine(rel):
    if 'ribbon' in rel or Path(rel).name=='window.cpp':raise RuntimeError('Old UI source: '+rel)
    src=overrides.get(rel,snap/rel); obj=engine/('_'.join(Path(rel).parts)+'.o')
    extra=(studio/'tlc_preferences.hpp').read_bytes() if rel in ('next/experimental/tools.cpp','next/integration/session.cpp','next/experimental/render_bridge.cpp') else ((studio/'tlc_cdxml_writer.inc').read_bytes() if Path(rel).name=='cdxml_writer.cpp' else b'')
    if Path(rel).name=="cdxml_writer.cpp":extra+=(studio/"chemdraw_branch_clearance.hpp").read_bytes()
    if Path(rel).name in ("cdxml_reader.cpp","cdxml_writer.cpp"):extra+=(studio/"brush_path_appearance.hpp").read_bytes()
    if rel=="next/integration/session.cpp":extra+=(studio/"group_attachment.hpp").read_bytes()+(studio/"element_color_settings.hpp").read_bytes()+(studio/"charge_table.hpp").read_bytes()+(studio/"formula.hpp").read_bytes()
    if Path(rel).name in ("cdxml_reader.cpp","session.cpp"):extra+=(studio/"cdxml_encoding.hpp").read_bytes()
    if Path(rel).name in ("cdxml_reader.cpp","cdxml_writer.cpp","session.cpp"):extra+=(studio/"ring_area.hpp").read_bytes()
    if rel=="next/integration/session.cpp":extra+=(studio/"interop.hpp").read_bytes()+(studio/"cdx_binary.hpp").read_bytes()+(studio/"cdx_schema.hpp").read_bytes()
    if rel=="next/integration/session.cpp":extra+=(studio/"compressed_document.hpp").read_bytes()
    digest=hashlib.sha256(src.read_bytes()+extra+header_digest.encode()+compiler.encode()+repr(flags).encode()).hexdigest()
    if '--clean-engine' in sys.argv or state.get(rel)!=digest or not obj.exists():
        result=subprocess.run([compiler]+flags+['-I'+str((snap/rel).parent),'-c',str(src),'-o',str(obj)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
        if result.returncode:raise RuntimeError(str(src)+'\n'+result.stdout)
    return obj,digest
with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
    built=list(pool.map(compile_engine,sources))
objects=[p for p,digest in built]
state_path.write_text(json.dumps({s:digest for s,(p,digest) in zip(sources,built)},indent=2),encoding='utf-8')
exe=out/('MoleculeStudio-fixed.exe' if '--side-by-side' in sys.argv else ('MoleculeStudio-dx11.exe' if dx11 else 'MoleculeStudio.exe'))
if '--exe' in sys.argv:exe=out/Path(sys.argv[sys.argv.index('--exe')+1]).name
from tools.build_tachyon import build as build_tachyon
objects.extend(build_tachyon(studio,out,compiler))

def parse_depfile(dep_path):
    raw=dep_path.read_text(encoding='utf-8',errors='replace')
    joined=raw.replace('\\\r\n',' ').replace('\\\n',' ')
    sep=-1
    for i,ch in enumerate(joined):
        if ch==':' and (i+1==len(joined) or joined[i+1].isspace()):
            sep=i; break
    if sep<0: return []
    rhs=joined[sep+1:]
    deps=[]; buf=[]; i=0; n=len(rhs)
    while i<n:
        ch=rhs[i]
        if ch=='\\' and i+1<n and rhs[i+1]==' ':
            buf.append(' '); i+=2; continue
        if ch.isspace():
            if buf: deps.append(''.join(buf)); buf=[]
            i+=1; continue
        buf.append(ch); i+=1
    if buf: deps.append(''.join(buf))
    seen=set(); ordered=[]
    for item in deps:
        p=str(Path(item).resolve())
        if p not in seen: seen.add(p); ordered.append(p)
    return ordered

def file_sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

studio_units=[studio/'studio.cpp', studio/'canvas_scroll.cpp']
studio_unit_flags=studio_flags+['-Wall','-Wextra','-Wno-misleading-indentation']
studio_state_path=out/'studio_build_state.json'
studio_state=json.loads(studio_state_path.read_text(encoding='utf-8')) if studio_state_path.exists() else {}
clean_studio='--clean-studio' in sys.argv or '--clean-engine' in sys.argv

def studio_unit_fresh(entry, obj, dep_file):
    if clean_studio or not entry or not obj.exists() or not dep_file.exists():
        return False
    if entry.get('compiler')!=compiler or entry.get('compiler_version')!=compiler_version or entry.get('flags')!=studio_unit_flags:
        return False
    deps=entry.get('deps')
    if not deps:
        return False
    for dep_str, expected in deps.items():
        dp=Path(dep_str)
        if not dp.is_file() or file_sha256(dp)!=expected:
            return False
    return True

def compile_studio_unit(src):
    key=str(src.relative_to(studio)).replace('\\','/')
    obj=out/(src.stem+'.o')
    dep_file=out/(src.stem+'.d')
    if studio_unit_fresh(studio_state.get(key), obj, dep_file):
        return key, obj, studio_state[key], '', False
    cmd=[compiler]+studio_unit_flags+['-MMD','-MF',str(dep_file),'-c',str(src),'-o',str(obj)]
    result=subprocess.run(cmd,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    if result.returncode:
        raise RuntimeError(str(src)+'\n'+result.stdout)
    dep_list=parse_depfile(dep_file)
    src_resolved=str(src.resolve())
    if src_resolved not in dep_list:
        dep_list.insert(0, src_resolved)
    entry={
        'compiler': compiler,
        'compiler_version': compiler_version,
        'flags': studio_unit_flags,
        'deps': {d: file_sha256(d) for d in dep_list if Path(d).is_file()},
    }
    return key, obj, entry, result.stdout, True

with concurrent.futures.ThreadPoolExecutor(max_workers=min(jobs, len(studio_units))) as pool:
    studio_built=list(pool.map(compile_studio_unit, studio_units))

studio_objs=[]
build_log_parts=[]
new_studio_state={}
for key, obj, entry, log_out, rebuilt in studio_built:
    studio_objs.append(obj)
    new_studio_state[key]=entry
    if log_out: build_log_parts.append(log_out)
    print(f"[studio] {'compiled' if rebuilt else 'cached'} {obj.name}")
studio_state_path.write_text(json.dumps(new_studio_state,indent=2),encoding='utf-8')
(out/'build.log').write_text(''.join(build_log_parts),encoding='utf-8')
libs=['-lusp10','-lws2_32','-lopengl32','-lglu32','-lgdiplus','-lgdi32','-luser32','-lcomdlg32','-lcomctl32','-lshell32','-lole32','-loleaut32','-luuid','-limm32','-lcrypt32','-lversion','-lcabinet']
if dx11:libs+=['-ld3d11','-ldxgi','-ld3dcompiler']
resource=out/'app-resource.o'
rc_inputs=[studio/'app.rc']+sorted((studio/'assets'/'app-icons').glob('*.ico'))
run_cached('app-resource.o', resource, rc_inputs, str(Path(compiler).with_name('windres.exe')),
           lambda: subprocess.run([str(Path(compiler).with_name('windres.exe')),'-i','app.rc','-o',str(resource),'-O','coff'],cwd=studio,check=True))
objcopy=str(Path(compiler).with_name('objcopy.exe'))
debug=out/(exe.name+'.debug')
link_inputs=studio_objs+[resource]+objects
link_key='link:'+exe.name
link_digest=_hash_inputs(link_inputs, compiler+compiler_version+repr(libs)+str(dx11))
if '--force-link' in sys.argv or clean_all or not exe.is_file() or not debug.is_file() or aux_state.get(link_key)!=link_digest:
    result=subprocess.run([compiler,'-static','-Wl,--build-id=sha1','-mwindows','-o',str(exe)]+[str(p) for p in studio_objs]+[str(resource)]+[str(p) for p in objects]+libs,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    with (out/'build.log').open('a',encoding='utf-8') as f:f.write(result.stdout)
    if result.returncode:raise RuntimeError(result.stdout)
    # Keep the shipped executable and its private line tables together by exact hash.
    subprocess.run([objcopy,'--only-keep-debug',str(exe),str(debug)],check=True)
    subprocess.run([objcopy,'--strip-debug',str(exe)],check=True)
    subprocess.run([objcopy,'--add-gnu-debuglink='+debug.name,exe.name],cwd=out,check=True)
    archive=out/'symbols'/hashlib.sha256(exe.read_bytes()).hexdigest()
    archive.mkdir(parents=True,exist_ok=True)
    shutil.copy2(exe,archive/'MoleculeStudio.exe')
    shutil.copy2(debug,archive/'MoleculeStudio.debug')
    if dx11:
        subprocess.run([sys.executable,str(studio/'tools/resolve_dump.py'),'--self-test',str(archive),
                        '--addr2line',str(Path(compiler).with_name('addr2line.exe'))],check=True)
    aux_state[link_key]=link_digest
else:
    print(f'[studio] cached {exe.name}')
aux_state_path.write_text(json.dumps(aux_state,indent=2),encoding='utf-8')
record={'native_stdio':True,'exe':str(exe),'exe_sha256':hashlib.sha256(exe.read_bytes()).hexdigest(),'headers_sha256':header_digest,'engine_sources':{s:{'path':str(overrides.get(s,snap/s)),'sha256':hashlib.sha256(overrides.get(s,snap/s).read_bytes()).hexdigest()} for s in sources},'studio_sources':{str(p.relative_to(studio)):hashlib.sha256(p.read_bytes()).hexdigest() for p in studio_units+sorted(studio.glob('*.hpp'))},'old_ui_linked':False,'backend_sources':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in [studio/'chemistry_open.py',studio/'physical_properties.py',studio/'projection_stereo.py',studio/'branched_alkyl_layout.py',studio/'chemistry_3d.py',studio/'nicknames.json',studio/'ai_assistant.py',studio/'ai_scene.py',studio/'ai_database.py',studio/'database_service.py',studio/'database_web_format.js',studio/'database_web.css',studio/'iupac_zh.py',studio/'ai_vector.py',studio/'trace_image.py',studio/'ocsr_native.py',studio/'ocsr_native.cpp',studio/'ocsr_geometry_utils.py',studio/'ocsr_geometry.py',studio/'ocsr_projection.py',studio/'ocsr_glyphs.onnx',studio/'ocsr_junctions.onnx',studio/'ocsr_formula.onnx',studio/'ocsr_sequence.onnx',studio/'ocsr_indices.onnx',studio/'ocsr_salt_words.onnx',studio/'ocsr_salt_words.json',studio/'ocsr_condensed_sequence.onnx',studio/'ocsr_service.py',studio/'ai_fragment_edit.py',studio/'ai_graph_edit.py',studio/'ai_library.py',studio/'ai_ring_catalog.json',studio/'AI_TOOL_REFERENCE.json',studio/'drug_library/drugs_chembl.tsv']}}
(out/'manifest.json').write_text(json.dumps(record,indent=2),encoding='utf-8')
if dx11 and '--skip-interaction-check' not in sys.argv:
    subprocess.run([sys.executable, str(studio/'tools/check_interaction.py'), str(exe)], check=True)
if '--deploy-dir' in sys.argv:
    deploy_dir=Path(sys.argv[sys.argv.index('--deploy-dir')+1]).resolve()
    deploy_dir.mkdir(parents=True,exist_ok=True)
    deploy_files=[
        exe.name, debug.name, 'BrushWorkspace.exe', 'DatabaseWorkspace.exe',
        'OcsrGeometry.dll', 'BrushSwatch.dll', 'MoleculeStudioThumb.dll',
        'database_service.py', 'database_web.html', 'database_web_format.js', 'database_web.css',
        'ocsr_geometry.py', 'ocsr_geometry_utils.py', 'ocsr_native.py',
        'ocsr_projection.py', 'ocsr_service.py', 'ocsr_client.py',
        'chemistry_3d.py', 'chemistry_open.py', 'nmr_spin.py', 'iupac_zh.py',
        'physical_properties.py', 'projection_stereo.py', 'branched_alkyl_layout.py',
        'trace_image.py', 'ai_assistant.py', 'ai_attachments.py', 'ai_database.py',
        'ai_fragment_edit.py', 'ai_graph_edit.py', 'ai_library.py', 'ai_local_sources.py',
        'ai_ocsr_bridge.py', 'ai_scene.py', 'ai_vector.py',
        'ai_ring_catalog.json', 'AI_TOOL_REFERENCE.json', 'AI_TOOL_API.md', 'AI 使用说明.md',
        'nicknames.json', 'reagents.json',
    ]
    for name in deploy_files:
        src_f=out/name
        if src_f.is_file():
            copy_runtime(src_f, deploy_dir/name)
    print(f'[deploy] synced {deploy_dir}')
print(exe)
