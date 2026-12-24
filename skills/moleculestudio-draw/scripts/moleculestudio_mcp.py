"""MoleculeStudio local MCP server. Uses MCP 1.x in the host Python environment."""
import asyncio
import hashlib
import json
import os
import re
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import time
import uuid
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve()
if sys.argv[1:2] == ['--print-config']:
    from importlib.util import find_spec
    from mcp_launch import configuration
    if find_spec('mcp') is None:
        raise SystemExit('Run with a Python environment containing mcp>=1,<2')
    try:
        print(json.dumps(configuration(HERE), indent=2))
    except (ValueError, OSError) as exc:
        raise SystemExit(str(exc))
    raise SystemExit(0)

if len(sys.argv) >= 3:
    PYTHON, CLI = sys.argv[1:3]
else:
    from mcp_launch import chemistry_python
    CLI = str(HERE.with_name('draw.py'))
    PYTHON = str(chemistry_python(HERE.parents[3]))

worker_args = dict(zip(sys.argv[5::2], sys.argv[6::2])) if sys.argv[3:4] == ['--worker'] else {}
STATE = (Path(worker_args['--state-dir']) if '--state-dir' in worker_args else
         Path(os.getenv('LOCALAPPDATA') or tempfile.gettempdir())/'MoleculeStudio'/'MCP-jobs')
STATE.mkdir(parents=True,exist_ok=True)
DB = STATE/'jobs.sqlite3'
DIRECT = {'lookup_compound','draw_scheme','draw_reaction','draw_smiles','render_preview',
          'export_document','inspect_document','set_page_layout','move_objects','add_text','list_native_tools',
          'db_draw_reagent','db_draw_reaction'}
DB_STANDALONE = {'lookup_cas_offline','translate_chemical_name','db_manage_libraries','db_search_reagents',
                 'db_save_reagent','db_import_export','db_search_reactions','db_save_reaction',
                 'db_find_linked','db_attachments'}
LATEST = None
COMPOUNDS = {}


def invoke(args, plan=None):
    run = subprocess.run([PYTHON,'-X','utf8',CLI,*args],input=json.dumps(plan).encode() if plan else b'',
                         capture_output=True,timeout=360)
    if run.returncode:
        raise ValueError(run.stderr.decode('utf8','replace').strip()[-3000:])
    return json.loads(run.stdout)


def connect():
    db = sqlite3.connect(DB,timeout=10)
    db.row_factory = sqlite3.Row
    db.execute('CREATE TABLE IF NOT EXISTS jobs (id TEXT PRIMARY KEY, fingerprint TEXT, request_id TEXT UNIQUE, '
               'destination TEXT, state TEXT, created REAL, payload TEXT, result TEXT)')
    db.execute('CREATE TABLE IF NOT EXISTS idle_workers (worker TEXT PRIMARY KEY, engine TEXT, next_job TEXT, expires REAL)')
    return db


def execute(payload):
    args = ['--input','-']
    for k in ('source','output'):
        if payload.get(k):
            args.extend(['--'+k,payload[k]])
    for path in payload.get('attachments', []):
        args.extend(['--attachment', path])
    if payload.get('overwrite'):
        args.append('--overwrite')
    return invoke(args,{'tools':payload['calls'],'known_compounds':payload.get('known_compounds',[])})


