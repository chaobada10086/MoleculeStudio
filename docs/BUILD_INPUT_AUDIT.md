# 第一阶段构建输入审计

核对日期为 2026-12-22，源码基线为 `da06c56`。本页记录 [重构计划](REFACTORING.md) 的 R01 和 R02。复现这次 Windows 编辑器构建需要基线代码、工具链和八个校验通过的外部输入。完整离线运行包还需单独准备化学计算环境。

## Git 中保留什么

| 提交 | 核对范围 | 原因 |
| --- | --- | --- |
| `e6340b6` | 原生 OCSR 的 C++、Python 适配、几何调用、测试和基准，中文命名读取逻辑、外部文件清单、准备脚本与忽略规则 | 构建生成 OcsrGeometry.dll，工作进程可回退到 Python 实现。模型与字典另供。 |
| `abe284e` | database_workspace.hpp、DatabaseWorkspace.cs、数据库服务、页面、语言资源与服务测试 | 调用点需要一致的 previewTempFile、launch 参数和预览处理。 |
| `da06c56` | studio.cpp、tabs_host.hpp、工作区交互代码、版本资源、构建脚本、关联测试及交互文档 | 确保编译入口和自动检查存在于同一快照，工具目录输出与版本一致。 |

第三组中原先未跟踪的直接依赖为 studio/ 下的 workspace_refresh.hpp、pointer_frames.hpp、ribbon_paint.hpp、canvas_pointer.hpp、ribbon_hover.hpp 和 interaction_benchmark.hpp。DX11 构建还调用 studio/tools/check_interaction.py。

从 studio/studio.cpp 递归扫描双引号 include，按当前文件目录、studio、engine 依次解析。基线工作区可解析的 478 个文件（含入口）都在 Git 索引中。该静态检查不执行预处理器，也不检查系统头文件，编译结果另见 R03。property_runtime 中的 Indigo 和配套运行库、trace_runtime 的 vtracer.pyd 已由 Git 跟踪。

## 从干净工作树准备输入

在仓库根目录使用 Windows PowerShell、Python 3.9 或更高版本、MinGW-w64 工具链及 Windows 的 .NET Framework 64 位 C# 编译器。来源应为有权使用、保留相对目录的 studio 输入目录。以下命令只从来源取清单点名的文件，不需要上一次的 out。

```powershell
$source = 'D:\trusted-inputs\studio'  # 换成实际来源目录
python studio/tools/prepare_build_inputs.py --source $source
if ($LASTEXITCODE -ne 0) { throw '输入文件缺失或校验不符' }
python studio/tools/prepare_build_inputs.py
if ($LASTEXITCODE -ne 0) { throw '本地输入复核失败' }
python studio/build.py --dx11 --exe MoleculeStudio.exe --output-dir out/refactor-check
```

[SHA-256 清单](../studio/tools/build_inputs.sha256) 包含七个 ocsr_*.onnx 模型和 assets/cas_zh_public.sqlite。准备脚本先校验全部输入，只补缺失文件。已有文件不匹配时，保留原文件并报告错误。先确认来源或换一个新的工作树，勿直接改清单绕过差异。尚无凭清单自动下载或从原始数据重建同一批二进制文件的步骤。要复现基线，需保留匹配的原始输入副本。

## 字典核对及打包边界

- 公开库 studio/assets/cas_zh_public.sqlite 的 SHA-256 为 `1c18486b23f654fd0cff3fc5c130ead6c28eb740e628bf6414b9a5870b9b0db0`。只读检查得到 quick_check 为 ok，freelist_count 为 0，cas_zh 表共 16,821 行，全部标记 source=wikidata。将这批记录与本地来源库中同标记的记录做 EXCEPT，公开库无额外行。来源标记可追溯到 [Wikidata](https://www.wikidata.org/)，本次未逐条对照上游或复核采集过程。
- 本机 studio/cas_zh_dict.sqlite 有 18,483 行，禁止作为公开库替代品或随仓库提交。构建时公开库在输出目录改名为 cas_zh_dict.sqlite。默认 out/Studio 已存在的同名库会被保留，核验及打包应使用独立新目录并复核输出库哈希。
- 忽略用户设置、识别缓存与记录、密钥和运行日志。数据库图标 PNG 未查到直接构建引用，待核对用途。安装器、更新清单、发布说明、许可切换和其他工作区文档由各自任务处理。发行前单独检查字典来源说明和模型分发条件。
- 构建会重写环模板目录、AI 工具参考及其技能副本。构建后应核对 git status，区分生成差异和手工文档。完整离线功能还涉及 chemistry_python、chemistry_runtime 和可选识别组件，按仓库 [依赖说明](../DEPENDENCIES.md) 与 [识别说明](../studio/OCSR_README.md) 单独准备和验证。编辑器通过编译不能单独证明这些功能可用。
