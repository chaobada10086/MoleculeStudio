# MoleculeStudio AI 绘图工具（当前版）

适配 MoleculeStudio 1.1.17.0，绘图增强插件 1.9.0，更新于 2026-12-24。
基础工具 58 个，插件工具 24 个，文件工具 12 个，合计 94 个；完整参数由实际函数 schema 生成在 AI_TOOL_REFERENCE.json，运行时提示词也从同一套 schema 生成。

## 桌面助手、文件批绘与 MCP

- **桌面助手**使用当前标签页的选区与文档快照。基础工具涵盖查询、检索和绘图，插件向助手注册组合绘图操作。下表是不同入口工具的去重并集。
- **文件批绘**从 `draw.py --schemas` 读取本机可用的函数及参数，或通过 MCP 调用 `catalog(scope="batch")`。将一组 `{tool,args}` 顺序交给 `draw.calls`，输出可编辑 CDXML。`source`、`output` 与附件使用绝对路径，附件从 1 开始编号。文件页面原点在左上角，单位 pt。
- **MCP 直连**在客户端用 `tools/list` 获取顶级入口及各自的参数。`catalog(scope="direct", keyword="export")` 返回导出入口的参数。常用绘图、布局和导出命令可直接调用。管理入口包含 `catalog`、`draw`、`inspect_file`、`job_status`。矢量描图直接调用 `trace_image`，将其输出的 CDXML 作为后续绘图的 `source`。
- **任务回读**可用同一 `request_id` 重试同一个批绘请求。当返回 `running` 时，使用返回的 `job_id` 调用 `job_status`。成功后用 `inspect_file` 核对文件、页面边界和对象数，或用 `render_preview` 检查排版。
- **桌面实时画布**由 CLI 的 `--windows` 枚举。先用 `--window <编号> --inspect` 获取 revision 和引用，再用 `--window <编号> --revision <版本> --input <计划>` 提交。当前支持命令见同一窗口的 `--catalog`。设置、首启动画、窗口视角和识别计时属于界面交互。

## 使用流程

在 AI 标签页打开助手，配置自己的 API 地址、密钥及模型。明确描述要创建或修改的对象、布局、文字和格式；已有对象先查询，不能沿用以前轮次的对象编号。

- 新版环库：先 search_drawing_templates，返回 110 类母体、112 个精确变体及准确 ID，再用 draw_library_template。坐标直接来自工具栏结构库，无需联网查找或手写复杂 SMILES。
- 其他真实化合物：lookup_compound 查询已命名化合物，再 draw_compound；用户提供的 SMILES 或明确要求设计的结构用 draw_smiles。
- 生物组件：list_biomolecules 查询实际支持的构象，再 draw_biomolecule；现有离线回归覆盖 39 个组件、59 种构象/画法。
- 多步反应、批量结构、流程图：优先使用组合排版工具，利用返回的 bounds 与 ref 继续编辑。连接箭头是普通可编辑对象，移动后不会自动重连。
- 本轮动作在宿主内一次应用、一次撤销；错误整批回滚。等待期间文档已改动时拒绝覆盖。单个函数失败会恢复本次调用之前的暂存状态。

坐标为相对本轮插入点的 pt，x 向右、y 向下。默认键长、线宽、颜色、文字字体和字号继承当前文档。省略模板位置时自动在快照内容外留白放置。每个分子最多 400 个原子。

## 当前范围与限制

大文件快照最多 1500 个对象，优先当前选区及其分子；会返回全文总量、快照是否截断和选区是否完整。截断时 matched 只是快照匹配数，不得据此推断全文数量或未返回对象的坐标。全文筛选的实际修改仍由宿主处理。

当前运行时目录包含原子和键编辑、原生表格逐格写入与结构透视。外部文件接口另提供二维/三维整理、结构转换、谱学和物性查询、PNG 预览及原生手势。具体函数与参数以 draw.py --catalog 为准。实时画布使用 --windows 和 --window。

