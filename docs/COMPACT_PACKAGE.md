# Windows 便携包精简记录

2026-12-22 在 1.1.15.0 完整版上验证。原包与新包单独保存。MiB 按 1,048,576 字节计，解压大小为 ZIP 目录中的文件长度总和，不含文件系统分配开销。

| 项目 | 原包 | 精简包 |
|---|---:|---:|
| ZIP 字节 | 1,036,510,981 | 890,059,112 |
| 解压字节 | 2,025,171,278 | 1,799,819,225 |
| 文件数，含清单 | 21,308 | 17,980 |
| SHA-256 | ace21e91a3571f94e96d347e8e8c59f827bc6032d2176a2206fab6ef65d9d548 | 7fc4cf0499d22c8502138133b1a7c31dc84d7b5a9935216cbc8c22aef8a8709e |

## 取舍与范围

- 旧包的 chemistry_backend.ini 指向内置 Python 3.10。chemistry_open.py 将 nmr-ml-site 追加到搜索路径末尾。实际使用主环境的 SciPy 1.13.1、scikit-learn 1.7.2 和 Torch 2.5.1+cpu。旧目录仍留有 CPython 3.12 的原生扩展。按扩展后缀和主环境标记排除旧 SciPy、sklearn、PyArrow，以及主环境已有的部分重复包。PyArrow 的 3.12 扩展不能由内置解释器加载，CSP5 桌面接口使用 predict_mols。独立 Parquet 批处理脚本和外部自定义 Python 环境未测试。
- 去掉部分编译用导入库和 AI 回归样例。新增规则防止符号归档、对象文件误入安装包。原 ZIP 没有这些符号归档，不能把开发目录大小计入下载节省量。
- 原清单排除 3,330 项。更新日用版主程序及 ocsr_geometry.py，新增与之匹配的 OcsrGeometry.dll 和 ocsr_native.py。保留其余文件原始内容，包括六个核磁权重、CAS 数据库、Java、OPSIN、AI 启动脚本、许可与配套源码。重新生成 Core 清单。使用标准 ZIP Deflate 级别 6，压缩率改善和减少文件共同贡献下载体积降幅。
- 只处理已审核的 Windows 目录布局。换 Python 版本、改变加载顺序或加入其他前端后，重新核查依赖并跑对照测试。请解压至新目录，覆盖旧版会留下旧文件。

## 复现

在仓库根目录运行，使用 Python 3.12。准备同版的可信便携包、匹配的构建目录和新的输出文件名。不要把日常使用过的目录整包上传。

    python tools/test_runtime_payload.py
    python tools/repack_portable.py --compact OLD.zip out/Studio-1.1.15.0-ui/MoleculeStudio.exe NEW.zip
    python tools/check_compact_runtime.py OLD/MoleculeStudio NEW/MoleculeStudio
    NEW/MoleculeStudio/chemistry_python/python.exe -E -s -B -X utf8 studio/tools/test_ocsr_native.py NEW/MoleculeStudio
    python studio/tools/check_interaction.py NEW/MoleculeStudio/MoleculeStudio.exe --extended

两包运行时对照以乙醇做命名回读，并比较 CCF 的 1H、13C、19F 预测输出。此次三项输出逐字节一致。精简包全部清单文件的字节数和 SHA-256 已核对，原生识别与 Python 实现比对、扩展交互检查通过。组件包、离线安装器和商店暂存逻辑用小型样例验证，未构建正式安装器或 MSIX。未做全部分子的穷举验证。
