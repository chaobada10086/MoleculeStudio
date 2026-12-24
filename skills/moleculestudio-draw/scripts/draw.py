"""Generate editable CDXML with the installed Core chemistry engine. No LLM calls."""
import argparse
import base64
import json
import math
import os
from pathlib import Path
import sys
import subprocess
import shutil
import tempfile
import xml.etree.ElementTree as ET

# The embedded Windows Python omits the script directory from sys.path.
sys.path.insert(0,str(Path(__file__).resolve().parent))


def fields(obj, allowed, required=()):
    if not isinstance(obj, dict) or set(obj) - set(allowed) or set(required) - set(obj):
        raise ValueError('Unknown or missing fields; allowed: ' + ', '.join(allowed))


def number(obj, key, default=100, low=-200000, high=200000):
    value = obj.get(key, default)
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value) or not low <= value <= high:
        raise ValueError('Invalid number: ' + key)
    return value


def string(value):
    if not isinstance(value, str) or not value or len(value) > 6000:
        raise ValueError('Text must contain 1–6000 characters')
    if any(not (c in '\t\n\r' or '\x20' <= c <= '\ud7ff' or '\ue000' <= c <= '\ufffd' or '\U00010000' <= c <= '\U0010ffff') for c in value):
        raise ValueError('Invalid XML character')
    return value


def render(app, data):
    fields(data, ('molecules', 'texts', 'arrows'))
    for key in ('molecules', 'texts', 'arrows'):
        if not isinstance(data.get(key, []), list) or len(data.get(key, [])) > 100:
            raise ValueError(key + ' must be an array with at most 100 entries')
    if not any(data.values()):
        raise ValueError('Drawing is empty')
    if not (app / 'chemistry_open.py').is_file() or not (app / 'chemistry_runtime').is_dir():
        raise ValueError('--app must point to the installed Core directory')
    sys.path.insert(0, str(app))
    from chemistry_open import Chem, name_molecule, to_cdxml
    root = ET.Element('CDXML', BondLength='30', LabelFont='3', LabelSize='10', LineWidth='0.6', BondSpacing='18')
    ET.SubElement(ET.SubElement(root, 'fonttable'), 'font', id='3', charset='utf-8', name='Arial')
    page = ET.SubElement(root, 'page', id='1', BoundingBox='0 0 595.276 841.89', Width='595.276',
                         Height='841.89', DrawingSpace='poster', WidthPages='1', HeightPages='1')
    counter = 10

    def new_id():
        nonlocal counter
        counter += 1
        return str(counter)

    def text(value, x, y, size=10):
        node = ET.SubElement(page, 't', id=new_id(), p=f'{x:g} {y:g}')
        ET.SubElement(node, 's', font='3', size=str(size), face='0').text = string(value)

    boxes = []
    for item in data.get('molecules', []):
        fields(item, ('smiles', 'name', 'x', 'y', 'label'))
        if ('smiles' in item) == ('name' in item):
            raise ValueError('Provide exactly one of smiles or name')
        mol = Chem.MolFromSmiles(string(item['smiles'])) if 'smiles' in item else name_molecule(string(item['name']))
        if mol is None or not 1 <= mol.GetNumAtoms() <= 400:
            raise ValueError('Invalid molecule or atom count outside 1–400')
        fragment = ET.fromstring(to_cdxml(mol)).find('page/fragment')
        points = [tuple(map(float, node.get('p').split())) for node in fragment.iter('n')]
        left, top = min(p[0] for p in points), min(p[1] for p in points)
        right, bottom = max(p[0] for p in points), max(p[1] for p in points)
        dx = number(item, 'x') - (left + right) / 2
        dy = number(item, 'y') - (top + bottom) / 2
        ids = {node.get('id'): new_id() for node in fragment.iter() if node.get('id')}
        for node in fragment.iter():
            for key in ('id', 'B', 'E'):
                if key in node.attrib:
                    node.set(key, ids[node.get(key)])
            if 'p' in node.attrib:
                x, y = map(float, node.get('p').split())
                node.set('p', f'{x+dx:.8f} {y+dy:.8f}')
        page.append(fragment)
        boxes.append([left+dx, top+dy, right+dx, bottom+dy])
        if 'label' in item:
            text(item['label'], left+dx, bottom+dy+25)
    for item in data.get('texts', []):
        fields(item, ('text', 'x', 'y', 'size'), ('text',))
        text(item['text'], number(item, 'x'), number(item, 'y'), number(item, 'size', 10, 4, 96))
    for item in data.get('arrows', []):
        fields(item, ('x', 'y', 'x2', 'y2', 'bend', 'fishhook', 'head', 'width'), ('x', 'y', 'x2', 'y2'))
        coords = [number(item, key) for key in ('x', 'y', 'x2', 'y2')]
        if coords[:2] == coords[2:]:
            raise ValueError('Arrow endpoints must differ')
        bend = number(item, 'bend', 0, -2, 2)
        fishhook = item.get('fishhook', False)
        if type(fishhook) is not bool: raise ValueError('fishhook must be boolean')
        head = number(item, 'head', 3.2 if bend or fishhook else 4, 1, 24)
        width = number(item, 'width', .6, .1, 12)
        ET.SubElement(page, 'arrow', id=new_id(), ArrowheadHead='HalfLeft' if fishhook else 'Full', ArrowheadTail='None',
                      AngularSize=str(math.degrees(4*math.atan(2*bend))),
                      ArrowheadType='Solid', HeadSize=str(head*100/width), ArrowheadWidth=str(head*.7*50/width), LineWidth=str(width),
                      Tail3D=f'{coords[0]:g} {coords[1]:g} 0', Head3D=f'{coords[2]:g} {coords[3]:g} 0')
    return ET.tostring(root, encoding='utf-8', xml_declaration=True), boxes


