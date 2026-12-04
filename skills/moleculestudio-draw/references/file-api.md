# Core 文件绘图接口

`draw.py --app 安装目录 --input drawing.json --output drawing.cdxml [--overwrite]`

简单绘图格式支持 `molecules`、`texts`、`arrows` 三个数组，均可省略但至少有一个对象。未知字段报错。

- molecules：每项 `smiles` 或 `name` 二选一；`name` 为 OPSIN 支持的英文名称，不做网络检索；可选 `x`、`y`（分子几何中心，默认 100,100）、`label`（下方普通文字）。每分子 1–400 原子，最多 100 个分子。不同分子不会自动避让，按返回 bounds 调整。
- texts：`text` 必填，`x`、`y` 为基线位置，默认 100,100；`size` 默认 10，范围 4–96 pt。
- arrows：`x`、`y` 起点，`x2`、`y2` 终点，全部必填；可选 bend（弧高/弦长，-2 到 2，默认 0；正值在屏幕顺时针法线一侧）、fishhook（单电子，默认 false）、head（箭头长度 1–24 pt）、width（线宽 0.1–12 pt，默认 0.6）。机理箭头是原生可编辑对象。文件接口按指定弧度绘制，不自动避障。
- 坐标为有限数值，范围 ±200000；默认键长 30 pt。此简写格式仅生成新文件；需要颜色、上下标或编辑旧文档时使用下文的 tools 计划，不要静默忽略这些需求。

例如用户明确给出乙醇与乙醛 SMILES 后，可以生成：
```json
{
  "molecules": [
    {"smiles": "CCO", "x": 110, "y": 110, "label": "Ethanol"},
    {"smiles": "CC=O", "x": 330, "y": 110, "label": "Acetaldehyde"}
  ],
  "arrows": [{"x": 180, "y": 110, "x2": 260, "y2": 110}],
  "texts": [{"text": "[O]", "x": 205, "y": 90}]
}
```
成功：退出码 0，stdout JSON 含 output、molecules、bounds。失败：非零退出码，stderr JSON 含 error；不写入不完整的 CDXML。
输出可在 MoleculeStudio 中打开并继续编辑。文件生成不是反应正确性校验；例子只是排版演示，不含实验条件。

## r51 原生工具计划

顶层使用 `tools` 数组时，每项是 `{"tool":"函数名","args":{...}}`。支持结构、试剂库、电子标记、机理箭头、协同推演、过渡态和催化循环。完整参数见 AI_TOOL_REFERENCE.json。工具调用按顺序执行，原生检查通过后输出可编辑 CDXML。源文件用 `--source initial.cdxml`，新建文档时省略。先执行 `draw.py --app 安装目录 --inspect --source initial.cdxml` 读取当前引用。处理后续步骤时再次检查上一步输出。跨文件时重新读取引用。

以下示例从空白页生成亲核取代的箭头和产物。new:1 的子引用来自本例 CBr 的结构记录，其他结构应先查询实际引用。

```json
{
  "tools": [
    {
      "tool": "draw_smiles",
      "args": {
        "smiles": "CBr",
        "x": 55,
        "y": 50
      }
    },
    {
      "tool": "add_mechanism_reagent",
      "args": {
        "role": "nucleophile",
        "x": 15,
        "y": 50
      }
    },
    {
      "tool": "draw_mechanism_step",
      "args": {
        "moves": [
          {
            "source": "new:2",
            "target": "new:1/atom:10"
          },
          {
            "source": "new:1/bond:1000",
            "target": "new:1/atom:11"
          }
        ]
      }
    }
  ]
}
```

## 多步机理排版（r52）

使用 `tools` 调用 `draw_scheme`，每步给出 `reactants`、`products` 和可选的 `electron_moves`。`draw_smiles` 的 `smiles` 参数和 `draw_scheme` 的反应物、产物都接受裸 SMILES，也可以显式加上 `smiles:` 前缀。电子端点格式为“反应物序号:原子序号”或“反应物序号:原子序号-原子序号”，序号从 1 开始。独立的 [H] 原子可参与转移。以羟离子和溴甲烷为例，两支箭头可以这样写：

```json
{"reactants":["smiles:[OH-]","smiles:CBr"],"products":["smiles:CO","smiles:[Br-]"],"electron_moves":[{"source":"1:1","target":"2:1"},{"source":"2:1-2","target":"2:2"}]}
```

