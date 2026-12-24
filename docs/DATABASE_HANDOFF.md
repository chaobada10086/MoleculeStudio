# MoleculeStudio 数据库网页化、离线中文命名 & 综合修复交接文档

> 更新日期：2026-12-19  
> 仓库：`C:\Users\ChaobaDa\Documents\GitHub\MoleculeStudio`  
> 当前分支：**`main`**（最新提交 `fd31773`，本轮有 6 个已修改未提交文件：`studio/studio.cpp`、`studio/database_workspace.hpp`、`studio/DatabaseWorkspace.cs`、`studio/database_service.py`、`studio/database_web.html`、`studio/tools/test_database_service.py`）

---

## 1. 本地开发环境与快捷命令

| 项目 | 路径 / 命令 |
| :--- | :--- |
| **Git（GitHub Desktop 内置）** | `C:\Users\ChaobaDa\AppData\Local\GitHubDesktop\app-4.0.1\resources\app\git\cmd\git.exe` |
| **MinGW-w64 编译器** | `C:\tools\mingw64\bin\g++.exe` |
| **Python 运行时（含 RDKit/SQLite/Pillow/NISPO）** | `out\Studio-1.1.13.0\chemistry_python\python.exe` |
| **离线 CAS 库（114.8 万条）** | `out\Studio\chemistry_runtime\cas_lookup.sqlite3`（240 MB，表 `lookup(cas, inchikey, inchi)`） |
| **最新编译输出目录** | `out\Studio\`（桌面快捷方式指向 `out\Studio\MoleculeStudio.exe`） |
| **节日主题图标包（12 套）** | `C:\Users\ChaobaDa\Desktop\MoleculeStudio_节日图标\`（根目录多分辨率 `.ico`，`PNG高清原图\` 为 512×512 透明 `.png`） |

### 常用构建、部署与测试命令

```powershell
# 1. 仅更新网页数据库前端 + Python 后端 + 启动器（约 1 秒，不需重编主程序）
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /optimize+ `
  /reference:System.Drawing.dll,System.Windows.Forms.dll,System.Web.Extensions.dll `
  /out:out\Studio\DatabaseWorkspace.exe studio\DatabaseWorkspace.cs
Copy-Item studio\database_service.py,studio\database_web.html,studio\iupac_zh.py,studio\chemistry_open.py,studio\chemistry_3d.py out\Studio\ -Force

# 2. 完整编译 MoleculeStudio.exe（DX11）+ DatabaseWorkspace.exe（改 C++ 时用，约 5~6 分钟）
#    若旧进程运行中占锁，可先 Move-Item out\Studio\MoleculeStudio.exe out\Studio\MoleculeStudio.old.exe
& 'out\Studio-1.1.13.0\chemistry_python\python.exe' studio\build.py --dx11 --compiler C:/tools/mingw64/bin/g++.exe --exe MoleculeStudio.exe

# 3. 运行数据库后端全量自动化测试
& 'out\Studio-1.1.13.0\chemistry_python\python.exe' studio\tools\test_database_service.py

