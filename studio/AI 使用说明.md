# AI 绘图与 MCP 使用说明

适用 MoleculeStudio 1.1.17.0 / 绘图增强插件 1.9.0（2026-12-24）。

MoleculeStudio 目前提供 **外部 AI 通过 MCP 接入** 和 **软件内置 AI 助手** 两种绘图方式，共用本机化学引擎、结构库与本地数据库（当前共 94 个工具：基础 58 个、插件 24 个、文件 12 个）。

## 方式一：外部 AI 通过 MCP 接入（推荐）

如果你已经在用支持 MCP 的外部 AI 客户端（如 Codex、Claude Code、Claude Desktop、DSH 或其他 MCP 客户端），可以直接调用本机 MoleculeStudio 引擎绘图，无需在软件内配置 API Key。

1. 在软件中打开 **AI → 接入 MCP**，复制接入命令并运行，将生成的配置填入外部 AI 客户端（也可使用随附的 `skills/moleculestudio-draw/scripts/connect-mcp.ps1 -Copy` 获取配置）。商店版在首次连接前会自动准备对应版本的化学运行时。
2. 连接后，外部 AI 会通过 `tools/list` 和 `catalog` 获取当前版本的准确工具与参数，常见工作流为：
   - **查库与单步绘图**：调用 `lookup_compound`、`draw_smiles`、`draw_reaction`、`draw_scheme`、`add_text`、`move_objects`、`set_page_layout` 等直连入口。
   - **批量编排**：通过 `catalog(scope="batch")` 查询全部批绘函数，将一组 `{tool, args}` 交给 `draw` 顺序执行，输出可编辑 CDXML（文件路径使用绝对路径，坐标原点在页面左上角，单位 pt）。
   - **画笔与矢量描图**：使用 `paint_brush` / `brush_presets` / `save_brush_preset` 绘制可编辑矢量笔迹，或用 `trace_image` 将位图描成矢量 CDXML 作为后续绘图的 `source`。
   - **本地数据库与离线命名**：直接调用 `lookup_cas_offline`、`translate_chemical_name`、`db_manage_libraries`、`db_search_reagents`、`db_save_reagent`、`db_search_reactions`、`db_save_reaction`、`db_find_linked`、`db_attachments`、`db_import_export`，以及支持直接上画布的 `db_draw_reagent`、`db_draw_reaction`。
   - **任务回读与导出**：长任务返回 `running` 时用 `job_status` 轮询；完成后可用 `inspect_file` 核对对象数与页面边界，用 `render_preview` 检查排版，或用 `export_document` 导出整页 PNG / SVG / PDF。
3. 生成的 CDXML 可直接在 MoleculeStudio 中通过「文件 → 打开」继续编辑。如需从命令行操作已打开的桌面画布，也可配合 `skills/moleculestudio-draw` 使用 `draw.py --windows` 与 `--window <编号> --inspect / --revision` 提交可撤销编辑。

## 方式二：软件内置 AI 助手

1. 打开 **设置 → AI 与 API**，填写服务地址、API 密钥和模型名称，点击「测试连接」并保存（密钥由本机 DPAPI 保存）。
2. 从 **AI** 标签页打开助手，直接描述绘图需求，例如：
   - “从当前环库画一个 BCP 和一个降冰片烷，并排放置并标注名称。”
   - “画 α-D-葡萄糖的 4C1 和 1C4 两种椅式构象，标注区别。”
   - “把选中结构复制到右侧，副本中的氧标为蓝色，下方加名称。”
   - “把这几个分子横向对齐，间隔 30 pt，文字使用当前文档字号。”
   - “用圆角矩形、判断菱形和箭头画四步流程图，并检查重叠。”

内置助手会先查询画布对象，再生成一批可编辑动作；一次应用、一次 `Ctrl+Z` 撤销，出错整批回滚。等待期间若手动修改画布，本轮结果不会覆盖你的编辑。

大文件快照最多包含 1500 个对象，优先发送当前选区及其分子；需要精确修改某个结构时，先选中它可获得完整对象快照。快照截断时，AI 不应猜测未返回的对象。新文字默认继承当前文档字体与字号。

## 工具能力与查询

- 原生环库包含 110 类母体、112 个变体，另内置试剂库与生物组件库；模板 ID 请从实际结构库查询，不要硬记旧编号。
- 当前已支持原子/键级/楔键原位编辑、取代基接入与替换、原生表格逐格写入、结构透视、页面画笔与套索渐变、100% 本地离线 CAS/中英文化学命名、本地试剂库/反应库检索管理与画布联动、试剂↔反应双向关联及核磁附件解析等操作。
- 详细支持范围和完整函数清单见 `AI_TOOL_API.md`，机器可读 schema 见 `AI_TOOL_REFERENCE.json`，或直接通过 MCP 的 `catalog` / CLI 的 `draw.py --catalog` 查询。

## 机理绘图

- **桌面助手**：可以直接指定电子起点、终点及是否生成产物。例如选中溴甲烷后输入“添加通用亲核体 Nu⁻，画出它进攻甲基碳和 C–Br 键电子移向溴的两支箭头，生成下一步并标出离去基团电荷”；支持双电子弯箭头和单电子鱼钩箭头，原子、键与箭头均可继续编辑，一次撤销即可恢复。选中已有箭头和参与结构，可继续输入“根据选区的箭头生成下一步”。
- **MCP / 批绘**：单步推演使用 `draw_mechanism_step`，整张多步机理图优先在 `draw_reaction` 或 `draw_scheme.steps` 中提供 `electron_moves`（以及 `enolate`、`draw_mitsunobu` 等专用参数）；催化循环排版可使用 `arrange_catalytic_cycle`。

## 图片、画布截图与 PDF 附件

在内置助手上传图片或 PDF，或勾选「附画布截图」后，可按附件编号和页码引用；识别与读页工具仅接受当前请求中的附件。启用这些选项时，对应图像或 PDF 内容会发送到你配置的 AI 服务，请使用支持图片与工具调用的模型。

- **PDF 读取**：软件在本地提取页码与逐页文字索引（随附环境已内置 pypdfium2/PDFium 与 Pillow），模型可按需调用 `read_pdf_pages` 继续读取，每次最多 4 页。
- **高精度本地 OCSR**：调用 `recognize_and_draw_structure` 识别 PDF 选区时，本地 OCSR 服务会按同一选区直接从 PDF 矢量路径以 **600 DPI** 重建模型输入（非 300 DPI 截图放大），小结构的键线与字母更清晰；扫描版 PDF 仍受原扫描分辨率限制。
- **整页批量识别**：面对整页或多条合成路线，AI 会先调用 `detect_structure_regions` 自动检测候选结构区域，再用 `recognize_regions` 批量识别并按本地质量门暂存到画布。所有识别结果均需人工对照原图核对。