经典羧酸型 Mitsunobu 酯化可用一个离线工具调用，生成四行可编辑机理。其他反应可在反应物 SMILES 上使用原子映射号，在电子箭头端点用 `1:@7` 或 `2:@3-@4` 引用。

```json
{"tools":[{"tool":"draw_mitsunobu","args":{"alcohol":"CC(O)C","acid":"CC(=O)O"}}]}
```

## 当前桌面版的扩展接口

| 目标 | 调用方式 |
|---|---|
| 发现参数 | `--catalog` 返回工具名，`--catalog 关键词` 返回匹配函数的 JSON Schema。 |
| 已打开的画布 | `--windows` 找窗口，`--window 编号 --inspect` 读对象和 revision，再用 `--window 编号 --revision 版本 --input 计划.json` 提交。用户可以在桌面按 Ctrl+Z 撤销整个批次。 |
| 原生工具 | `--native-tools` 按安装版本枚举。用 `native_gesture`，或通过单批 gestures 在同一会话连续执行选择、绘制、擦除。点击用一个点，拖动用两个以上点。修饰键 Shift=1、Ctrl=2、Alt=4、Space=8，可以相加。 |
| 文档化学操作 | `clean_structure`、`clean_structure_3d`、`expand_abbreviations`、`structure_to_format`、`inspect_stereochemistry`、`predict_properties`、`predict_nmr`。以文件为作用域；单分子分析请提供单分子文件。物性压力单位为 kPa。 |
| 可编辑表格 | `write_table` 的 cells 是二维字符串数组。创建时可指定 x、y、cell_width、cell_height；编辑时给 table 引用和从 1 开始的 row、column。 |
| 视觉核对 | `render_preview` 支持按尺寸或 dpi 将整页写出 PNG。可重复传入 `--attachment 文件`，用于 read_pdf_pages、detect_structure_regions、recognize_regions 等。附件编号从 1 开始。候选修订与识别须在同一会话。 |

文件操作与高层绘图可以混合。整理、原生手势等文件工具会先提交前面的暂存动作，再从最新文件继续。跨阶段重新查询对象引用。同一原生手势数组可保留选区；分开执行的文件计划会重新打开文件。绘图批次完全成功后才发布输出。只查询时可省略 --output。

文件接口坐标是从 CDXML 页面左上角起算的 pt，x 向右、y 向下。下例生成原生键，接着放置一个环。

```json
{"gestures":[{"command":"chooseBondTool_Solid","points":[{"x":0,"y":0},{"x":30,"y":0}]},{"command":"chooseRingTool_Benzene","points":[{"x":90,"y":0}]}]}
```

实时画布支持高层工具批次，也支持单独提交原生 gestures 批次。实时原生绘图在临时文档中完成，成功后一次应用。新版窗口才能接收实时调用。用 --window 编号 --catalog 查询当前模式的函数。已有文档正在输入文字时先完成该次编辑。PNG 预览、整理、核磁和格式转换在文件模式使用。
结构透视调用 tilt_structure，target 为 molecule 引用、selection 或 document，yaw/pitch 用度。质量碎裂使用原生 chooseFragmentTool_MassFragmentation，路径跨过明确指定要切断的键。程序处理用户给定的切割位置。
### 查询结构与反应图

set_structure_query 接受 --inspect 返回的 atom 引用。mode=atom_map 时 value 为 0–999（0 清除映射），free_sites 为 0–15。alternative_group 作用于一个原子，templates 使用 list_query_templates 返回的模板 ID，name 可省略。absolute、racemic、relative 给定一组原子和标记的 x、y。重新读取图时可核对 atom_map、free_sites、alternative_group 和 stereo_flag。替代基团、自由位点与映射属于查询属性。立体标记同时创建可见文字，并保存对应原子的关联。

正向合成示意图使用 draw_reaction 的 forward 箭头。逆合成示意图把目标结构放在左边，前体放在右边，arrow 设为 retrosynthetic。给出要画的两侧结构；这两个入口只排版图中指定的反应。模板工具先 search_drawing_templates，再按返回 ID 调用 draw_library_template。

## DeepSeek Harness、ZCode 与其他本地 MCP 客户端