def start_worker(job):
    command=[PYTHON,str(HERE),PYTHON,CLI,'--worker',job]
    data_dir = os.environ.get('MOLECULE_STUDIO_DATA_DIR')
    if data_dir:
        command.extend(['--data-dir', str(Path(data_dir).resolve())])
    command.extend(['--state-dir', str(STATE.resolve())])
    if os.name=='nt':
        # Windows MCP hosts can terminate the entire stdio process tree at disconnect.
        # WMI starts the local worker under the same user outside that tree.
        script = ("$ErrorActionPreference='Stop';"
                  "$startup=New-CimInstance -ClientOnly -ClassName Win32_ProcessStartup -Property @{ShowWindow=[uint16]0};"
                  "$r=Invoke-CimMethod -ClassName Win32_Process -MethodName Create "
                  "-Arguments @{CommandLine=$env:MOLECULESTUDIO_JOB_COMMAND;ProcessStartupInformation=$startup};"
                  "if($r.ReturnValue -ne 0){throw ('Cannot start worker: '+$r.ReturnValue)}")
        env=dict(os.environ,MOLECULESTUDIO_JOB_COMMAND=subprocess.list2cmdline(command))
        result=subprocess.run(['powershell.exe','-NoProfile','-NonInteractive','-Command',script],
                              env=env,capture_output=True,stdin=subprocess.DEVNULL,timeout=8,
                              creationflags=subprocess.CREATE_NO_WINDOW)
        if result.returncode:
            raise OSError(result.stderr.decode(errors='replace'))
    else:
        subprocess.Popen(command,stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,
                         stderr=subprocess.DEVNULL,start_new_session=True)


def run_job(job):
    with connect() as db:
        row = db.execute('SELECT payload FROM jobs WHERE id=?',(job,)).fetchone()
    try:
        payload=json.loads(row['payload'])
        sys.path.insert(0,str(Path(CLI).parent))
        from draw import execute_plan
        app=Path(CLI).resolve().parents[3]
        data,summary=execute_plan(app,Path(payload['source']) if payload.get('source') else None,payload['calls'],
                                  [Path(p) for p in payload.get('attachments',[])],payload.get('known_compounds',[]))
        result=summary
        if data is not None:
            if not payload.get('output'):raise ValueError('绘图调用需要 output')
            destination=Path(payload['output'])
            with tempfile.NamedTemporaryFile(dir=destination.parent,suffix='.tmp',delete=False) as stream:
                temporary=Path(stream.name)
            try:
                temporary.write_bytes(data)
                if payload.get('overwrite'):os.replace(temporary,destination)
                else:os.link(temporary,destination)
            finally:
                temporary.unlink(missing_ok=True)
            result={'output':str(destination),**summary}
        state = 'completed'
    except Exception as exc:
        message=str(exc)
        match=re.search(r'第\s*(\d+)\s*(?:个调用|项)\s*([a-z_]+)[：:]\s*(.*)',message,re.S)
        result={'error':message,'code':'DRAW_CALL_FAILED' if match else 'DRAW_FAILED','message':match[3] if match else message,
                'callIndex':int(match[1]) if match else None,'tool':match[2] if match else None,'field':(re.search(r'\$\.[A-Za-z0-9_.\[\]]+',message)[0] if re.search(r'\$\.[A-Za-z0-9_.\[\]]+',message) else None)}
        state='failed'
    with connect() as db:
        db.execute('UPDATE jobs SET state=?,result=? WHERE id=?',(state,json.dumps(result),job))


def engine_key():
    # A server started after an app update must not reuse modules loaded before the update.
    app=Path(CLI).resolve().parents[3]
    modules = (HERE, Path(CLI), app/'manifest.json', app/'ai_assistant.py', app/'ai_scene.py',
               app/'ai_database.py', app/'database_service.py', app/'iupac_zh.py',
               app/'ai_ocsr_bridge.py', app/'ai_plugins'/'draw_plugin.py')
    stamps = ','.join(str(p.stat().st_mtime_ns) if p.exists() else '-' for p in modules)
    data_dir = os.environ.get('MOLECULE_STUDIO_DATA_DIR')
    return '|'.join((str(Path(CLI).resolve()), str(Path(data_dir).resolve()) if data_dir else '', stamps))