软件界面的核磁默认 CDCl3、仪器氢频率 400 MHz；Ctrl 拖动可实时预览；开始标签页的其他环按钮单击打开结构库。这些是当前界面行为，AI 不需要模拟鼠标操作。

旧 draw_template 的 36 个常用模板继续兼容，与新增的 112 个原生环变体是两个目录，不是把所有旧模板名称硬映射到新编号。

## r52 多步机理排版

在 `draw_reaction` 或 `draw_scheme.steps` 的每一步中，用 `electron_moves` 提供本步反应物之间的电子移动。端点以 1 起始，`2:1` 指第二个反应物的第一个原子，`2:1-3` 指该反应物的第一个和第三个原子之间已有的键。工具为电子箭头和标签预留空间，再排列下一行。标题用 title，条件用 conditions 和 conditions_below。

## r51 机理绘图

用 `inspect_document` 读取结构、原子、键和已有箭头的引用。`draw_mechanism_step` 的每个 move 指定 source、target 和 electrons（1 或 2），同一步的箭头一起提交。默认调用桌面“生成下一步”，只要箭头时传 `generate:false`。对已有箭头可直接传 refs。proton_transfer 和 deprotonate 分别调用质子转移和去质子化；arrow_style 支持单向及三种可逆箭头。生成的中间体可在应用后的下一轮按真实对象引用继续编辑。

`add_mechanism_reagent` 插入 B⁻、Nu⁻、中性 Nu 或 H⁺。`search_reagent_library` 和 `draw_library_reagent` 使用随程序提供的试剂库。`mark_electron_state` 操作原子电子状态。`draw_mechanism_symbol` 插入部分电荷、等同符号、待成键或过渡态括号。`arrange_catalytic_cycle` 将指定的独立中间体按顺序排成循环。

醇盐夺取羰基 α-H 时，可在 `draw_reaction` 或 `draw_scheme.steps` 传入 `{"reactants":["smiles:CC[O-]","smiles:CCOC(=O)CCCCC(=O)OCC"],"enolate":{}}`。工具会画出参与转移的氢、三支电子箭头及两种产物。若底物有不等价位点，在 `enolate` 中按底物 SMILES 顺序指定从 1 起算的 `alpha` 和 `carbonyl`。

经典 Mitsunobu 酯化可直接调用 `draw_mitsunobu({"alcohol":"CC(O)C","acid":"CC(=O)O"})`。其他极性机理可在反应物 SMILES 中标记位点，如 `[O-:7]`，在 `electron_moves` 中用 `1:@7` 指定原子、`2:@3-@4` 指定键。每行使用一个标题，双电子移动用完整箭头。

## 实际工具目录

