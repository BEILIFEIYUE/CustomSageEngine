# glTF / GLB 模型

引擎现在可以直接读取 glTF 2.0 的 `.gltf` 和 `.glb`，不需要先转换成 W3D。原有 W3D 资源管理器和红警 3 的 W3DContainer/W3DMesh 加载分支保留；只有带 `.gltf` 或 `.glb` 扩展名的模型名进入新加载器。

## 构建与运行

沿用仓库的 xmake / Visual Studio 2022 构建方式，依赖准备见 `SETUP.md`。

```powershell
xmake build z_customsageengine
xmake build gltf_viewer
```

输出在 `build/xmake/EngineCore`。模型查看器使用游戏自身的 Vulkan 后端和同一套 glTF 绘制代码：

```powershell
.\build\xmake\EngineCore\gltf_viewer.exe C:\Models\unit.glb
.\build\xmake\EngineCore\gltf_viewer.exe C:\Models\unit.gltf --clip Walk
```

关闭窗口或按 Esc 退出。`--time 0.5 --frames 3 --hidden --capture screenshot.bmp` 可用于固定姿态的显卡验证。

红警 3 模式：

```powershell
.\tools\gltf\run.ps1 -GamePath 'D:\Games\Red Alert 3'
.\tools\gltf\run.ps1 -GamePath 'D:\Games\Red Alert 3' -Model 'D:\Models\unit.glb' -Animation Walk
```

`-Model` 使用现有的游戏内模型预览区域。完整场景仍使用原版红警 3 的资源。启动脚本将存档、日志和临时数据放在仓库的 `build` 下；也可直接设置 `CSE_USER_DATA_DIR` 后运行引擎。

## 在物体上使用

将模型放在当前游戏基础数据目录，例如 `Art/Models/unit.glb`，在物体的绘制模块中填写完整扩展名：

```ini
Draw = RA3ModelDraw ModuleTag_Draw
  Model = Art/Models/unit.glb
  IdleAnimation = Idle
  MoveAnimation = Walk
End
```

动画名称来自文件内的 animation.name；未命名动画使用 `animation_0` 等名称。这里的独立模型模式不填写 `GameObject`；填写它会使用原版资产定义的状态组。

将军的 WW3D 资源管理器同样接受 `Create_Render_Obj("Art/W3D/unit.glb")`，支持克隆、缩放、包围盒和节点骨骼查询。该入口默认循环第一段内嵌动画；传统外部 HAnim 动画资源与 glTF 内嵌动画没有通用重定向关系。

可用自有 GLB 生成独立的红警 3 场景示例，不修改原版安装目录或默认 RA3Base：

```powershell
python tools/gltf/create_game_demo.py D:\Models\unit.glb build\gltf-demo --scale 20 --interactive
.\tools\gltf\run.ps1 -GamePath 'D:\Games\Red Alert 3' -BasePath "$PWD\build\gltf-demo" -Scenario "$PWD\build\gltf-demo\gltf_demo.scenario"
```

## 支持范围

- glTF 2.0 JSON + 外部 `.bin`、内嵌 data URI，以及 GLB 二进制文件；外部资源相对于模型文件读取。
- 三角形、三角条带和三角扇；8/16/32 位索引、交错与稀疏访问器、顶点色、两套 UV。
- 场景节点层级、TRS/矩阵、非等比缩放、右手 Y 向上到引擎 Z 向上的转换：`(x,y,z) → (x,-z,y)`。一个 glTF 单位对应一个引擎单位；游戏单位尺寸通常需要额外缩放。
- PNG/JPEG 贴图；基础色、金属度/粗糙度、法线、遮蔽与自发光贴图；OPAQUE/MASK/BLEND、双面材质。
- `KHR_materials_unlit`、`KHR_texture_transform`、`KHR_mesh_quantization`、`KHR_materials_emissive_strength`。
- CPU 蒙皮，每顶点最多 8 个影响；形变目标；节点、骨骼和形变动画；STEP、LINEAR、CUBICSPLINE 插值。
- 红警 3 实例的独立姿态、地图主方向光、透明度、隐藏部件、投影阴影与选择轮廓的绘制入口。

当前实现是模型基础支持，不是完整 glTF 扩展集。Draco、meshopt、KTX2/Basis、WebP、透明折射和其他未支持的必需扩展会明确报错。贴图当前上传单层图像；没有环境光照贴图（IBL）、材质变体和摄像机/灯光导入。透明部分按实例内节点距离排序，不解决所有相交透明面的排序。

原版 W3D 专用的阵营染色、FX 着色器替换、纹理替换和外部动画重定向不会自动应用到 glTF 材质。glTF 动画自身正常插值，当前不混合两个动画片段之间的切换。蒙皮在 CPU 上计算，大量高面数实例需要后续性能优化。原有 W3D/W3X 的这些行为保持原实现。

## 验证与代码位置

```powershell
python tools/gltf/generate_fixtures.py build/gltf-fixtures
xmake build gltf_test
.\build\xmake\EngineCore\gltf_test.exe build/gltf-fixtures
xmake build ww3d_model_test
.\build\xmake\EngineCore\ww3d_model_test.exe build/gltf-fixtures/skin.glb EngineCore/Tools/W3DView/Res/Light.w3d
```

- `EngineCore/Libraries/Source/WWVegas/WW3D2/gltf`：读取、动画、蒙皮、材质绘制与 WW3D 适配。
- `RA3Render` / `RA3ModelDraw`：游戏内实例与模型预览入口。
- `Dependencies/cgltf`：MIT 授权的 cgltf 1.15，保留上游源码、版本与许可。
- `scripts/win64/gen_gltf_shaders.py`：重新生成已提交的 SPIR-V 头文件。普通构建不需要安装着色器编译器；重新生成时传 `--compiler <glslang.exe>`。

图像解码沿用仓库的 stb_image。测试模型生成器生成自有小模型，不依赖网络或商业游戏模型。
