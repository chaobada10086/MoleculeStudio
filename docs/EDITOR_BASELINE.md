# 第一阶段编辑器回归基线

源码取自本地提交 da06c56，在独立的 detached 工作树里验证。测试脚本后续单独提交，不影响程序源文件。留作 R05 以后对比用。构建输入和获取方式见 [输入审计](BUILD_INPUT_AUDIT.md)。

## R03 构建条件

Windows x64，Python 3.12.14，MinGW-w64 GCC 14.2.0，DX11，默认优化与交互检查。首次输出目录为空，第二次复用同一目录，命令和源码不变。用 PowerShell Stopwatch 记录整条命令墙钟时间，含资源准备、编译链接、符号自检和基础交互检查。单次读数受机器负载影响，不作为性能门槛。

    python studio/build.py --dx11 --exe MoleculeStudio.exe --output-dir out/refactor-check

| 构建 | 总耗时 | 退出码 | EXE SHA-256 前 12 位 |
| --- | ---: | ---: | --- |
| 空目录 | 540.44 秒 | 0 | ecee4ae1c05e |
| 未改源码重建 | 387.96 秒 | 0 | 50483e7264db |

两次均通过符号解析自检、基础交互检查和引擎样例。测试工作树 git status --short 为空。第二次构建期间另做了窗口验证和扩展检查，计时仅供参考。两次 EXE 的 PE 时间戳不同，.text 节 SHA-256 均为 c5a5cce734e289c44b832814b5d36afef4a151a00ab730f3f3e45c66772a2884。验证了可重新构建，没有实现逐字节相同的产物。

公开字典输出哈希 1c18486b23f654fd0cff3fc5c130ead6c28eb740e628bf6414b9a5870b9b0db0，和清单一致。使用 7 个外部 ONNX 模型和 1 个公开字典，没有复制上一版 out。新目录不含完整 chemistry_python、chemistry_runtime 和安装器。本次验证开发版编辑器，未验证离线安装、在线升级及全部化学服务。

## R04 自动回归

从仓库根目录执行，工具链与构建一致。脚本只在临时目录创建样例文档。回归程序链接新构建的引擎对象，不替换桌面程序。

    python studio/tools/check_editor_baseline.py out/refactor-check
    python studio/tools/check_interaction.py out/refactor-check/MoleculeStudio.exe --extended

1. 在原点用 chooseRingTool_Benzene 画苯环。选中全部对象，拖动向量 (32, 16)，检查各原子相对初始位置的位移。共 12 个对象、6 个原子、6 条键。
2. 视图比例设为 2，文档坐标不变。撤销后回到原始坐标，重做恢复移动后坐标。保存 editor-baseline.r62doc，另建 Session 重开，对比每个原子的位置和文档摘要。坐标误差要求小于 1e-6。
3. 本次移动后坐标按原子 ID 排列如下。自动测试使用本轮绘制前后的坐标差，绝对坐标留作人工比较。

    44.4707658145   23.2
    44.4707658145    8.8
    32               1.6
    19.5292341855    8.8
    19.5292341855   23.2
    32              30.4

首次构建的基础检查通过。扩展集的 move、insert、text、preview、fixed 五组均通过，覆盖移动、插入、文字、拖动预览和固定键长。缩放测试直接设置引擎视图，未模拟鼠标滚轮。

## 窗口人工验证

启动独立工作树的编辑器，界面显示“未保存文件 2”。按 Ctrl+T 新建后窗口标题为“未保存文件 3”，Ctrl+1 切回“未保存文件 2”，Ctrl+W 关闭后剩余标题仍为“未保存文件 3”。关闭空白测试窗口。数字取决于同一会话已有窗口，验收条件是不同文档不重号、存活标签不重新编号。窗口步骤和引擎测试分别执行，未通过系统保存对话框测试文件选择。

注意正常启动会调用 store_shortcut::repairLegacyLinks，可能改写桌面 MoleculeStudio*.lnk。此次在测试后恢复了日用程序的目标、工作目录和图标。今后在独立 Windows 测试用户下启动，或先记录并在退出后逐项核对快捷方式。

## 其他检查

- 用本机已有的 MoleculeStudio 1.1.8.0 化学 Python 环境提供 NumPy、OpenCV、RDKit 等依赖，以新构建目录为参数运行 studio/tools/test_ocsr_native.py。原生几何内核与 Python 比对通过。
- 原有数据库测试首次在 Windows 清理临时库时报 WinError 32。诊断栈显示 ms-auto-backfill 仍在在线查询中。等后台线程退出后原测试通过。测试提交 f26278d 将 PubChem 查询替换为空返回，退出前等待本次启动的后台线程，保留原断言。临时数据库测试连续通过三次。此项不覆盖线上服务或真实数据库。
- 外部输入脚本用临时目录检查了首次导入、原地复核与错误哈希拒绝。错误文件保持原样，未导入其余文件。