FORMATS = {'smiles':'chemical/x-daylight-smiles','mol2000':'chemical/x-mdl-molfile',
           'mol3000':'chemical/x-mdl-molfile-v3000','helm':'chemical/x-helm',
           'name':'chemical/x-name','name_zh':'chemical/x-name-zh'}


def document_catalog(ai):
    enum = lambda values: {'type':'string','enum':list(values)}
    return [
        ai.tool('list_query_templates','列出替代基团查询所用模板及连接点数量。',{}),
        ai.tool('list_native_tools','按工具类别或命令关键词查询原生绘图命令。',
                {'query':{'type':'string'}}),
        ai.tool('render_preview','离屏导出整页 PNG。指定 path 返回文件路径；省略时返回 data URL。宽高均给时等比居中留白。',{
            'width':{'type':'integer','minimum':1,'maximum':16384},'height':{'type':'integer','minimum':1,'maximum':16384},
            'dpi':{'type':'number','minimum':1,'maximum':1200},'path':{'type':'string'},'overwrite':{'type':'boolean'}}),
        ai.tool('export_document','按文档实际页面大小导出矢量 SVG、PDF 或 PNG。path 为绝对路径。',{
            'path':{'type':'string'},'overwrite':{'type':'boolean'},'dpi':{'type':'number','minimum':1,'maximum':1200}},['path']),
        ai.tool('clean_structure','按文档默认键长整理文件中的分子。',{}),
        ai.tool('clean_structure_3d','对文件内元素原子调用桌面三维构象整理，写回三维坐标和立体键。缩写须先展开。',{}),
        ai.tool('expand_abbreviations','展开文件中的结构缩写。',{}),
        ai.tool('structure_to_format','读取分子的 SMILES、Molfile、HELM、英文系统名称（name）或离线中文系统名称（name_zh）。',
                {'format':enum(FORMATS)},['format']),
        ai.tool('inspect_stereochemistry','读取结构中的立体化学标注与位置。',{}),
        ai.tool('predict_properties','预测单分子物性。pressure 单位 kPa。',
                {'ph':{'type':'number','minimum':0,'maximum':14},'pressure':{'type':'number','exclusiveMinimum':0}},['ph']),
        ai.tool('predict_nmr','使用桌面本地预测服务计算单分子核磁共振谱。',
                {'nucleus':enum(['1H','13C','19F']),'solvent':{'type':'string'}},['nucleus']),
        ai.tool('native_gesture','按 --native-tools 返回的原生命令在文档坐标绘图。points 使用 --inspect 的相对坐标。',
                {'command':{'type':'string'},'points':{'type':'array','items':{'type':'object','properties':{
                    'x':{'type':'number'},'y':{'type':'number'}},'required':['x','y'],'additionalProperties':False}},
                 'modifiers':{'type':'integer','minimum':0,'maximum':15}},['command','points'])]


