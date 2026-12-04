"""Keep shipped AI schemas and tool tables synchronized with registered tools."""
from pathlib import Path
import sys,json,re
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(root))
import ai_assistant as ai
from ai_plugins import draw_plugin as plugin
base_count=len(ai.drawing_tool_catalog(True))
plugin.install_plugin(vars(ai))
functions=[t['function'] for t in ai.drawing_tool_catalog(True)]
plugin_count=len(functions)-base_count
sys.path.insert(0,str(root.parent/'skills/moleculestudio-draw/scripts'))
from draw import document_catalog
revision='2026-12-04'
version_match=re.search(r'^PRODUCTVERSION\s+([\d,]+)',(root/'app.rc').read_text(encoding='utf-8'),re.M)
app_version=version_match.group(1).replace(',','.')
names={f['name'] for f in functions}
file_tools=[t['function'] for t in document_catalog(ai) if t['function']['name'] not in names]
functions.extend(file_tools)
(root/'AI_TOOL_REFERENCE.json').write_text(json.dumps(dict(application='MoleculeStudio',revision=revision,application_version=app_version,plugin_version=plugin.PLUGIN_VERSION,count=len(functions),functions=functions),ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
skill_reference=root.parent/'skills/moleculestudio-draw/references/AI_TOOL_REFERENCE.json'
skill_reference.write_bytes((root/'AI_TOOL_REFERENCE.json').read_bytes())
path=root/'AI_TOOL_API.md'
if path.exists():
 text=path.read_text(encoding='utf-8');start=text.index('| 函数 | 用途 |',text.index('## 实际工具目录'));end=text.index('## 数据与接口',start)
 rows='\n'.join('| `'+f['name']+'` | '+f['description'].replace('|',' / ')+' |' for f in functions)
 text=text[:start]+'| 函数 | 用途 |\n|---|---|\n'+rows+'\n\n'+text[end:]
 text=re.sub(r'适配 MoleculeStudio [^，]+，绘图增强插件 [^，]+，更新于 [\d-]+。',f'适配 MoleculeStudio {app_version}，绘图增强插件 {plugin.PLUGIN_VERSION}，更新于 {revision}。',text)
 text=re.sub(r'基础工具 \d+ 个，插件工具 \d+ 个，(?:文件工具 \d+ 个，)?合计 \d+ 个',f'基础工具 {base_count} 个，插件工具 {plugin_count} 个，文件工具 {len(file_tools)} 个，合计 {len(functions)} 个',text)
 path.write_text(text,encoding='utf-8')