# 4. 手动启动 / 后台静默启动网页数据库服务（默认监听 0.0.0.0:18680）
& 'out\Studio\DatabaseWorkspace.exe' --daemon-only
# 本机访问：http://127.0.0.1:18680   手机/局域网访问：http://<本机局域网IP>:18680
```

---

## 2. 本阶段核心架构与改动清单

### 2.1 数据库网页化架构（本地 + 手机/局域网免安装访问）

架构已由旧 WinForms 全面升级为 **Web App 模式**：
`MoleculeStudio.exe (C++ DX11)` ⇄ `DatabaseWorkspace.exe (轻量化启动器)` ⇄ `database_service.py --web-app (HTTP 0.0.0.0:18680 + SQLite WAL + RDKit SVG)` ⇄ `database_web.html (离线单页响应式 UI)`。

| 文件 | 状态 | 职责与核心功能 |
| :--- | :--- | :--- |
| `studio/database_web.html` | 新增 | **零外部 CDN 离线响应式网页前端**：浅色/深色主题切换、记住上次访问的库与视图、手机端紧凑单行顶栏与折叠筛选（75% 屏高留给列表）、大图瓦片卡片视图（含 48 条分页懒加载）、反应详情右侧加宽预览（`420~540px`，支持点击放大高清 SVG）、离线二维码局域网/手机访问弹窗、**100% 匹配绿色置顶高亮**（表格+卡片）、**快速入库大按钮向导**（支持 CAS 专用数字键盘 + 电脑物理键盘/粘贴 + 校验位验证、多级位置树实时拼接、规格数字+单位大按钮、连续录入）、左侧栏**可展开多级存放位置树**、**`⚙️ 数据库设置`**（入库字段开关、列表/多级树预设管理、库存显示列与 `↑/↓` 顺序自定义、设备独立记录人身份、Windows 开机自启开关）。 |
| `studio/database_service.py` | 新增 | **核心数据库与 Web 服务后端**：SQLite WAL、U9 96-bit EPC、Excel/CSV/SDF 导入导出、Bruker/mnova/JCAMP 核磁解析与核磁库归档、试剂↔反应双向关联、`render_smiles_svg`（RDKit 透明底矢量渲染 + 深色适配 + LRU 缓存）、`--web-app` HTTP 服务（`/api/rpc`、`/api/render.svg`、`/api/desktop/intent`、`/api/desktop/insert_canvas`、`/api/desktop/reveal_path`、`/api/upload_attachment`、`/api/import_upload`、`/api/export/*.xlsx`、`/api/attachment/file`）、`search_reagents` **100% 匹配置顶排序**（InChIKey/规范 SMILES 及精确文本/CAS/瓶号）、**100% 本地离线 CAS 命名**（入库仅填 CAS 自动写入中英文名）、`ui_settings` 持久化、Windows 注册表开机自启（`HKCU\...\Run\MoleculeStudioDatabaseWeb`）。 |
| `studio/DatabaseWorkspace.cs` | 新增 | **轻量化启动器**：点击 MoleculeStudio 顶栏按钮时检测/后台静默拉起 `database_service.py --web-app`，通过 `/api/desktop/intent` 传入操作意图与画布 CDXML 后直接打开系统默认浏览器；支持 `--daemon-only` 供 Windows 开机静默自启。 |
| `studio/database_workspace.hpp` | 新增 | C++ 侧启动 `DatabaseWorkspace.exe` 与轮询画布 CDXML 插入桥接文件。 |
| `studio/tools/test_database_service.py` | 新增 | 数据库后端端到端单元测试。 |

### 2.2 100% 本地离线中英文命名 & 右键菜单拆分

| 文件 | 状态 | 改动说明 |
| :--- | :--- | :--- |
| `studio/iupac_zh.py` | 新增 | **纯本地英文 IUPAC → 中文化学名引擎**（零联网）：内置高频试剂/溶剂/盐词典（按 CAS 与英文名 0.01 ms 命中）+ 无机盐/酯/酰卤语序翻转规则 + 最长匹配 IUPAC 词素翻译（均速 `0.013 ms/条`）。 |
| `studio/chemistry_open.py` | 修改 | 新增 `out_mime == 'chemical/x-name-zh'` 分支，调用 `iupac_zh.iupac_en_to_zh` 本地输出中文命名。 |
| `studio/canvas_context.hpp` | 修改 | 新增命令 ID `contextmenu::structureToNameZh = 208`。 |
| `studio/canvas_context_popup.hpp` | 修改 | 当界面语言为中文（`studio_i18n::current() == 0 || 1`）时，右键菜单「结构转命名」右侧拆分为 **`英文`** / **`中文`** 两个独立悬停高亮按钮；非中文语言保持原样不显示中文按钮。 |
| `studio/chemistry_actions.hpp` / `studio/studio.cpp` | 修改 | 接通 `structureToNameZh` 命令分发与画布标注。 |

### 2.3 顶栏数据库选项卡、3D 整理、任务栏标题 & 快捷方式修复

| 文件 | 状态 | 改动说明 |
| :--- | :--- | :--- |
| `studio/ribbon_tabs.hpp` / `studio/studio.cpp` | 修改 | 「数据库」选项卡 7 个按钮改为 **`88×70` 大号横向卡片**，并重绘 7 套专属 `28×28` 矢量图标（`dbReagents` / `dbCaptureReagent` / `dbSearchReagent` / `dbReactions` / `dbCaptureReaction` / `dbSearchReaction` / `dbShare`）。 |
| `studio/chemistry_3d.py` | 修改 | 修复大稠环（如 `1NTM(1).cdxml` 60 原子 74 键）3D 整理失败：过滤 RDKit 超时返回的无效构象 ID `-1`（消除 `Bad Conformer Id`），ETKDG 失败时自动回退为「2D 坐标 + 确定性微小 z 扰动 → MMFF/UFF 力场弛豫」。 |
| `studio/tabs_host.hpp` / `studio/studio.cpp` | 修改 | 窗口与多标签宿主标题改为 **`<文件名>  ·  Molecule Studio`**，任务栏直接优先显示文档名。 |
| `studio/store_shortcut.hpp` | 修改 | 初次安装自动在桌面创建直指 `.exe` 的 `MoleculeStudio.lnk`；修复开始菜单拖出的空路径 IDList 快捷方式和旧 `explorer.exe shell:AppsFolder\...` 快捷方式导致拖文件显示 `🚫` 的问题；每次更新自动刷新图标并通知 Explorer。 |
| `installer/OnlineInstaller.cs` / `OfflineInstall.cs` / `ShellRegistration.cs` | 修改 | 移除更新时提前 `return` 的逻辑，确保每次安装/更新都刷新桌面快捷方式目标、图标与 `SHChangeNotify` 缓存。 |
| `studio/build.py` | 修改 | 自动编译 `DatabaseWorkspace.exe` 并拷贝 `database_service.py`、`database_web.html`、`iupac_zh.py`。 |
| `studio/settings_window.hpp` / `settings_visuals.hpp` / `ui_theme.hpp` / `interop.hpp` | 修改 | 设置窗口性能与视觉重构（懒加载、无残影、去 `WS_EX_COMPOSITED`）及 CDXML 粘贴补全 `<arrow>` 解析。 |

---

## 3. 核心设计约定（后续维护必读）

1. **网页服务与局域网权限**
   - 配置文件位于 `%APPDATA%\MoleculeStudio\databases.json`（含 `default_storage_dir`、`nmr_library_dir`、`libraries`、`web_access`、`ui_settings`）。
   - 本机 `127.0.0.1` 始终拥有完整权限与画布联动能力；局域网/手机端受 `web_access`（开关、只读、密码）控制，且可在每台设备浏览器里独立设置当前「记录人」姓名（存 `localStorage`）。
   - `z-index` 层级约束：`.sidebar` (`25`)、`.detail` (`26`) 必须高于 `.mobile-scrim` (`23`)，防止手机端详情抽屉被遮罩盖住发灰。
2. **离线命名链路**
   - 数据库 CAS 查询严格保持 **100% 本地离线**：本库历史 → `iupac_zh.EXACT_CAS` → 离线 `cas_lookup.sqlite3` + RDKit + `local_reference_name` / `nispo` → `iupac_zh.iupac_en_to_zh`。
3. **设置窗口约定**
   - 严禁重新对 `MoleculeStudioSettings` 添加 `WS_EX_COMPOSITED`。
4. **桌面端无 UHF 按钮**
   - 桌面/网页端展示 U9 96-bit EPC 编号，不放“UHF 盘点”按钮（后端 `uhf_audit` API 保留给手持机端）。

---

## 4. 当前验证状态与后续待办

- **已验证通过**：
  - `out\Studio\MoleculeStudio.exe`、`out\Studio\DatabaseWorkspace.exe` 及全部 Python/HTML 资源已编译并部署到最新版本。
  - `test_database_service.py` 全量通过；Web App 端到端接口、精确匹配置顶排序、离线 CAS 中英文命名（常用试剂 `<1 ms`，未知分子热查询 `~7 ms`）、`1NTM(1).cdxml` 3D 整理（`6.6s OK`）均实测通过。
  - Git：`数据库` 分支已通过 `28ad681` 合并入 `main`。
- **本轮新增验证通过（2026-12-19 午间）**：
  - `0501` 试剂库（1,943 条，47 品牌 / 63 规格）：OPSIN 离线补全缺结构 **74 条**（131 → 57，剩余为混合物/聚合物/缩写等）；组合筛选与日期归一化倒序排序实测通过（首条 `2026-12-13` 硫代水杨酸甲酯）。
  - `0601` 个人反应库（11 条）：`MoleculeStudio.exe --render-cdxml` 已回填 **11 / 11** 原图预览 PNG（`15~23 KB`，单条约 `156~170 ms`），`/api/reaction_preview.png` 返回 `HTTP 200 image/png`。
  - 局域网成员准入（4 位数字密码 / 主机点击同意）、主机查看密码、移除后刷新不再自动复现、无 `mid` 图片请求拦截（`401`）与重复记录清理均已实测通过；`databases.json` 当前含 3 个活跃库、1 个回收站库、2 个已批准成员、已设置 4 位加入密码。
  - `test_database_service.py` 新增品牌/规格/纯度筛选、日期排序、成员默认权限、4 位密码校验、待审批→同意、整库软删除口令与 30 天恢复用例，全部通过。
- **发布前待办**：
  1. 本轮改动已部署到 `out\Studio\`，但尚未 `git commit` / `git push`；按需提交并推送到远端。
  2. 重启一次桌面端主程序 `MoleculeStudio.exe`（编译时占锁的旧文件已重命名为 `out\Studio\MoleculeStudio.old.101622.exe`，后续可按需清理）。
  3. 发布新版安装包时，重新编译 `installer\OnlineInstaller.cs` / `OfflineInstall.cs` 以打包最新的快捷方式刷新逻辑。
  4. 后续节日版本更新时，直接从 `C:\Users\ChaobaDa\Desktop\MoleculeStudio_节日图标\` 挑选对应节日的 `.ico` 替换 `studio\assets\app-icons\`。
  5. 若 `0501` 试剂库剩余 57 条缺结构试剂中有常用分子（如 `3DPAFIPN` 等缩写或金属二聚体），可按需手工补充 SMILES。

---

## 5. 本轮增量改动明细（2026-12-19 09:00 ~ 13:05）

| 模块 | 文件 | 核心改动 |
| :--- | :--- | :--- |
| **数据库设置预览与拖拽排序** | `studio/database_web.html` | 「数据库设置」弹窗加宽为双栏布局：左侧勾选入库字段，右侧新增 **`👁️ 步骤顺序预览`**，支持 **拖拽 `⋮⋮` 与 `↑/↓` 排序**；手机端预览栏自动置顶（`order: -1`）；「库存显示设置」同步支持拖拽排序与表头预览条。修复 `openReagentWizard` / `openReagentFormModal` 忽略 `intake_fields` 顺序的问题。 |
| **试剂筛选与入库时间倒序** | `studio/database_service.py` / `studio/database_web.html` | 后端 `search_reagents` 新增 `brand`、`spec`、`purity`、`supplier`、`category` 筛选参数及全库去重候选列表、真实命中总数 `matched_total`；新增 `_normalize_sort_date` + `_sort_records`，**默认按入库时间倒序**（空日期沉底，同日按 `id DESC`，先排序再 `limit` 截断）；保留 100% 匹配置顶。前端支持多字段下拉筛选、可移除条件标签、表头点击切换升/倒序及 `显示 X / 共 Y 项` 计数。 |
| **三栏折叠** | `studio/database_web.html` | 左侧栏（向左 `‹`）、右侧详情栏（向右 `›`）、顶部搜索与筛选栏（向上 `⌃`）均新增边缘折叠把手与平滑动画，状态持久化至 `localStorage`（`msdb_fold_left/right/top`）；移除换行后悬空的竖线分隔符；收起顶部栏时显示已筛选数量，`Ctrl+K` 自动展开并聚焦；桌面宽屏生效，不干扰移动端抽屉。 |
| **离线 OPSIN 结构补全** | `studio/database_service.py` | 新增 `find_opsin_runtime()`、`opsin_names_to_smiles()` 调用本地 `chemistry_runtime\opsin.jar`（100% 离线，RDKit 校验，修正 `iodine` → `II`）；接入 `enrich_molecule`、`upsert_reagent`、`import_reagents_file` 与 `lookup_cas_names_and_structure`。已回填 `0501` 库 74 条缺结构记录（含 3 条硫代水杨酸甲酯 `4892-02-8`）。 |
| **反应式 OLE 式编辑 & 画布原图预览** | `studio/studio.cpp` / `studio/database_workspace.hpp` / `studio/DatabaseWorkspace.cs` / `studio/database_service.py` / `studio/database_web.html` | `MoleculeStudio.exe` 新增 `--render-cdxml <in> <out.png>`（240 DPI 透明底离屏渲染）和 `--db-edit-reaction <in> <out.cdxml> <out.png> [title]`（**关闭画布无弹窗直接回传**，`Ctrl+S` 直接暂存）；`@db:captureReaction` 录入时同步导出原图 PNG 经 `--preview-png` 直传网页端。反应表新增 `preview_png` BLOB 与 `preview_rev` 列及 `GET /api/reaction_preview.png`；本机新增 `POST /api/desktop/edit_reaction` 与状态轮询接口。网页端卡片/详情/放大/编辑弹窗均优先展示画布原图（白底适配深浅主题），并在编辑弹窗与详情栏新增 **`✎ 编辑反应式`** 按钮。 |
| **首次欢迎页、成员权限 & 30 天回收站** | `studio/database_service.py` / `studio/database_web.html` | 无数据库时展示全屏双大按钮引导页（**新建本地数据库**必填 4 位数字密码 / **加入其他数据库**粘贴分享链接，后端 `probe_share_url` 自动探测）。左侧「数据库管理」含 5 页签：**数据库管理 / 成员与权限 / 回收站 / 核磁文件 / 其他附件**。`set_attachments_dir` 与 `_resolve_attachment_base_root()` 分流核磁文件（不再写 `Bruker / .mnova`，补全 `.jdf/.fid/.nmrium/.jcamp` 识别）与其他附件。整库删除需手动输入对应界面语言确认词（`确认删除` / `確認刪除` / `Confirm Delete`），移入 30 天回收站（仅改注册表，**不删磁盘文件、无彻底删除/清空按钮**）。 |
| **4 位密码准入、主机查密 & 防重复/防复现** | `studio/database_service.py` / `studio/database_web.html` | 修复 `run_web_app` 中 `cfg_path` 为 `None` 导致成员未落盘的 bug，并在 `save_registry` 中启用原子写入（`.tmp` + `os.replace`）。取消静默自动创建 `ip_*` 幽灵成员，`<img>` 统一附带 `&mid=<member_id>`。初次连接或被移除后刷新均须输入 **4 位数字密码** 或点击「申请同意」等待主机审批（默认 **`can_edit: false, can_export: true`**）；主机可在「成员与权限」和「局域网共享」中**查看/隐藏/复制/修改 4 位密码**（仅本机 `_OWNER_ONLY_OPS` 可读）。外部设备保存「记录人身份」后立即同步主机。 |
| **移动端全屏与快速入库向导优化** | `studio/database_web.html` / `studio/database_service.py` | 试剂库主按钮放大并改名为 **`＋ 增加库存`**（无权限显示 `🔒 只读`）。向导中 CAS 已自动生成的中英文名/SMILES 标记绿色 `✓` 并自动跳过。`@media (max-width:640px)` 下弹窗与欢迎页改为真全屏（`100dvh`）。修复 `#wizCasPrev` 遮挡问题（全组件 `flex-shrink: 0`，将 `#wizCasPrev` 移至键盘 `.numpad` 下方），固定 `.wiz-display` 单行高度（空状态提示缩小至 `13.5px`），键盘完全不跳动；SVG 输出统一 `width='100%' height='100%' preserveAspectRatio='xMidYMid meet'` 并对大分子降键宽，确保完整缩小显示不裁剪。 |

### 新增核心约定补充
1. **成员与准入**：`web_access.members` 按浏览器 `localStorage.msdb_member_id`（`m_*`）唯一标识，禁止回退创建 `ip_*` 记录；`join_pin` 严禁通过 `/api/client_info` 下发给非本机设备。
2. **整库删除**：前端与后端严禁添加「彻底删除数据库」或「清空回收站」按钮，磁盘 `.msdb` 文件始终由用户本机手动处理。
3. **无头渲染与编辑**：`--render-cdxml` 与 `--db-edit-reaction` 仅限本机 `127.0.0.1` 调用（`self._is_local()`）；`preview_png` 始终通过 `/api/reaction_preview.png` 流式返回，禁止塞进 `search_reactions` 列表 JSON。
4. **向导稳定性**：CAS 步骤中 `.wiz-display` 保持单行固定高度，`#wizCasPrev` 保持在 `.numpad` 下方且带 `flex-shrink: 0; overflow: hidden;`，避免输入和查词时键盘抖动或遮挡。