def worker(job):
    os.environ["MOLECULESTUDIO_RESIDENT_FILES"]="1"
    worker_id=uuid.uuid4().hex
    key=engine_key()
    while job:
        run_job(job)
        deadline=time.time()+40
        with connect() as db:
            db.execute('INSERT OR REPLACE INTO idle_workers VALUES(?,?,NULL,?)',(worker_id,key,deadline))
        job=None
        while not job:
            with connect() as db:
                row=db.execute('SELECT next_job FROM idle_workers WHERE worker=?',(worker_id,)).fetchone()
                if row and row[0]:
                    job=row[0]
                    db.execute('DELETE FROM idle_workers WHERE worker=?',(worker_id,))
                elif time.time()>=deadline:
                    removed=db.execute('DELETE FROM idle_workers WHERE worker=? AND next_job IS NULL',(worker_id,)).rowcount
                    if removed or not row:return
            if not job:time.sleep(.045)


def reserve(payload, request_id):
    fingerprint = hashlib.sha256(json.dumps([CLI,{k:v for k,v in payload.items() if k!='known_compounds'}],sort_keys=True).encode()).hexdigest()
    destination = os.path.normcase(payload.get('output',''))
    with connect() as db:
        db.execute('BEGIN IMMEDIATE')
        db.execute("UPDATE jobs SET state='failed',result=? WHERE state='running' AND created<?",
                   (json.dumps({'error':'Worker expired. Check the output before retrying.'}),time.time()-600))
        db.execute("DELETE FROM jobs WHERE state!='running' AND created<?",(time.time()-7*86400,))
        if request_id:
            row=db.execute('SELECT * FROM jobs WHERE request_id=?',(request_id,)).fetchone()
            if row:
                if row['fingerprint']!=fingerprint:
                    raise ValueError('request_id already belongs to a different draw request')
                return row['id']
        if destination:
            row=db.execute("SELECT * FROM jobs WHERE destination=? AND state='running'",(destination,)).fetchone()
            if row:
                if row['fingerprint']==fingerprint and not request_id:
                    return row['id']
                raise ValueError('Another job is writing this output: '+row['id'])
        job=uuid.uuid4().hex
        db.execute('INSERT INTO jobs (id,fingerprint,request_id,destination,state,created,payload,result) VALUES(?,?,?,?,?,?,?,?)',
                   (job,fingerprint,request_id or None,destination,'running',time.time(),json.dumps(payload),None))
        key=engine_key()
        idle=db.execute('SELECT worker FROM idle_workers WHERE engine=? AND next_job IS NULL AND expires>? LIMIT 1',(key,time.time()+1)).fetchone()
        if idle:
            db.execute('UPDATE idle_workers SET next_job=? WHERE worker=?',(job,idle[0]))
            return job
        db.execute('DELETE FROM idle_workers WHERE expires<? AND next_job IS NULL',(time.time()-60,))
    try:
        start_worker(job)
    except (OSError,subprocess.SubprocessError) as exc:
        with connect() as db:
            db.execute("UPDATE jobs SET state='failed',result=? WHERE id=?",(json.dumps({'error':str(exc)}),job))
    return job


def status(job):
    with connect() as db:
        db.execute("UPDATE jobs SET state='failed',result=? WHERE id=? AND state='running' AND created<?",
                   (json.dumps({'error':'Worker expired; inspect the destination before retrying.'}),job,time.time()-600))
        row=db.execute('SELECT state,result FROM jobs WHERE id=?',(job,)).fetchone()
    if row is None:
        raise ValueError('Unknown job_id')
    result=json.loads(row['result']) if row['result'] else {}
    return {**result,'job_id':job,'status':row['state']}


async def wait(job, seconds):
    global LATEST
    end=time.monotonic()+seconds
    while True:
        result=await asyncio.to_thread(status,job)
        if result['status']!='running' or time.monotonic()>=end:
            if result.get('output'):
                LATEST=result['output']
            for item in result.get('results',[]):
                for match in item.get('matches',[]) if isinstance(item,dict) else []:
                    if isinstance(match,dict) and isinstance(match.get('cid'),int) and match.get('smiles') and match.get('source','').startswith('https://pubchem.ncbi.nlm.nih.gov/compound/'):
                        COMPOUNDS[match['cid']]=match
                        if len(COMPOUNDS)>128: del COMPOUNDS[next(iter(COMPOUNDS))]
            return result
        await asyncio.sleep(.035)


