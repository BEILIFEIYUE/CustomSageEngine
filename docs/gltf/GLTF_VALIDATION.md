# 本地验证记录

日期：2026-11-06。Windows x64，Visual Studio 2022，xmake 3.1.2，Intel UHD Graphics。

源码基点：`e5b91425882d352848fdbecba7214bf765d18a22`；工作分支：`feature/gltf-models`。原始游戏资源来自本机红警 3，语言 `chinese_t`，以只读方式使用。基线程序只包含本机构建修复和运行数据目录配置，不包含 glTF 集成。

| 验证 | 结果 |
|---|---|
| 完整引擎与模型查看器构建 | 通过 |
| glTF/GLB 加载、坐标、缩放、稀疏数据、骨骼、形变、插值及错误处理 | 44 项通过 |
| 显卡绘制 | 8 组通过，均有可见像素并保存截图 |
| 法线贴图：文件切线与推导切线 | 平面测试中像素差为 0 |
| 动画人物的两个姿态 | 截图像素确实改变 |
| WW3D 资源管理器加载、克隆、缩放及绘制 glTF | 通过；人物 4672 三角形、23 个引擎骨骼（含根节点） |
| 同一 WW3D 资源管理器继续读取原生 W3D | `Light.w3d`，84 三角形，通过 |
| 原版红警 3 场景与 glTF 模型预览同时运行 | 2 项场景断言通过 |
| glTF 作为实际场景物体，与原版坦克同场显示 | 2 项场景断言通过 |
| 交付启动脚本实际启动场景并等待退出 | 退出码 0；2 项断言通过 |
| 海军场景回归 | 修改前后均为 12 项通过，0 失败 |

海军场景的逻辑校验值：

| 帧 | 基线 | 新版本 |
|---|---|---|
| 0 | `1BE6AEBE` | `1BE6AEBE` |
| 100 | `896964FB` | `896964FB` |
| 200 | `C36842CA` | `C36842CA` |
| 300 | `6C5D48A3` | `6C5D48A3` |

上述结果覆盖本次模型功能及所列回归场景，不代表完成了游戏全部功能或全部 glTF 扩展的兼容认证。支持范围与限制见 [GLTF.md](GLTF.md)。

小型测试模型由 `tools/gltf/generate_fixtures.py` 生成。额外验证使用 Khronos glTF Sample Assets 中的 [BoxTextured](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/BoxTextured) 和 [CesiumMan](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/CesiumMan)，模型由 Cesium 提供，采用 CC BY 4.0；其标志另有商标说明。下载版本、文件摘要和许可说明保存在本机验证资料中，未加入引擎源码。法线处理依据 [glTF 2.0 规范](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html)。

本机完整日志、截图、命令、依赖下载记录和交付摘要位于仓库外的 `../evidence/customsageengine/`。关键记录为 `delivery_manifest.json`、`gltf-unit-tests.log`、`gltf_gpu_results.json`、`gltf_pixel_checks.json`、`ww3d-gltf-render.log`、`naval_crc_comparison.json` 和 `launcher-verification.json`。