def document_call(app, source, name, args):
    if name == 'list_query_templates':
        fields(args,())
        with tempfile.TemporaryDirectory() as temp:
            output=Path(temp)/'templates.xml'
            result=subprocess.run([str(executable(app)),'--ai-query-library',str(output)],cwd=app,capture_output=True,timeout=30)
            if result.returncode or not output.is_file(): raise ValueError('无法读取查询模板库')
            return None, {'templates':[dict(node.attrib) for node in ET.parse(output).getroot()]}
    if name == 'list_native_tools':
        fields(args,('query',))
        query = args.get('query','')
        if not isinstance(query,str): raise ValueError('query 需要字符串')
        matches = [entry for entry in native_gestures(app) if query.casefold() in
                   (entry['category']+' '+entry['command']).casefold()]
        return None, {'count':len(matches),'tools':matches}
    if not source: raise ValueError(name+' 需要源文件或前一步生成的结构')
    if name == 'clean_structure_3d':
        fields(args,())
        with tempfile.TemporaryDirectory() as temp:
            output = Path(temp)/'conformer.cdxml'
            result = subprocess.run([str(executable(app)),'--ai-conformer',str(source),str(output)],
                                    cwd=app,capture_output=True,timeout=120)
            if result.returncode or not output.is_file():
                raise ValueError(result.stderr.decode('utf-8',errors='replace') or '三维整理失败')
            return output.read_bytes(), {'applied':True}
    if name in ('render_preview','export_document'):
        from page_export import export
        fields(args,('width','height','dpi','path','overwrite'),('path',) if name=='export_document' else ())
        return None,export(executable(app),source,args)
    from chemistry_open import run
    mime = 'text/xml'
    if name == 'structure_to_format':
        fields(args,('format',),('format',))
        mime = FORMATS[args['format']]
        action = 'convert'
    elif name == 'predict_nmr':
        fields(args,('nucleus','solvent'),('nucleus',))
        action = {'1H':'nmr1h','13C':'nmr13c','19F':'nmr19f'}[args['nucleus']]
        if 'solvent' in args: action += ';solvent='+string(args['solvent'])
    elif name == 'predict_properties':
        fields(args,('ph','pressure'),('ph',))
        action = 'properties;{};{}'.format(number(args,'ph',low=0,high=14),number(args,'pressure',10,low=1e-12))
    else:
        fields(args,())
        action = {'clean_structure':'clean','expand_abbreviations':'expand','inspect_stereochemistry':'stereolabels'}[name]
    value = run(source.read_text(encoding='utf-8-sig'),'text/xml',mime,action)
    if action in ('clean','expand'):
        return value.encode('utf-8'), {'applied':True}
    return None, {'value':value}


def execute_plan(app, source, calls, attachments, known_compounds=()):
    ai, registry = tool_registry(app)
    document_names = {item['function']['name'] for item in document_catalog(ai)}
    if not isinstance(calls,list) or not 1 <= len(calls) <= 120: raise ValueError('需要 1–120 个调用')
    for call_index,call in enumerate(calls,1):
        fields(call,('tool','args'),('tool','args'))
        if call['tool'] not in registry: raise ValueError(f"第 {call_index} 个调用 {call['tool']}：未知工具")
    from page_export import document_info
    pending, results = [], []
    next_handle = 0
    payload = None
    with tempfile.TemporaryDirectory() as temp:
        def advance(data):
            nonlocal source,payload
            if data is not None:
                payload = data
                source = Path(temp)/'current.cdxml'
                source.write_bytes(data)
        def flush():
            nonlocal next_handle
            if pending:
                data,summary = native_file_api(app,source,pending,attachments,next_handle,known_compounds)
                next_handle = summary.pop('_last_handle')
                advance(data)
                results.extend(summary['results'])
                pending.clear()
        index = 0
        while index < len(calls):
            call = calls[index]
            index += 1
            if call['tool'] not in document_names:
                pending.append(call)
                continue
            flush()
            try:
                if call['tool']=='native_gesture':
                    gestures = [call['args']]
                    while index < len(calls) and calls[index]['tool']=='native_gesture':
                        gestures.append(calls[index]['args'])
                        index += 1
                    data,_ = native_gestures(app,source,gestures)
                    results.extend({'applied':True,'command':g['command']} for g in gestures)
                else:
                    data,result = document_call(app,source,call['tool'],call['args'])
                    results.append(result)
                advance(data)
            except Exception as exc:
                raise ValueError(f"第 {index} 项 {call['tool']}: {exc}") from exc
        flush()
        info = document_info(ET.parse(source).getroot()) if source else {}
    return payload, {'calls':len(results),'results':results,'document':info}


