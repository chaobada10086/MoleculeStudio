# MoleculeStudio 数据库模块 & 设置界面重构交接文档

> 更新日期：2026-12-18  
> 仓库：`C:\Users\ChaobaDa\Documents\GitHub\MoleculeStudio`  
> 当前分支：**`数据库`**（从干净的 `main` 切出，所有改动尚未 commit）

---

## 1. 本地开发环境与快捷命令

| 项目 | 路径 / 命令 |
| :--- | :--- |
| **Git（GitHub Desktop 内置）** | `C:\Users\ChaobaDa\AppData\Local\GitHubDesktop\app-3.6.11\resources\app\git\cmd\git.exe` |
| **MinGW-w64 编译器** | `C:\tools\mingw64\bin\g++.exe` |
| **Python 运行时（含 RDKit/SQLite）** | `out\Studio-1.1.13.0\chemistry_python\python.exe` |
| **离线 CAS 库（114.8 万条）** | `out\Studio\chemistry_runtime\cas_lookup.sqlite3`（240 MB，表 `lookup(cas, inchi)`） |
| **最新编译输出目录** | `out\Studio\`（桌面快捷方式 `C:\Users\ChaobaDa\Desktop\MoleculeStudio.lnk` 已指向 `out\Studio\MoleculeStudio.exe`） |

### 常用构建与测试命令

```powershell
# 1. 仅更新数据库前端 UI + Python 后端（约 1 秒，不需重编主程序）
Stop-Process -Name DatabaseWorkspace -ErrorAction SilentlyContinue
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /optimize+ `
  /reference:System.Drawing.dll,System.Windows.Forms.dll,System.Web.Extensions.dll `
  /out:out\Studio\DatabaseWorkspace.exe studio\DatabaseWorkspace.cs
Copy-Item studio\database_service.py out\Studio\database_service.py -Force

# 2. 完整编译 MoleculeStudio.exe（DX11）+ DatabaseWorkspace.exe（改 C++ 时用，约 5 分钟）
& 'out\Studio-1.1.13.0\chemistry_python\python.exe' studio\build.py --dx11 --compiler C:/tools/mingw64/bin/g++.exe --exe MoleculeStudio.exe

# 3. 运行数据库后端全量自动化测试
& 'out\Studio-1.1.13.0\chemistry_python\python.exe' studio\tools\test_database_service.py

