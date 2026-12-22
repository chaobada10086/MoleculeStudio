# MoleculeStudio 分步重构计划

**下一步 R05。每次只做一个编号，独立验证、提交和回退。** 完成后勾选，记录实测结果、未覆盖项和下一编号。功能需求另见 [改进清单](IMPROVEMENTS.md)。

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

- [ ] **R05 先补测试。** 固定 ui_theme.hpp 中 canvasScrollProc 的长度、位置、偏移与取整样例。覆盖无滚动范围、短轨道、首尾、点击轨道、拖出边界。人工检查浅色、深色、100% 和 150% 缩放、悬停和整条命中范围。
- [ ] **R06 仅提取几何计算。** 新建 studio/canvas_scroll_geometry.hpp，纯函数不依赖 HWND、GDI+、App。沿用原公式，消息捕获、绘制和通知留在原处。逐项对比 R05，横纵方向相同输入结果应一致。
- [ ] **R07 独立编译。** 将控件实现移到 canvas_scroll.cpp，头文件只暴露安装函数和消息常量。核对 ui_theme.hpp 的依赖方向及工具构建入口。build.py 加入编译链接，更新 manifest 和源文件追踪。验证构建、符号解析和 R05。不要在头文件里包含 cpp。
- [ ] **R08 增量编译。** 先支持 studio.o 和滚动条对象。通过编译器依赖文件追踪传递头文件，缓存键含编译器版本、宏和参数。验证无改动、仅改滚动条实现、改公共头、改编译参数、删除对象五种情况。对比 R03 耗时，保持回归检查开启。

## 第三轮　逐项拆编辑器

- [ ] **R09 标签标题。** 在 tabs_host.hpp 统一未命名、已保存、恢复草稿和核磁快照的显示规则。编号只用于显示。测试跨窗口、另存为、同名不同路径、恢复与关闭，核对任务栏、标签和提示。
- [ ] **R10 命令分派。** 从 App::execute 只迁出一组视图命令，保留命令字符串与快捷键。对比菜单、按钮和快捷键的结果。稳定后每组单独提交，最后处理保存、粘贴和有撤销记录的操作。
- [ ] **R11 画布消息。** 先搬一个完整的滚轮缩放分支，保留早返回、坐标换算和刷新时机。验证鼠标锚点、滚动边界、输入法状态。拖动捕获、取消、失焦另做。参考工作区 docs/INTERACTION_PERFORMANCE.md。
- [ ] **R12 测试入口。** 列出 WinMain 的检查参数和调用脚本。先迁一个独立检查到测试程序，保留兼容入口并核对退出码和输出。逐批迁移后再评估发布版精简。

## 第四轮　数据库和识别独立推进

- [ ] **R13 数据库。** 在临时库跑 studio/tools/test_database_service.py。给 handle_request 的一个只读操作补正常、缺参、空结果样例，再抽成函数。保持响应字段、错误格式和事务边界。写入、同步、成员权限另排。
- [ ] **R14 数据库页面。** 先定位超长行是否为内嵌资源。只拆一个无状态格式化函数，测试中文、空值和特殊字符。拆静态文件时核对服务路由、构建复制和安装包离线加载。
- [ ] **R15 结构识别。** 固定可分发输入和预期原子、键、立体标记，记录 Python 与原生实现差异。先提取一个纯几何函数，运行 studio/tools/test_ocsr_native.py 和样例对照。阈值与模型调整另做。

## C++ 改动验证

在仓库根目录使用已配置 Python 和 MinGW-w64 的 PowerShell。构建脚本可能重新生成参考资料，前后核对 git status。测试目录不替换日用程序。

    git status --short
    python studio/build.py --dx11 --exe MoleculeStudio.exe --output-dir out/refactor-check
    # 默认构建已跑基础交互检查。交互改动再运行扩展集。
    python studio/tools/check_interaction.py out/refactor-check/MoleculeStudio.exe --extended
    git diff --check
    git diff --cached --stat

文档变更检查链接和差异即可。每步只回退自己的提交，不重置工作区。避免把全仓格式化、目录搬迁和行为修改混入同一提交。