| 函数 | 用途 |
|---|---|
| `set_structure_query` | 设置原子映射、自由位点上限、替代基团或立体标记。立体标记用 x,y 放置。替代模板 ID 由 list_query_templates 返回。 |
| `tilt_structure` | 对指定分子、原子选区或整个文档执行桌面结构透视。yaw 与 pitch 为角度。 |
| `write_table` | 创建原生表格并逐格填入文字。提供 table 引用时从指定行列开始更新现有表格，行列从 1 开始。 |
| `attach_fragment` | 在已有原子上直接接入一个新支链或环状取代基，优先于整分子重画。smiles 用 * 标记骨架，如 *c1ccccc1；refs 省略使用选中的原子。 |
| `edit_structure` | 原位编辑已有分子。element/sprout/insert 传元素符号 element；charge/isotope/order 传整数 value；connect/close_ring 传两个原子；delete_atom 删除原子及其关联键；break/open_ring 删除键；wedge/hash/plain 设置单键样式。refs 省略时使用选区。 |
| `replace_fragment` | 原位替换单连接取代基。old 与 new 为带一个 * 的 SMILES；old 为空表示替换选中的支链。anchor 可限制保留端的元素，target 为 auto/document/selection/molecule 引用，multiple 控制是否同时替换所有匹配。 |
| `extend_methyl` | 在已有画布上把指定元素直接连接的甲基延长为乙基。先 inspect_document 确认范围，target 为 auto、document、selection 或已有 molecule 引用。附件只作参考。 |
| `correct_coordination_candidate` | 依据用户原图核对当前 OCSR 候选并提交。只填需要修改的项目，编号从1开始。atom_edits 每项为 '编号 标签 电荷 孤对数'，显式碳写 [C]；bond_edits 每项为 '起点 终点 键级'，方向按供体到受体，键级 1/2/3/dative，删除写 remove。 |
| `trace_coordination_structure` | 按已查看的文献结构逐个原子描绘有机分子或配合物。atoms 逐项写 '符号 x y [形式电荷 [孤对数]]'，显式碳写 [C]。包括隐式碳顶点和缩写，每条 bonds 写 '起点编号 终点编号 键级 [样式]'。编号从1开始，键级1/2/3/dative，配位键从供体指向受体。单键可附 wedge（实楔）、hash（虚楔）或 bold（粗键）；楔尖在起点。保持原图比例，普通键长约30。 |
| `lookup_compound` | 联网查询 PubChem 化合物结构，使用英文名称或 CAS 号。返回 CID、分子式、立体 SMILES、来源。 |
| `draw_compound` | 绘制本轮 lookup_compound 已确认的 CID，保留立体化学，可编辑且可撤销。 |
| `draw_smiles` | 绘制用户提供的 SMILES 或用户明确请求的假想结构。真实已命名分子应检索数据库。 |
| `set_page_layout` | 调整当前文档的纸张尺寸、方向和拼接张数。宽高单位 mm；省略的参数保持当前值。 |
| `draw_shape` | 绘制基本图形。x,y 为左上角，x2,y2 为右下角；直线则是两端。 |
| `draw_arrow` | 绘制箭头。机理箭头优先指定 source 和 target 的原子或键引用；坐标靠近分子时会吸附至端点。 |
| `add_text` | 添加文字标签，x,y 是文字基线位置。文字可用 b、i、u、sub、sup 成对尖括号标签混排。 |
| `recognize_and_draw_structure` | 调用本地图片转结构识别本轮附件中的图片/PDF选区，将结果暂存为可编辑结构；返回原子、键、置信度及立体校验警告。需要对照原图核对，勿把置信度当正确率。 |
| `detect_structure_regions` | 自动检测本轮附件中的PDF页或图片上的候选化学结构区域。返回每个区域的 [左,上,宽,高] 0–1 坐标、像素框、评分、路径数和预览图路径；用于整页/多条合成路线，不需要凭肉眼猜 crop。 |
| `recognize_regions` | 批量识别指定区域或自动检测到的全部结构；默认只把通过本地质量门的结构按网格暂存到画布。regions 省略时先自动检测。返回每个区域的结果、置信度和警告。 |
| `insert_recognized_structure` | 插入用户在“文献结构识别（OCSR）”窗口中确认过的最近一个结构；只读取程序目录内的固定审核记录，不接受任意文件路径。返回 PDF 来源、页码、裁剪区域和审核状态。 |
| `style_selection` | 更改已选中结构的颜色和/或线宽。 |
| `move_selection` | 平移已选中对象。dx,dy 是相对偏移（磅）。 |
| `arrange_catalytic_cycle` | 按顺序排列 3–12 个独立中间体并连接原生催化箭头。每个中间体指定一个 atom 引用。最终布局在桌面应用时计算。 |
| `search_reagent_library` | 按名称、别名、分子式或类别查找本机试剂库，返回可绘制的条目 ID。 |
| `draw_library_reagent` | 按搜索所得 ID 插入工具栏的试剂模板。返回可编辑分子引用。 |
| `draw_mechanism_symbol` | 插入原生机理符号。virtual_bond 需要两个原子 refs；transition_state 需要被括起的结构 refs；部分电荷和等同符号需要 x、y。 |
| `add_mechanism_reagent` | 插入有化学语义的试剂原子，返回可直接作为电子端点的 ref。 |
| `mark_electron_state` | 在指定原子上调用编辑器的孤对电子、自由基或离子工具。正负离子和自由基按工具栏规则处理氢数。 |
| `draw_mechanism_step` | 绘制原生机理箭头。已有结构上补一支或多支弯箭头：提交同一步的 moves，并传 generate=false。推演下一步时传 generate=true。省略 generate 时，补箭头请求默认只画箭头，其他请求沿用生成下一步；refs 可指定已有箭头及参与结构。产物引用在应用后的下一轮可读。 |
| `inspect_document` | 查看当前画布及本轮已暂存对象，返回纸张尺寸和张数、引用、元素、坐标、包围盒、分子分组及匹配数量。编辑前用它确定对象；文件接口使用 CDXML 页面坐标（pt，向右、向下）；交互画布坐标相对本轮插入点。 |
| `style_objects` | 按范围/元素/类型/文本筛选后改色或线宽。只改匹配对象，不自动给相邻键改色。无需用户手选。 |
| `move_objects` | 平移匹配对象。移动整个分子请使用 molecule 引用，避免只拉动局部原子。 |
| `transform_objects` | 以匹配对象的中心旋转和等比缩放；正角顺时针。保留化学连接与立体化学。 |
| `duplicate_objects` | 复制对象并平移，返回新引用；保留原对象与格式。复制分子请用 molecule 引用。 |
| `delete_objects` | 删除明确要求移除的对象，可撤销。删除原子同时删除连接它的键。 |
| `edit_text` | 修改文字。局部调色或格式必须用 substring 指定原文词组，保留同一文字对象和其它字的样式；例如 substring=Cyan LEDs、color=#00AABB。occurrence 指定第几次出现，默认首次。letter_case 可转换片段大小写。text 支持局部 <b>粗体</b>、<i>斜体</i>、<u>下划线</u>、<sub>下标</sub>、<sup>上标</sup> 与字面连字符；自动限于 text 类型，未指定属性保持原样。 |
| `arrange_objects` | 按 refs 的顺序将独立分子/图形/文字横排或竖排，gap 为包围盒之间的间距；x,y 为第一项左边/顶部的位置和排列中心线。 |
| `draw_path` | 绘制折线或闭合多边形，可填色，用于自定义示意图、框线和图案。可用 d 代替 points，支持 SVG M L H V Q T C S A Z 单轮廓，闭合路径 fill 和 gradient_end 使用 #RRGGBB 左右渐变。返回可继续编辑的引用。 |
| `edit_curve` | 替换指定曲线的控制点与端点。points 为起点和若干段：每段传控制点、终点；末段也可传两个控制点、终点（三次贝塞尔）。三点示例 [[0,0],[12,24],[30,0]]，四点示例 [[0,0],[10,20],[20,20],[30,0]]。可设置线宽、颜色或闭合填充。 |
| `draw_curve` | 绘制可编辑的平滑二次贝塞尔曲线。points 为起点和若干段：每段传控制点、终点；末段也可传两个控制点、终点（三次贝塞尔）。三点示例 [[0,0],[12,24],[30,0]]，四点示例 [[0,0],[10,20],[20,20],[30,0]]。可设置线宽、颜色或闭合填充。 |
| `search_drawing_templates` | 查询与新版软件结构库同步的 110 类母体、112 个环变体；支持中文、英文、别名和分类。返回准确模板 ID，离线可用。 |
| `draw_library_template` | 按查询返回的模板 ID 绘制新版环库的精确二维骨架，保持原子、键级、楔键和当前文档键长。返回可继续编辑的引用。 |
| `lookup_cas_offline` | 100% 本地离线查询 CAS 号，依次检索本库历史、常用试剂词典、114.8 万离线 CAS 库及本地 OPSIN/RDKit，返回中英文名称、SMILES、分子式、分子量与 InChIKey。无需联网。 |
| `translate_chemical_name` | 100% 本地离线化学命名与互译：传入 smiles 生成英文 IUPAC 名、中文化学名、分子式与分子量；传入 name_en 离线翻译为中文化学名并可选用本地 OPSIN 解析 SMILES。 |
| `db_manage_libraries` | 管理本地试剂库与反应库：list 列出全部库、当前激活库、回收站及离线 CAS 库状态；create 新建本地库；set_active 切换激活库；restore 从 30 天回收站恢复库。 |
| `db_search_reagents` | 检索本地试剂库库存。支持关键词（名称/CAS/瓶号/EPC）、多字段筛选（位置/状态/品牌/规格/纯度/供应商/类别）及基于 SMILES 的结构/子结构/精确匹配（100% 匹配自动置顶）。 |
| `db_save_reagent` | 向本地试剂库新增、更新或软删除试剂记录。新增时若仅填 CAS 会自动离线补全中英文名、SMILES、分子式与 128 位 RFID EPC；传入 uuid 更新时仅修改提供的字段，其余字段自动保留。 |
| `db_search_reactions` | 检索本地反应库。支持关键词、课题标签、参与角色（反应物/试剂/产物）、基于 SMILES 的结构/子结构匹配及产率范围筛选。 |
| `db_save_reaction` | 向本地反应库新增、更新或软删除反应记录。支持反应 SMILES（A.B>reagent>C）或 CDXML，传入 uuid 更新时自动保留未修改字段与原有画布 CDXML。 |
| `db_find_linked` | 试剂库与反应库双向关联查询：reagent_to_reactions 查某试剂（按 smiles/inchikey/cas）参与或生成的所有反应；reaction_to_reagents 查某反应（按 rxn_smiles）在库存中已有的匹配试剂及位置。 |
| `db_attachments` | 解析或归档核磁（Bruker 目录 / .mnova / JCAMP-DX / .jdf 等）及其他表征附件。inspect 只读取核磁核素、频率、溶剂与脉冲序列等元数据；attach_reagent / attach_reaction 将文件关联到指定记录并自动分流归档。 |
| `db_import_export` | 数据库批量导入、导出与 RFID 盘点：import_reagents 导入 Excel/CSV/SDF 试剂表；export_reagents / export_reactions 导出为 .xlsx；export_template 导出空白导入模板；uhf_audit 核对 RFID EPC 盘点清单。 |
| `db_draw_reagent` | 从本地试剂库检索并直接将指定试剂的二维结构绘制到可编辑画布，可附带名称/CAS/位置标注。按 uuid、short_code、cas 或 query 定位。 |
| `db_draw_reaction` | 从本地反应库读取指定反应并直接绘制为可编辑反应式（含反应物、箭头、产物、条件与产率）。按 uuid、id 或 query 定位。 |
| `paint_brush` | 用命名画笔预设或自定义笔尖在当前页面绘制独立笔迹或套索渐变。坐标与 draw_path 一致。 |
| `brush_presets` | List brush presets shared with the graphics ribbon. |
| `save_brush_preset` | Save a named brush preset for the desktop and MCP. |
| `layout_report` | 查看当前画布的顶层对象组、包围盒、组间重叠、建议插入位置和 ASCII 布局图。排版、检查遮挡或落笔前使用；不会修改文档。 |
| `draw_reaction` | 一次绘制完整反应式：反应物 + 反应箭头 + 产物 + 条件 + 可选名称，自动横向排版并留出间距。反应物/产物项支持 name:名称、smiles:SMILES、cid:CID；中文常用名可直接写；可用 reactant_labels/product_labels 指定 1a 等编号。优先用它画反应式，不要逐个手摆分子和箭头。 |
| `draw_curved_arrow` | 绘制原生可编辑机理箭头，自动避开键和文字。优先用 source/target 原子或键引用精确定位，也可传坐标。fishhook=true 为单电子；route=false 固定 bend。 |
| `draw_template` | 绘制内置的常见环/杂环/稠环/骨架模板，避免手写 SMILES 出错。模板名称见 enum；需要取代基时再用 draw_smiles 或后续编辑。 |
| `add_caption` | 在指定分子/图形/文字的包围盒旁边添加文字标签，自动按 below/above/right/left 定位；下方/上方会避开同列已有文字标签。用于编号、名称、产率等标注。 |
| `align_objects` | 把多个顶层对象按左/中/右/上/中/下边缘对齐。refs 应为分子/图形/文字顶层引用，不能是单个原子或键。 |
| `distribute_objects` | 把多个顶层对象按水平或垂直方向等距分布。不给 gap 时保持首尾不动并计算等间距；给 gap 时按固定间距重排。 |
| `layout_grid` | 把多个顶层对象排成网格（按给定顺序），自动以最大宽高对齐单元格。用于“排成 2×2”“整理成阵列”。 |
| `web_search` | 用 DeepSeek 联网搜索最新信息，返回标题、URL、摘要和较长的 summary。用于试剂、反应条件、文献、价格、产品等当前事实；需要 DeepSeek API Key。 |
| `repeat_objects` | 把一个顶层对象复制成 rows×cols 网格，保留格式并返回所有新引用。用于化合物系列、对照图。 |
| `inspect_reaction_sites` | 在绘制基元步骤前读取反应物的原子、电荷与实际键。返回可直接复制到 electron_moves.source/target 的地址。支持 SMILES 和上一调用的 next_reactant。 |
| `draw_mitsunobu` | 以 PPh₃、DEAD、醇和羧酸绘制常见 Mitsunobu 酯化路径。给定醇、酸 SMILES 后自动生成四行可编辑机理，含双电子箭头、质子转移、烷氧基鏻盐、酯和氧化膦；已指定的醇碳构型按 SN2 翻转。支持单一适用位点的甲醇、伯醇或仲醇与羧酸。步骤 3 合并表示醇活化。 |
| `draw_scheme` | 一次绘制多步流程：统一三列中心、箭头长度和行距，未给 y 时自动避开已有文档；给 y 时以该坐标作为整组顶部。顶层可设置 label_size、labels、arrow、color、width、gap 作为整组默认值，每步可覆盖；每步可从 electron_moves 推演产物；下一步可用 previous:N 引用该行第 N 个产物。 |
| `revise_scheme_plan` | 只校正尚未落笔的完整机理草稿。按行替换、插入或追加失败步骤，整体验证成功后一次绘入画布。 |
| `draw_compounds` | 一次绘制一组化合物，自动按行/列/网格排列，统一编号字号并避免覆盖已有对象。任一结构失败则撤回本次整组绘图。返回每项结构及标签的引用和最终 bounds。 |
| `place_relative` | 将一个已有顶层对象放到另一个对象的上/下/左/右方，按真实包围盒计算间距，连同本轮关联标签一起移动。默认沿放置方向继续避让其他对象，无需手算 dx/dy。 |
| `connect_objects` | 在两个顶层对象之间连接箭头，自动从包围盒边缘留出间隙，可指定箭头样式和标注。不会移动结构；空间不足时返回扩大间距的建议。连接关系按本次坐标生成，后续移动需重新连接。 |
| `draw_cycle_atlas` | 多个金属催化循环的首选工具；一次提交全部主环与紧随其后的辅环，自动让交换步骤面对面。每个步骤的输入输出属于从本节点出发的边。 |
| `draw_catalytic_cycle` | 从空白一次创建真实可编辑的中间体并调用机理绘制选项卡的原生催化循环排版。每次一个环，多个环连续调用。 |
| `draw_poster` | 一次排版多个可编辑图文面板、闭合催化循环或比较表。无需提供坐标。 |
| `draw_autoshape` | 绘制 PPT 风格可编辑图案，22 种形状，可填色、设置边框和居中文字。宽高会自动扩大容纳文字；未给坐标时避开已有内容。 |
| `draw_diagram` | 一次绘制可编辑流程图或步骤图。nodes 按输入顺序紧凑排列，edges 通过节点 id 连接，支持跨节点外侧折线路由。自动容纳文字、统一节点尺寸、避开原有画布。 |
| `list_biomolecules` | 列出已验证的生物分子组件及支持的构象；无需联网。 |
| `draw_biomolecule` | 绘制可编辑生物分子组件。糖环 auto 默认平面式，支持 4C1 椅式，支持环翻转 1C4、Haworth 投影；区分 α/β 和 D 型。可画天然 L 氨基酸、短肽、碱基、核苷、ATP 与脂质。 |
| `read_pdf_pages` | 读取本轮附件中的 PDF 页面或图片（pages=[1]），返回原图与文字供核对。页码从1开始，每次最多4页。先查看目录定位合成路线和实验步骤，再分批读取相关页；不能仅凭目录猜结构。 |
| `list_query_templates` | 列出替代基团查询所用模板及连接点数量。 |
| `list_native_tools` | 按工具类别或命令关键词查询原生绘图命令。 |
| `render_preview` | 离屏导出整页 PNG。指定 path 返回文件路径；省略时返回 data URL。宽高均给时等比居中留白。 |
| `export_document` | 按文档实际页面大小导出矢量 SVG、PDF 或 PNG。path 为绝对路径。 |
| `clean_structure` | 按文档默认键长整理文件中的分子。 |
| `clean_structure_3d` | 对文件内元素原子调用桌面三维构象整理，写回三维坐标和立体键。缩写须先展开。 |
| `expand_abbreviations` | 展开文件中的结构缩写。 |
| `structure_to_format` | 读取分子的 SMILES、Molfile、HELM、英文系统名称（name）或离线中文系统名称（name_zh）。 |
| `inspect_stereochemistry` | 读取结构中的立体化学标注与位置。 |
| `predict_properties` | 预测单分子物性。pressure 单位 kPa。 |
| `predict_nmr` | 使用桌面本地预测服务计算单分子核磁共振谱。 |
| `native_gesture` | 按 --native-tools 返回的原生命令在文档坐标绘图。points 使用 --inspect 的相对坐标。 |