# 4. 运行设置界面自动化测试（全页面渲染、切换耗时、15语言、皮肤缓存）
$env:MOLECULE_STUDIO_SETTINGS_REDESIGN_CHECK = "1"
& 'out\Studio\MoleculeStudio.exe' --settings-ai-check <临时输出目录>
```

---

## 2. 改动文件清单与职责

三层松耦合架构：`MoleculeStudio.exe (C++ DX11)` ⇄ `DatabaseWorkspace.exe (C# WinForms)` ⇄ `database_service.py (Python 常驻 worker + SQLite WAL + RDKit)`。

| 文件 | 状态 | 职责与本次关键改动 |
| :--- | :--- | :--- |
| `studio/settings_window.hpp` | 修改 | **设置窗口全面性能优化与重构**：移除 `WS_EX_COMPOSITED` 消除 DWM 合成卡顿与切页画面残留重叠；重构 `select()`/`layout()` 为批量 `DeferWindowPos`；全部 12 个分页改为 `ensurePageCreated()` 按需懒加载（初次打开减少 >70% 控件创建，推迟 50MB `.exe` 版本号和磁盘配置读取）；全页面预览烘焙进 `pagePaint` 缓存；修复最大化/最小化还原闪黑屏（`WM_ERASEBKGND` 填主题底色 + `WM_SIZE` `RDW_UPDATENOW`）。 |
| `studio/settings_visuals.hpp` | 修改 | **设置控件视觉与性能修复**：`roundedComboProc` 与 `shortcutTableProc` 双缓冲改用 `g.Clear(p.cardBg)` 并补全 `WM_NCPAINT`/`WM_PRINT` 非客户区擦除，彻底消除圆角下拉框左上 1px 深色直角边；缓存 `WM_NCCALCSIZE` 字体高度与快捷键表格解析结果；支持初始延迟 `SWP_FRAMECHANGED`。 |
| `studio/ui_theme.hpp` | 修改 | 为 `dialogPaint` 增加 1 秒 TTL 高对比度缓存 `dialogHighContrast()`，消除每次 `WM_CTLCOLOR*` 的 `SystemParametersInfoW` 系统调用开销。 |
| `studio/interop.hpp` | 修改 | **CDXML 粘贴补全箭头解析**：`studioio::pastePayload` 在 `persistence::readCdxml` 后补调 `readArrows(bytes, source->doc)`，修复从反应库或外部粘贴 CDXML 时丢失 `<arrow>` 的问题。 |
| `studio/ribbon_tabs.hpp` | 修改 | `makeDatabaseTools()` 定义顶部「数据库」选项卡（试剂库：`打开试剂库`/`试剂入库`/`画布查库存`；反应库：`打开反应库`/`反应式入库`/`画布查反应`；局域网：`共享与加入组`）。 |
| `studio/studio.cpp` | 修改 | 注册 `tabDatabase`（索引 7）、分发 `@db:*`（含 `@db:captureReagent`）、通过 `WM_TIMER (0x4DB5)` 轮询临时桥接文件实现无阻塞插入画布；插入时调用 `fitInsertedStructure(*source, s.doc)` + `normalizePasteFormat` 自动匹配当前画布默认键长、线宽与字体样式，并保留 `<arrow>` 与一步撤销。 |
| `studio/database_workspace.hpp` | 新增 | C++ 侧启动 `DatabaseWorkspace.exe` 与读写画布 CDXML 桥接文件。 |
| `studio/DatabaseWorkspace.cs` | 新增 | 独立 WinForms 数据库工作区：多库切换、首次存储目录向导、**首次绑定核磁/附件自动引导建立「核磁库」目录**；试剂库（支持画布「试剂入库」、附件/核磁绑定、双击附件打开所在目录、**查看关联反应**）；反应库（顶部与右侧醒目绿色**「一键插入画布」**、**「查底物/产物库存」**、画布结构检索摘要与角色即时筛选、附件拖拽/双击打开目录/右键菜单、核磁谱图展示、对比表导出）；局域网共享与加入组弹窗。 |
| `studio/database_service.py` | 新增 | 零外部 pip 依赖核心后端：SQLite WAL（含 `reagents`/`reagent_attachments`/`reactions`/`reaction_participants`/`reaction_attachments`）、U9 96-bit EPC 编解码、多格式 Excel/CSV/SDF 读写、离线 CAS 库双向查询（`lookup_inchi_by_cas` 及 `parse_reagent_cdxml` 按 InChI 反查 CAS）、`_extract_cdxml_fragments` 按连通分量拆分单 `<fragment>` 多分子、`rxn_smiles_to_cdxml` 自动生成含 `<arrow>` 完整反应 CDXML、多分子/整条反应式「画布查反应」、核磁谱图解析（Bruker 2层子目录 `acqus`/`.mnova` 多厂商/`JCAMP-DX` 识别 `1H/13C/19F/31P/HSQC/HMBC/COSY/NOESY/DEPT/APT`）、核磁库文件与文件夹自动归档、**试剂↔反应双向结构关联**（`reagent_linked_reactions`/`reaction_linked_reagents`）、局域网 HTTP/UDP 共享。 |
| `studio/build.py` | 修改 | 增加编译 `DatabaseWorkspace.exe` 和拷贝 `database_service.py`。 |
| `studio/tools/test_database_service.py` | 新增 | 数据库后端端到端单元测试（当前全部通过：`ALL DATABASE SERVICE TESTS PASSED!`）。 |

---

## 3. 核心设计约定（已落地）

1. **设置界面（`MoleculeStudioSettings`）**
   - 严禁重新添加 `WS_EX_COMPOSITED`（与 `WS_CLIPCHILDREN`/`SetWindowRgn`/`ListView`/`RICHEDIT50W` 冲突会导致卡顿与切页画面叠在一起）。
   - 所有分页控件按 `ensurePageCreated(page)` 懒加载；新增控件须同步加入 `group(id)`、`layout()` 及 `ensurePageCreated()`，并用 `loading = true` 保护初始化期间的 `WM_COMMAND`。
2. **多库并存、试剂库与「核磁库」归档**
   - 注册表保存在 `%APPDATA%\MoleculeStudio\databases.json`（含 `default_storage_dir`、`nmr_library_dir`、`libraries`）。
   - 首次绑定核磁或附件时弹窗引导建立「核磁库」文件夹，文件及完整 Bruker 目录自动复制到 `<核磁库>\<反应标题_ID>\` 或 `<核磁库>\试剂_<名称>_<ID>\`。
   - 附件列表**双击直接打开所在目录**（文件用 `explorer.exe /select,"..."` 高亮定位，文件夹直接打开），右键菜单提供「用默认程序打开文件」「打开核磁库根目录」「更改核磁库目录」。
   - 桌面端保留 U9 96-bit EPC 编号展示，**不放置“UHF 盘点”按钮**（后端 `uhf_audit` API 保留给后续手持机终端）。
3. **反应式解析、箭头保存与画布双向联动**
   - MoleculeStudio 导出的 CDXML 常将多个不连通分子放在同一 `<fragment>` 中，必须通过 `Chem.GetMolFrags(..., fragsMolAtomMapping=...)` 拆分连通分量后再按箭头 `Head3D`/`Tail3D` 划分三区（底物 / 箭头上下试剂与条件 / 产物）。
   - 无论画布入库还是手动录入反应，均保存包含 `<arrow>` 的完整 `raw_cdxml`；插入画布时自动按当前画布默认绘图参数（键长/线宽/字体）缩放统一。
   - 试剂库与反应库按分子 InChIKey + 规范 SMILES（及子结构回退）实时双向关联，支持从试剂一键查关联反应、从反应一键查底物/产物库存并跳转瓶号。

---

## 4. 当前验证状态与后续待办

- **已验证通过**：
  - `out\Studio\MoleculeStudio.exe`、`out\Studio\DatabaseWorkspace.exe`、`out\Studio\database_service.py` 均已编译并部署到最新版本。
  - 设置界面 4 项自动化检查（`REDESIGN_CHECK` / `NAV_TIMING` / `SETTINGS_ONLY` / `DIRECTIONAL_CHECK`）全部退出码 `0`。
  - 数据库后端单元测试 `test_database_service.py` 全部通过（`ALL DATABASE SERVICE TESTS PASSED!`），`parse_reagent_cdxml` 实测可自动反查离线 CAS 号。
- **未提交 Git**：所有改动仍在 `数据库` 分支工作区，待实测满意后执行 `git add` / `git commit`；旧进程关闭后可顺手清理 `out\Studio\*.old*` 临时文件。
- **下一阶段可选方向**：
  1. 试剂编辑窗口内直接支持添加初始附件（目前保存后在试剂主界面点「绑定核磁/照片」或拖入即可）；
  2. 本地核磁/项目目录全盘结构与谱图搜索引擎；
  3. 试剂库与 MoleculeStudio 产率计算器联动；
  4. 手持机 UHF 终端对接局域网主机 API。