from functools import lru_cache

@lru_cache(maxsize=1)
def tool_registry(app):
    sys.path.insert(0, str(app))
    import ai_assistant as ai
    missing=[name for name in ('drawing_tool_catalog','load_plugins','DrawingTools','tool') if not hasattr(ai,name)]
    if missing:raise ValueError('绘图 Skill 与当前 MoleculeStudio 核心不兼容，请从此版本 AI 设置重新导出 Skill。缺少 '+', '.join(missing))
    manifest = app / 'ai_plugins' / 'plugin.xml'
    if manifest.is_file():
        request = ET.Element('request')
        ET.SubElement(request, 'plugins').append(ET.parse(manifest).getroot())
        for plugin in ai.load_plugins(request):
            if plugin['ok'] != 'true':
                raise ValueError(plugin['error'])
    return ai, {entry['function']['name']: entry for entry in ai.drawing_tool_catalog(True) + document_catalog(ai)}


def executable(app):
    exe = app / 'MoleculeStudio.exe'
    manifest = app / 'manifest.json'
    if manifest.exists():
        candidate = app / Path(json.loads(manifest.read_text(encoding='utf-8'))['exe']).name
        if candidate.is_file(): exe = candidate
    if not exe.is_file(): raise ValueError('找不到 r51 或更高版本的程序')
    return exe


def gesture_xml(gestures):
    if not isinstance(gestures,list) or not 1 <= len(gestures) <= 120:
        raise ValueError('gestures 需要 1–120 个工具手势')
    root = ET.Element('gestures')
    for gesture in gestures:
        fields(gesture, ('command','points','modifiers'), ('command','points'))
        mods = gesture.get('modifiers',0)
        if type(mods) is not int or not 0 <= mods <= 15:
            raise ValueError('modifiers must be an integer from 0 to 15')
        node = ET.SubElement(root,'gesture',command=string(gesture['command']),modifiers=str(mods))
        points = gesture['points']
        if not isinstance(points,list) or not 1 <= len(points) <= 2048:
            raise ValueError('Expected 1–2048 gesture points')
        for point in points:
            fields(point, ('x','y'), ('x','y'))
            ET.SubElement(node,'point',x=str(number(point,'x')),y=str(number(point,'y')))
    return root


def native_gestures(app, source=None, gestures=None):
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        if gestures is None:
            output = work / 'catalog.xml'
            args = ['--ai-tool-list', str(output)]
        else:
            if source and source.suffix.lower() != '.cdxml': raise ValueError('--source requires CDXML')
            root = gesture_xml(gestures)
            plan,output = work/'gestures.xml',work/'result.cdxml'
            ET.ElementTree(root).write(plan,encoding='utf-8')
            args = ['--ai-gestures',str(source) if source else '-',str(plan),str(output)]
        result = subprocess.run([str(executable(app)),*args],cwd=app,capture_output=True,timeout=120)
        if result.returncode or not output.is_file():
            raise ValueError(result.stderr.decode('utf-8',errors='replace') or 'Native tool bridge failed')
        if gestures is None:
            return [dict(node.attrib) for node in ET.parse(output).getroot()]
        return output.read_bytes(), {'gestures':len(gestures)}


