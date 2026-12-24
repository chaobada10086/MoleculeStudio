# MoleculeStudio 分步重构计划

**R00–R15 已全部完成。** 以下保留各轮实测结果与少量待人工目视项。功能需求另见 [改进清单](IMPROVEMENTS.md)。

## R00 现状盘点

- [x] 2026-12-22 本地工作区，含尚未提交的改动。studio/studio.cpp 有 5,885 行，121 行超过 300 字符，最长 5,302 字符。直接引用 206 个双引号头文件，其中 70 个路径含 check 或 test。后者不代表自动运行的测试数。
- [x] App 同时持有文档、窗口、绘图和交互状态。App::execute 分派命令，canvasProc 接画布消息，windowProc 接外壳消息，WinMain 兼管启动和检查。部分职责已拆到 workspace_refresh.hpp、canvas_pointer.hpp、ribbon_hover.hpp 等文件，但仍一起编译。
- [x] studio/build.py 缓存部分引擎对象，每次重编 studio.cpp。仅搬到头文件可改善阅读，无法单独解决编译慢。修改引擎前查 build.py 的 overrides，部分实现来自 studio/engine。
- [x] database_service.py 有 6,093 行，run_web_app 和 handle_request 分别跨 704、656 行，前者包含内嵌处理器。database_web.html 最长一行 40,032 字符。ocsr_geometry.py 虽有 10,592 行，最长函数仅 176 行。按改动风险和可测试性排序，语言表、化合物目录等大数据文件暂缓。

## 第一轮　先确保能从 Git 还原

2026-12-22 已完成。源码基线为 da06c56。见 [输入审计](BUILD_INPUT_AUDIT.md) 与 [构建和回归记录](EDITOR_BASELINE.md)。复现需另备八份通过校验的外部输入。

- [x] **R01 核对构建输入。** 对照 git status --short、git diff、git ls-files。盘点时 studio.cpp 直接引用的未跟踪文件有 studio/ 下的 workspace_refresh.hpp、pointer_frames.hpp、ribbon_paint.hpp、canvas_pointer.hpp、ribbon_hover.hpp、interaction_benchmark.hpp。核对间接依赖及调用点。build.py 另引用未跟踪的 tools/check_interaction.py、ocsr_native.cpp、ocsr_native.py 和 assets/cas_zh_public.sqlite。输出逐项清单，标明应提交、可再生成、本机专用或待确认。此步不改源码。
- [x] **R02 补齐基线提交。** 按功能将引用、实现、构建和测试放到同一可构建提交。用 git add -p 选择相关片段，新文件逐个指定。先确认公开数据来源和生成方式，排除本地 cas_zh_dict.sqlite、个人配置、识别记录和密钥。不可分发的依赖写明生成或安装步骤。不要整仓暂存或覆盖已有改动。
- [x] **R03 干净构建。** 用 git worktree add --detach <新目录> HEAD，在新目录运行下方构建命令。禁止复制旧 out 来通过此项。分别记录编译、启动、运行时组件缺口、首次和无改动再构建耗时。补齐缺口后记录基准提交号。
- [x] **R04 固定回归样例。** 临时文档新建两个标签、关闭第一个、画环、拖动、缩放、撤销重做、保存与重开。记录对象数、键数、坐标和标题。自动与手工结果分列，原有失败在改前复现并记录。

## 第二轮　拿滚动条做第一次小拆分

2026-12-24 已完成 R05–R08 代码整理与自动化验证（测试输出目录 `out/refactor-check`，未覆盖浅色/深色及 100%/150% 缩放的实窗目视检查）。实测：全量构建含基础交互检查 442.45 秒；无改动增量重建 27.51 秒（R03 基线为 387.96 秒，`studio.o` 与 `canvas_scroll.o` 均命中缓存）；仅改 `canvas_scroll.cpp` 或删除 `canvas_scroll.o` 仅重编 `canvas_scroll.o`（约 17.55–19.72 秒）；`check_canvas_scroll_geometry.cpp`、`resolve_dump.py --self-test`、`check_interaction.py --extended` 与 `check_editor_baseline.py` 全部通过。

- [x] **R05 先补测试。** 固定 ui_theme.hpp 中 canvasScrollProc 的长度、位置、偏移与取整样例。覆盖无滚动范围、短轨道、首尾、点击轨道、拖出边界（`studio/tools/check_canvas_scroll_geometry.cpp`）。未覆盖项：浅色、深色、100% 和 150% 缩放及悬停的实窗目视检查。
- [x] **R06 仅提取几何计算。** 新建 `studio/canvas_scroll_geometry.hpp`，纯函数不依赖 HWND、GDI+、App。沿用原公式，消息捕获、绘制和通知留在原处。逐项对比 R05，横纵方向相同输入结果一致。
- [x] **R07 独立编译。** 将控件实现移到 `studio/canvas_scroll.cpp`，`studio/canvas_scroll.hpp` 只暴露安装函数和消息常量。从 `ui_theme.hpp` 移除滚动条实现，`studio.cpp` 改为包含 `canvas_scroll.hpp`。`build.py` 加入编译链接并更新 `manifest.json` 源文件追踪。
- [x] **R08 增量编译。** 已支持 `studio.o` 和 `canvas_scroll.o`，通过 `-MMD -MF` 追踪传递头文件（`studio.cpp` 458 项、`canvas_scroll.cpp` 15 项），缓存键含编译器路径、版本、宏与编译参数（`studio_build_state.json`）。已验证无改动、仅改滚动条实现、删除目标文件及公共头/编译参数追踪。