## 数据与接口

配置的 AI 服务会接收本轮指令、文档概况和按需对象数据。开启截图或上传图片时也会发送对应图片。截图使用当前画布状态；请使用支持图片输入的模型。

API Key 通过匿名管道传给后台进程，不进入命令行或请求文件。只有勾选在本机记住时才用 Windows DPAPI 保存。工具不会执行模型生成的代码、Shell 命令或任意文件路径。

联网化合物查询使用既有 PubChem 接口；web_search 的可用性取决于当前配置，非支持接口不能假装搜索成功。连接测试和“获取模型”使用用户配置的服务，离线工具回归不会调用用户 API。

## 本地 OCSR 来源
三个 OCSR 工具与 read_pdf_pages 使用本轮上传的附件编号。例如 read_pdf_pages(attachment=1, pages=[2]) 读取第一份附件的第二页。


### 可编辑矢量路径

draw_path 可使用 SVG 路径数据 d 代替 points。支持 M L H V Q T C S A Z 及相对坐标。每次调用绘制一个轮廓，三次曲线和圆弧转换成可编辑的二次曲线，转换后最多 128 个节点。复杂插画可按图层从底到顶拆成多个对象。闭合轮廓可指定 fill 和 gradient_end，分别代表左侧和右侧颜色。ChemDraw 中显示起点纯色。

```json
{"d":"M0 20 Q20 -10 40 20 T80 20 L80 50 H0 Z","color":"#273A56","fill":"#BDEBFF","gradient_end":"#A88AEF"}
```