在安装目录的 `skills/moleculestudio-draw/scripts` 运行 `powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\connect-mcp.ps1 -Copy`，把生成的 JSON 合并到客户端的 MCP 服务配置，再重新加载服务。请完整保留 command 和 args 的三项及其顺序。Windows 接入器先验证 RDKit 和 OpenCV，再将启动脚本写入用户目录。商店版按包版本在用户目录准备完整化学运行时，首次接入或升级后首次连接可能需要稍等。重新连接时，启动脚本会查找同一商店包的当前版本，或本机 Programs 目录中最新的四段版本号桌面安装。连接超时后可先运行一次接入命令，等待复制完成再连接。各版本的包外副本位于 `%LOCALAPPDATA%\MoleculeStudio\MCP\runtimes`。自定义目录搬迁后，请从新位置重新生成配置。首次建立 MCP 环境需要 Windows Python 启动器（Python 3.10 以上）或 uv，以及下载 SDK 的网络连接。已有 MCP 环境可用 `-Python '该环境的 python.exe 完整路径'`。客户端需要支持本地 stdio；使用不同配置格式的客户端填写相同的 command 和 args。

- 用 `draw(calls, source, output, overwrite, request_id)` 批量绘图。常用的 draw_scheme、draw_smiles、lookup_compound、inspect_document、render_preview、export_document 等也可直接调用。catalog 可查全部操作。首次调用超过约 6 秒会返回 running 和 job_id；用 job_status(job_id, wait_seconds=10) 查询，直到 completed 或 failed。重试时复用 request_id 和相同参数。任务回执保存七天。
- 文件坐标以 CDXML 页面左上角为原点，单位为 pt，x 向右、y 向下。draw_scheme 的 x 是第一列布局区左边，y 是组顶部；省略 y 才自动接在已有内容下面。draw 回执中的 document.bounds 是保存文件的根 BoundingBox，page_bounds 是页面边界。内容超出页面时回执附 warnings。全文 inspect_document.bounds 使用 CDXML 包围盒；筛选结果、分组和 layout_bounds 用于布局估算。实时画布使用本轮插入点。
- inspect_file 默认返回尺寸、包围盒和对象计数；detail 设为 full 返回对象快照。inspect_document 用 limit（1–150）及 offset 分页。new:N、product:new:N 和 target=created 用于当前暂存阶段；文件操作会提交阶段。跨批次先读取文件，再用当前 molecule:N、text:N 等引用。
- 预览可传 width、height 得到准确像素数，图形等比居中，留白为白色。只传一边时按纸张比例补齐另一边；也可单独传 dpi。传绝对 path 直接写 PNG 并返回路径。省略 path 时兼容返回 results[0].url。完成一次绘图后，同一 MCP 连接可以省略 source 预览最近返回的输出；重启连接或同时处理多份文档时显式传 source。
- export_document 的 path 支持 .svg、.pdf、.png。SVG 和 PDF 保留纸张物理尺寸与矢量路径；嵌入的外部 EMF 图片需要使用 PNG。输出文件默认防止误覆盖，确认替换时给 overwrite=true。CLI 写 CDXML 对应 --overwrite，可与 --source 指向同一份文件。
- 同一批次只执行多个 lookup_compound 时逐项返回 ok 或 error。当前连接保留最近成功查询的化合物供后续步骤按 CID 或相同 SMILES 接续；自定义标签优先使用 reactant_labels、product_labels。

### 曲线、附件与原子引用

用 `draw_curve` 传入起点及成对的控制点、终点。用 `edit_curve` 指定已有路径的 `target` 和新的点列。两者支持颜色、线宽、虚线和闭合填充。

MCP 的 `draw.attachments` 接受有序的本地图片和 PDF 绝对路径。后续调用中的 `attachment: 1` 表示第一项。先用 `detect_structure_regions` 获取区域，再将返回的归一化 `crop` 矩形交给 `recognize_regions`。

`draw_smiles` 和 `draw_compound` 的 `bond_length` 单位为 pt。同一计划内可用 `new:1/atom#1` 指第一个新建对象中的第一个原子，键使用 `new:1/bond#1`。序号按创建顺序从 1 起算。


### MCP 工具目录

`tools/list` 列出本机可直接调用的顶级工具。`catalog(scope="batch")` 给出可用于 `draw.calls` 的操作，`catalog(scope="direct")` 给出顶级调用参数。可附加 `keyword` 查询名称和说明。关键词搜索的每条结果都用 `batch` 和 `direct` 标明可用入口。直接工具 `trace_image` 接受本地图片路径与新的绝对 CDXML 输出路径，随后可用 `inspect_file` 审查结果。