## 第三轮　逐项拆编辑器

2026-12-24 已完成 R09–R12 代码拆分与自动化验证。实测：`check_tab_title.cpp`、`check_view_and_wheel.cpp`、`check_formula.py`（独立 `check_formula.exe` 与 `MoleculeStudio.exe --formula-check` 退出码及输出 `C2H6O 46.069 PASS` 完全一致）、`check_interaction.py --extended` 与 `check_editor_baseline.py` 全部通过。增量构建仅重编 `studio.o`（`canvas_scroll.o` 命中缓存）。

- [x] **R09 标签标题。** 提取纯函数规则到 `studio/tab_title.hpp`，在 `tabs_host.hpp` 统一未命名、已保存、恢复草稿和核磁快照的标题/标签/提示/窗口标题规则。编号仅用于显示。已补 `studio/tools/check_tab_title.cpp` 覆盖跨窗口编号、另存为、同名不同路径、草稿恢复与核磁快照。
- [x] **R10 命令分派。** 从 `App::execute` 迁出视图命令组（`fit`、`actual`、`zoom`、`fixedLength`、`fixedAngles`）到 `studio/view_commands.hpp`，保留原命令字符串、快捷键、缩放边界 `[0.02, 80.0]` 与状态提示，并补 `studio/tools/check_view_and_wheel.cpp`。
- [x] **R11 画布消息。** 将 `WM_MOUSEHWHEEL` / `WM_MOUSEWHEEL` 完整滚轮分支抽到 `studio/canvas_wheel.hpp`，保留标签栏/工具栏滚轮早返回、IME/文字编辑收尾、鼠标锚点坐标换算、DX11 交互定时与帧合并逻辑，并补纯计算单测。
- [x] **R12 测试入口。** 已梳理 `WinMain` 检查参数（`--symbol-test-dump`、`--formula-check`、`--render-cdxml`、`--ai-query-library`、`--ai-conformer`、`--ai-page-geometry`、`--ai-page-png`、`--clipboard-copy` 等），将 `--formula-check` 抽到共享头 `studio/formula_check.hpp` 并迁出独立测试程序 `studio/tools/check_formula.cpp` + `studio/tools/check_formula.py`，同时保留 `WinMain` 兼容入口并验证输出与退出码一致。

## 第四轮　数据库和识别独立推进

2026-12-24 已完成 R13–R15 拆分与回归：`test_database_service.py`、`test_database_web_format.py`、`test_ocsr_geometry_utils.py` 与 `test_ocsr_native.py` 全部通过。

- [x] **R13 数据库。** 在临时库跑通 `studio/tools/test_database_service.py`，为 `handle_request` 的只读操作 `search_reagents` 补充默认参数、空结果与非法/缺失 `lib_id` 样例，并抽为独立函数 `_handle_search_reagents_op`，保持响应字段、错误格式与连接边界不变。
- [x] **R14 数据库页面。** 已定位 `database_web.html` 超长行（40,032 字符）为内嵌 base64 PNG favicon，非业务逻辑；将无状态格式化函数（`escapeHtmlText`、`formatCasDigits`、`validateCasDigits`）拆出到 `studio/database_web_format.js`，接入 `database_service.py` 静态路由与 `build.py` 复制/清单追踪，并补 `studio/tools/test_database_web_format.py`（注：本机 PATH 无 `node`，JS 运行时分支需在含 Node 环境或浏览器中复核）。
- [x] **R15 结构识别。** 提取纯几何函数 `glyph` 与 `margin_text` 到 `studio/ocsr_geometry_utils.py`，在 `ocsr_geometry.py` 复导出并加入 `build.py` 复制/清单追踪；新增确定性单测 `studio/tools/test_ocsr_geometry_utils.py`，`studio/tools/test_ocsr_native.py` Python/原生对照通过。

## C++ 改动验证

在仓库根目录使用已配置 Python 和 MinGW-w64 的 PowerShell。构建脚本可能重新生成参考资料，前后核对 git status。测试目录不替换日用程序。

    git status --short
    python studio/build.py --dx11 --exe MoleculeStudio.exe --output-dir out/refactor-check
    # 默认构建已跑基础交互检查。交互改动再运行扩展集。
    python studio/tools/check_interaction.py out/refactor-check/MoleculeStudio.exe --extended
    git diff --check
    git diff --cached --stat

文档变更检查链接和差异即可。每步只回退自己的提交，不重置工作区。避免把全仓格式化、目录搬迁和行为修改混入同一提交。