def stage(ai,registry,request,calls,attachments,handle_base=0,known_compounds=(),inspect_saved=None):
    engine = ai.DrawingTools(dict(request.find('context').attrib))
    engine.load_scene(request.find('scene'))
    engine.compounds.update({c["cid"]:c for c in known_compounds})
    engine.created_count = handle_base
    if calls is None:
        return engine, None
    if not isinstance(calls,list) or not 1 <= len(calls) <= 120: raise ValueError('tools 需要 1–120 个调用')
    if attachments:
        from ai_attachments import Attachments
        for path in attachments:
            ET.SubElement(request,'image',kind='upload',path=str(path.resolve()))
        engine.attachments = Attachments(request)
    results=[]
    for index,call in enumerate(calls,1):
        fields(call,('tool','args'),('tool','args'))
        if call['tool'] not in registry or call['tool'] in {t['function']['name'] for t in document_catalog(ai)}:
            raise ValueError(f"第 {index} 个调用不支持 {call['tool']}")
        try:
            if call['tool'] == 'read_pdf_pages':
                if not attachments: raise ValueError('read_pdf_pages 需要 --attachment')
                metadata,blocks = engine.attachments.read_pages(call['args'])
                results.append(dict(metadata,content=blocks))
            else:
                params = call['args']
                if engine.context.get('coordinate_system')=='cdxml-page-pt' and call['tool'] in ('draw_smiles','draw_compound'):
                    params=dict(params)
                    params.setdefault('x',float(engine.context['page_width_mm'])*72/25.4/2+engine.molecules*120)
                    params.setdefault('y',float(engine.context['page_height_mm'])*72/25.4/2)
                result=engine.call(call['tool'],params)
                if call['tool']=='inspect_document' and inspect_saved:
                    result['coordinate_system']='cdxml-page-pt'
                    whole=params.get('target','document') in ('document','auto') and not any(
                        k in params for k in ('refs','element','contains')) and params.get('kind','all')=='all'
                    if whole:
                        info=inspect_saved(engine.actions)
                        result.update(layout_bounds=result['bounds'],bounds=info.get('bounds'),document=info)
                if call['tool']=='lookup_compound' and len(calls)>1:
                    result={**result,'ok':True}
                results.append(result)
        except Exception as exc:
            if len(calls)>1 and all(c['tool']=='lookup_compound' for c in calls):
                results.append({'ok':False,'error':str(exc)})
                continue
            raise ValueError(f'第 {index} 个调用 {call["tool"]}：{exc}') from exc
    return engine,results

def scene_result(engine):
    return {'objects':engine.scene,'context':engine.context,'truncated':engine.scene_truncated}


def live(app,window,calls,attachments,revision):
    from live_canvas import exchange
    ai,registry = tool_registry(app)
    request = ET.fromstring(exchange(window,ET.Element('live',op='inspect')))
    current = request.get('revision')
    if revision is not None and revision != current:
        raise ValueError('画布已更改，请重新读取后再编辑')
    if isinstance(calls,list) and len(calls)==1 and isinstance(calls[0],dict) and calls[0].get('tool') in ('list_native_tools','list_query_templates'):
        fields(calls[0],('tool','args'),('tool','args'))
        _,result = document_call(app,None,calls[0]['tool'],calls[0]['args'])
        return {'calls':1,'applied':False,'results':[result]}
    if calls and isinstance(calls,list) and all(isinstance(c,dict) and c.get('tool')=='native_gesture' for c in calls):
        commit = ET.Element('live',op='gestures',revision=current)
        for call in calls: fields(call,('tool','args'),('tool','args'))
        commit.append(gesture_xml([c['args'] for c in calls]))
        return {'calls':len(calls),'applied':True,'status':exchange(window,commit)}
    engine,results = stage(ai,registry,request,calls,attachments)
    if calls is None: return dict(scene_result(engine),revision=current)
    result = {'calls':len(results),'results':results,'applied':False}
    if engine.actions:
        commit = ET.Element('live',op='apply',revision=current)
        actions = ET.SubElement(ET.SubElement(commit,'result',ok='true'),'actions')
        actions.extend(engine.actions)
        result.update(applied=True,status=exchange(window,commit))
    return result


_native_worker=None

def stop_native_worker():
    global _native_worker
    if _native_worker:
        child=_native_worker
        _native_worker=None
        try:
            child.stdin.close()
            child.wait(timeout=2)
        except (OSError,subprocess.TimeoutExpired):
            child.kill()
            child.wait()

