# installer/store — 微软商店提交材料

这些文件都供 Partner Center 提交使用，不是运行时代码。完整操作流程见 [docs/STORE_PUBLISH.md](../../docs/STORE_PUBLISH.md)。

| 文件 | 用途 | 贴到哪里 |
| --- | --- | --- |
| [AppxManifest.xml](AppxManifest.xml) | MSIX 清单模板（身份 / 能力 / 文件关联 / COM 服务器） | 不直接提交，由 tools/package_store.py 渲染进包 |
| [PRIVACY.md](PRIVACY.md) | 中英隐私声明源文件 | 发布到公开 HTTPS 页面，地址填进「属性 → 隐私政策 URL」 |
| [../../docs/privacy.html](../../docs/privacy.html) | 可直接部署的隐私声明页面 | GitHub Pages 等静态托管 |
| [CERTIFICATION-NOTES.md](CERTIFICATION-NOTES.md) | 受限能力理由 + 认证说明（含 OLE 测试矩阵 T1–T7） | 「提交选项 → 受限能力」与「认证说明」 |
| [LISTING.zh-CN.md](LISTING.zh-CN.md) | 中文商店文案、截图清单、年龄分级答案 | 「商店列表」与「年龄分级」 |
| [LISTING.en-US.md](LISTING.en-US.md) | 英文商店文案（同上） | 同上 |

## 打包命令

    python tools/package_store.py ^
      --release "D:/Release" ^
      --output  "D:/Store/MoleculeStudio-0.9.7.0-x64.msix" ^
      --name "Partner Center 的 Package/Identity/Name" ^
      --publisher "CN=..., O=..., C=CN" ^
      --publisher-display-name "发布者显示名" ^
      --version "0.9.7.0.0"

需要 Windows SDK 的 makeappx.exe、Python 3.10+ 与 Pillow，以及同版本的四个发布 ZIP。
加 --dry-run 可以在没装 SDK 的机器上检查暂存内容与渲染后的清单。
脚本还会校验 MANIFEST-组件.json 里的 SHA-256、剔除自更新器与用户配置、把
chemistry_backend.ini 改成相对 Python 路径、生成 25 张商店图标。

## 清单里的两个受限能力

| 能力 | 为什么需要 | 审核风险 |
| --- | --- | --- |
| runFullTrust | 原生 Win32 + Direct3D 11 + 随包 Python 与本地识别模型，必须以 mediumIL 运行 | 低（桌面打包应用的标准做法） |

## 必须保持同步的身份值

清单里的 COM 登记必须与 [studio/ole_embed.hpp](../../studio/ole_embed.hpp) 一致，改一处就要改另一处：

- CLSID C000BC8C-8C39-4722-B93C-D40D3319E7B5（kDocClsid）
- ProgID MoleculeStudio.Document.1（kProgId）与 MoleculeStudio.Document（kProgIdVerInd）
- 服务器启动参数 -Embedding

打包时会过滤已知的 PyTorch 扩展开发文件与 AI 回归脚本。第三方许可证和对应源码归档随包提供。需要复用旧版组件 ZIP 并替换主程序时，用 `--app-exe` 指向已验证的目标版本主程序。`--stage-dir` 接受空目录并保留暂存内容。

完整版可加 `--share-ocsr-python`，逐文件校验 Core 和 OCSR 的 CPython 基础运行时一致后合并解释器。该选项需要用 `--app-exe` 指向支持共享解释器的新版构建，构建目录内应有配套的 OCSR Python 启动脚本。OCSR 的识别依赖、模型、第三方许可仍随包提供。

合并 Core 与 OCSR 的商店包会检查 OCSR 服务是否支持共用 `torch_cpu.dll`，并且只在两份 DLL 的大小和 SHA-256 均相同时使用 Core 副本。独立 OCSR 插件随包提供自己的 DLL。

`--trim-reviewed-sources` 仅适用于已核对的 Core 运行时。它校验归档和二进制后移除 OPSIN 2.9.0 的 MIT 源码归档及历史 OpenCV 5.0.0 归档，更新包内源码清单，并保留许可证、OPSIN Maven 构建资料以及依赖组件的对应源码。独立组件 ZIP 保留原有源码清单。Lite 使用同一打包路径，也可启用这一选项。

使用 CSP5q 的完整包和 Lite 包可加 `--trim-nmr-runtime`。该选项检查随包的化学解释器、CPU Torch 和三种 CSP5q 权重，再移除核磁目录内的第二份 Torch 和旧 CSP5 权重。