def inspect_file(source, detail):
    from collections import Counter
    path=Path(source)
    xml=ET.parse(path).getroot()
    sys.path.insert(0,str(Path(CLI).parent))
    from page_export import document_info
    info=document_info(xml)
    info.update(source=str(path.resolve()),counts=dict(Counter(n.tag for n in xml.iter() if n.tag in
                ('n','b','t','graphic','fragment','arrow','curve','bracketedgroup'))))
    if detail=='full':
        info.update(invoke(['--inspect','--source',str(path)]))
    return info


async def serve():
    from mcp import types
    from mcp.server.lowlevel import Server
    from mcp.server.stdio import stdio_server
    server=Server('MoleculeStudio')
    schemas={item['function']['name']:item['function'] for item in invoke(['--schemas'])}
    string={'type':'string'}
    controls={'source':dict(string,description='Absolute source CDXML path'),
              'output':dict(string,description='Absolute edited CDXML destination'),
              'overwrite':{'type':'boolean','description':'Allow atomic replacement'},
              'request_id':dict(string,description='Reuse this ID for an idempotent retry')}
    def tool(name,description,props,required=()):
        return types.Tool(name=name,description=description,inputSchema={
            'type':'object','properties':props,'required':list(required),'additionalProperties':False})
    trace_tool=tool('trace_image','Trace local illustration into editable colored or monochrome vector paths. Use the returned CDXML as source for further drawing. gap closes small dark outline gaps in working pixels.',{
        'image':dict(string,description='Absolute local PNG, JPEG, BMP or WebP path'),
        'output':dict(string,description='New absolute CDXML path, never overwritten'),
        'mode':{'type':'string','enum':['color','mono']},
        'detail':{'type':'string','enum':['low','normal','high']},
        'gap':{'type':'integer','minimum':0,'maximum':3}},['image','output'])
    import brush_tools
    entries=brush_tools.entries(tool)+[trace_tool,
        tool('draw','Run ordered {tool,args} calls. File coordinates are CDXML points from top left. '
             'new:N and created refer to objects staged in this execution segment. Inspect the saved file for durable refs. '
             'Long requests return job_id; poll job_status.',{'calls':{'type':'array','minItems':1,'maxItems':120,
             'items':{'type':'object','properties':{'tool':string,'args':{'type':'object'}},'required':['tool','args']}},'attachments':{'type':'array','items':string,'description':'Absolute local image or PDF paths, numbered from 1 in this order.'},**controls},['calls']),
        tool('catalog','Search registered drawing operations. Use scope=batch for draw.calls and scope=direct for MCP entries.',
             {'keyword':string,'scope':{'type':'string','enum':['all','batch','direct']}}),
        tool('inspect_file','Read CDXML page and content bounds in points and object counts. Use detail=full for individual references.',
             {'source':string,'detail':{'enum':['summary','full'],'type':'string'}},['source']),
        tool('job_status','Read the result of a long draw, including across MCP restarts.',
             {'job_id':string,'wait_seconds':{'type':'integer','minimum':0,'maximum':10}},['job_id'])]
    for name in sorted(DB_STANDALONE):
        if name in schemas:
            f=schemas[name]
            params=f['parameters']
            entries.append(tool(name,f['description'],dict(params.get('properties',{})),params.get('required',())))
    for name in sorted(DIRECT):
        if name not in schemas:
            continue
        f=schemas[name]
        params=f['parameters']
        props=dict(params.get('properties',{}))
        # The export destination is path; output always refers to edited CDXML.
        for key in ('source','request_id') if name in ('render_preview','export_document','inspect_document','lookup_compound','list_native_tools') else controls:
            props.setdefault(key,controls[key])
        entries.append(tool(name,f['description'],props,params.get('required',())))
    @server.list_tools()
    async def list_tools():
        return entries
    @server.call_tool()
    async def call_tool(name,arguments):
        args=dict(arguments or {})
        if name in ('paint_brush','brush_presets','save_brush_preset'):
            value=await asyncio.to_thread(brush_tools.call,name,args,Path(CLI).resolve().parents[3])
        elif name in DB_STANDALONE:
            script=Path(CLI).resolve().parents[3]/'ai_database.py'
            run=await asyncio.to_thread(subprocess.run,[PYTHON,'-X','utf8',str(script),'--mcp',name],
                input=json.dumps(args,ensure_ascii=False).encode('utf-8'),capture_output=True,timeout=90)
            if run.returncode:raise ValueError(run.stderr.decode('utf8','replace').strip()[-1200:] or f'{name} failed')
            value=json.loads(run.stdout.decode('utf-8'))
        elif name=='trace_image':
            script=Path(CLI).resolve().parents[3]/'trace_image.py'
            run=await asyncio.to_thread(subprocess.run,[PYTHON,'-X','utf8',str(script),'--mcp'],
                input=json.dumps(args).encode(),capture_output=True,timeout=90)
            if run.returncode:raise ValueError(run.stderr.decode('utf8','replace').strip()[-1200:])
            value=json.loads(run.stdout)
        elif name=='catalog':
            key=args.get('keyword','').casefold()
            scope=args.get('scope','all')
            direct={entry.name:{'name':entry.name,'description':entry.description,'parameters':entry.inputSchema}
                    for entry in entries}
            if scope=='direct':
                available=direct
            elif scope=='batch':
                available=schemas
            else:
                available={**direct,**schemas}
            matches=[dict(f, batch=n in schemas, direct=n in direct) for n,f in available.items()
                     if key in n.casefold() or key in f['description'].casefold()]
            value={'scope':scope,'count':len(matches),'tools':matches if key else [f['name'] for f in matches]}
            if not matches: value['message']='No matching drawing tools'
        elif name=='inspect_file':
            value=await asyncio.to_thread(inspect_file,args['source'],args.get('detail','summary'))
        elif name=='job_status':
            value=await wait(args['job_id'],args.get('wait_seconds',0))
        else:
            request=args.pop('request_id','')
            payload={k:args.pop(k) for k in ('source','output') if k in args}
            if name not in ('render_preview','export_document') and 'overwrite' in args:
                payload['overwrite']=args.pop('overwrite')
            if name=='draw' and 'attachments' in args:
                paths=[Path(p) for p in args.pop('attachments')]
                if any(not p.is_absolute() or not p.is_file() for p in paths):
                    raise ValueError('Each attachment must be an existing absolute file path')
                payload['attachments']=[str(p.resolve()) for p in paths]
            calls=args['calls'] if name=='draw' else [{'tool':name,'args':args}]
            if name=='draw':
                for call in calls:
                    op=call['tool']
                    if op not in schemas:
                        raise ValueError(f'{op} is unavailable in draw.calls; use catalog(scope="batch")')
            if not payload.get('source') and LATEST and calls[0]['tool'] in ('render_preview','export_document','inspect_document'):
                payload['source']=LATEST
            for k in ('source','output'):
                if payload.get(k):
                    path=Path(payload[k])
                    if not path.is_absolute(): raise ValueError('Use absolute '+k+' path')
                    payload[k]=str(path.resolve())
            payload['calls']=calls
            payload['known_compounds']=list(COMPOUNDS.values())
            job=await asyncio.to_thread(reserve,payload,request)
            value=await wait(job,6)
        text=types.TextContent(type='text',text=json.dumps(value,ensure_ascii=False))
        return types.CallToolResult(content=[text],isError=value.get('status')=='failed')
    async with stdio_server() as (read,write):
        await server.run(read,write,server.create_initialization_options())


if __name__=='__main__':
    if sys.argv[3:4]==['--worker']:
        if sys.argv[5:6] == ['--data-dir']:
            os.environ['MOLECULE_STUDIO_DATA_DIR'] = sys.argv[6]
        worker(sys.argv[4])
    else:
        asyncio.run(serve())