def resident_native(exe,source,flag,paths):
    global _native_worker
    import atexit
    from concurrent.futures import ThreadPoolExecutor, TimeoutError
    if _native_worker is None or _native_worker.poll() is not None:
        _native_worker=subprocess.Popen([str(exe),'--ai-stdio'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                                        stderr=subprocess.DEVNULL,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
        atexit.register(stop_native_worker)
    request=ET.Element('request',source=str(source) if source else '-',output=str(paths[-1]))
    if flag=='--ai-apply':request.set('plan',str(paths[0]))
    child=_native_worker
    try:
        child.stdin.write(ET.tostring(request,encoding='utf-8')+b'\n')
        child.stdin.flush()
        with ThreadPoolExecutor(max_workers=1) as reader:
            try: reply=reader.submit(child.stdout.readline).result(timeout=120)
            except TimeoutError:
                child.kill()
                raise ValueError('原生绘图进程超时')
    except (OSError,BrokenPipeError) as e:
        stop_native_worker()
        raise ValueError('原生绘图进程已退出') from e
    if reply.strip()!=b'OK' or not paths[-1].is_file():
        raise ValueError(reply.decode('utf8','replace').strip() or '原生绘图进程没有返回结果')

def native_file_api(app, source, calls=None, attachments=(), handle_base=0,known_compounds=()):
    exe = executable(app)
    ai, registry = tool_registry(app)
    with tempfile.TemporaryDirectory() as temporary:
        work = Path(temporary)
        if source:
            if source.suffix.lower()!='.cdxml': raise ValueError('--source requires a CDXML file')
            source=Path(shutil.copyfile(source,work/'source.cdxml'))
        def invoke(flag, *paths):
            if os.environ.get('MOLECULESTUDIO_RESIDENT_FILES')=='1' and (app/'manifest.json').exists() and json.loads((app/'manifest.json').read_text('utf8')).get('native_stdio'):
                return resident_native(exe,source,flag,paths)
            result = subprocess.run([str(exe), flag, str(source) if source else '-', *map(str,paths)],
                                    cwd=app, capture_output=True, timeout=120)
            if result.returncode or not paths[-1].is_file():
                raise ValueError(result.stderr.decode('utf-8',errors='replace').strip() or '原生文件接口失败，请检查程序版本')
        snapshot = work/'scene.xml'
        invoke('--ai-scene',snapshot)
        request = ET.parse(snapshot).getroot()
        from page_export import document_info
        def apply(actions):
            root = ET.Element('result',ok='true')
            ET.SubElement(root,'actions').extend(actions)
            plan,output=work/'actions.xml',work/'result.cdxml'
            ET.ElementTree(root).write(plan,encoding='utf-8',xml_declaration=True)
            invoke('--ai-apply',plan,output)
            return output
        def inspect_saved(actions):
            path=apply(actions) if actions else source
            return document_info(ET.parse(path).getroot()) if path else {}
        engine,results = stage(ai,registry,request,calls,attachments,handle_base,known_compounds,inspect_saved)
        if calls is None: return {**scene_result(engine),'document':inspect_saved(())}
        if not engine.actions: return None, {'calls':len(results),'results':results,'_last_handle':engine.created_count}
        output=apply(engine.actions)
        return output.read_bytes(), {'calls':len(results),'results':results,'_last_handle':engine.created_count}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app', default=Path(__file__).resolve().parents[3], type=Path)
    parser.add_argument('--windows',action='store_true',help='List open desktop canvases')
    parser.add_argument('--window',type=int,help='Inspect or edit an open window by ID')
    parser.add_argument('--revision',help='Require revision returned by --inspect --window')
    parser.add_argument('--native-tools',action='store_true',help='List native gesture commands and categories')
    parser.add_argument('--attachment',action='append',default=[],type=Path,help='Attach a local reference image or PDF (repeatable)')
    parser.add_argument('--catalog', nargs='?', const='', help='List tool names or get the matching function schemas')
    parser.add_argument('--schemas', action='store_true', help='Return every registered function schema')
    parser.add_argument('--input', type=Path, help='JSON file or - for standard input')
    parser.add_argument('--source', type=Path, help='Existing CDXML for a native tool plan')
    parser.add_argument('--inspect', action='store_true', help='Read object references from source CDXML')
    parser.add_argument('--output', type=Path)
    parser.add_argument('--overwrite', action='store_true')
    args = parser.parse_args()
    temporary = None
    try:
        source = args.source.resolve() if args.source else None
        if args.windows:
            from live_canvas import windows
            print(json.dumps(windows(),ensure_ascii=True))
            return 0
        if args.window is not None and (source or args.output):
            raise ValueError('--window 操作打开的画布，不能与文件输入源或输出文件同时指定')
        if args.window is not None and args.inspect:
            print(json.dumps(live(args.app.resolve(),args.window,None,(),None),ensure_ascii=True))
            return 0
        if args.native_tools:
            print(json.dumps(native_gestures(args.app.resolve()),ensure_ascii=True))
            return 0
        if args.catalog is not None or args.schemas:
            ai, registry = tool_registry(args.app.resolve())
            if args.window is not None:
                for item in document_catalog(ai):
                    if item['function']['name'] not in ('native_gesture','list_native_tools','list_query_templates'): registry.pop(item['function']['name'],None)
            matches = [tool for name,tool in registry.items() if args.schemas or args.catalog in name]
            print(json.dumps(matches if args.catalog or args.schemas else list(registry), ensure_ascii=True))
            return 0
        if args.inspect:
            if not source or args.input or args.output: raise ValueError('--inspect requires --source only')
            print(json.dumps(native_file_api(args.app.resolve(),source),ensure_ascii=True))
            return 0
        if not args.input: raise ValueError('请提供 --input，可用 - 从标准输入读取 JSON')
        if args.output:
            if source and args.output.resolve()==source and not args.overwrite: raise ValueError('请将编辑结果写到新的 CDXML 文件')
            if args.output.suffix.lower() != '.cdxml': raise ValueError('Output must end in .cdxml')
            if args.output.resolve() == args.input.resolve(): raise ValueError('Input and output must differ')
            if args.output.exists() and not args.overwrite: raise FileExistsError('Output already exists')
        if str(args.input) == '-':
            raw = sys.stdin.buffer.read(2_000_001)
        else:
            with args.input.open('rb') as stream:
                raw = stream.read(2_000_001)
        if len(raw) > 2_000_000: raise ValueError('Input is too large')
        data = json.loads(raw.decode('utf-8-sig'))
        if args.window is not None:
            if isinstance(data,dict) and 'gestures' in data:
                fields(data,('gestures',),('gestures',))
                gesture_xml(data['gestures'])
                data={'tools':[{'tool':'native_gesture','args':g} for g in data['gestures']]}
            fields(data,('tools',),('tools',))
            print(json.dumps(live(args.app.resolve(),args.window,data['tools'],args.attachment,args.revision),ensure_ascii=True))
            return 0
        if isinstance(data,dict) and 'tools' in data:
            fields(data,('tools','known_compounds'),('tools',))
            payload,summary = execute_plan(args.app.resolve(), source, data['tools'],args.attachment,data.get('known_compounds',[]))
        elif isinstance(data,dict) and 'gestures' in data:
            fields(data,('gestures',),('gestures',))
            payload,summary = native_gestures(args.app.resolve(), source, data['gestures'])
        else:
            if source: raise ValueError('--source 需要 tools 或 gestures 计划')
            payload,boxes = render(args.app.resolve(), data)
            summary = {'molecules':len(boxes),'bounds':boxes}
        if payload is None:
            print(json.dumps(summary, ensure_ascii=True))
            return 0
        if not args.output: raise ValueError('绘图调用需要 --output')
        with tempfile.NamedTemporaryFile(dir=args.output.parent, suffix='.tmp', delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(payload)
        if args.overwrite:
            os.replace(temporary, args.output)
        else:
            # Atomic no-clobber publication on the Windows target.
            os.link(temporary, args.output)
        print(json.dumps({'output': str(args.output.resolve()), **summary}, ensure_ascii=True))
        return 0
    except Exception as exc:
        print(json.dumps({'error': str(exc)}, ensure_ascii=True), file=sys.stderr)
        return 2
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


if __name__ == '__main__':
    sys.exit(main())
