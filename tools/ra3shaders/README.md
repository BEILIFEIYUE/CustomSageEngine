# ra3shaders：把红警3的 D3D9 着色器转成 Vulkan SPIR-V

RA3 的着色器是 D3D9 Effect 文件（`.fx`）：Shader Model 2/3 的 HLSL，再加上 Effect 框架的语法（texture/sampler_state 声明、注解、着色器数组、technique/pass）。DXC 和 glslang 都不认这些写法，所以要先转换。

源文件在 SDK 的 `CnC_Modding_Support\Red Alert 3\Shaders`（89 个 `.fx`，19 个 `.fxh`）。转换只在开发时离线做一次，结果放进仓库，游戏构建不需要 DXC。

## 用法

需要能输出 SPIR-V 的 DXC：用微软 GitHub 发布的版本或 Vulkan SDK 里的版本。Windows SDK 自带的 dxc 不行，它没有 SPIR-V 输出。

```bash
SH=".../CnC_Modding_Support/Red Alert 3/Shaders"
python tools/ra3shaders/fx2spirv.py "$SH/ObjectsAllied.fx" ... --include "$SH" --out build/ra3fx --dxc dxc.exe
python tools/ra3shaders/pack_effects.py build/ra3fx ObjectsAllied ... --techniques Default \
       --out Core/GameEngineDevice/Source/W3DDevice/GameClient/RA3/RA3EffectData.cpp
```

`Effect:TechA,TechB` 表示这个 Effect 只保留列出的 technique，不用 `--techniques`。

`fx2spirv.py` 为每个 Effect 输出转换后的 HLSL、SPIR-V 和一份 JSON 说明。`pack_effects.py` 把选中的 Effect 打包成引擎用的 C++ 数据。数据结构见 `RA3EffectData.h`。

目前打包的 Effect（原版 32 个 + OpenCNC 1 个，只保留高画质的 technique：`Default`、地形的 `TerrainTile` / `Cliff` / `Road` / `Scorch`、贴花的 `Alpha` / `Add` / `Multiply`，以及画阴影贴图的 `_CreateShadowMap`（R3.10））：

- 单位和建筑：ObjectsAllied、ObjectsAlliedTread、ObjectsSoviet、ObjectsJapan、ObjectsGeneric、Infantry、BuildingsAllied/Soviet/Japan/Generic、BuildingsGenericDamageFill、DefaultW3D、BasicW3D；
- 地图：Terrain、ObjectsTerrain、ObjectsRoads、Tree、TreeSway、Ocean、RiverWater、Decal、NormalMapped、ObjectsGenericLightmap。
- 粒子（R3.9）：GpuParticle、GpuParticleDistort、GPUParticleLit（只有 `Default_M`）、GpuParticleXY、GpuParticlePerpendicularBottom、GpuParticlePerpendicularCenter。
- 光束和曳光弹（R5.3）：Laser（`LaserDraw` 的材质）、Tracer（只有 `Additive`、`Alpha`，`TracerModelDraw` 用）。
- 海浪（R3.12）：OceanDisplacement（只有 `StaticDisplacement`、`BlurU`、`BlurV`：每帧生成海面的位移贴图）。

生成的 .cpp 约 8.4 MB，其中 SPIR-V 2.5 MB。后期等 Effect 用到时再打包。

```bash
E="ObjectsAllied ObjectsAlliedTread ObjectsSoviet ObjectsJapan ObjectsGeneric Infantry BuildingsAllied BuildingsSoviet \
   BuildingsJapan BuildingsGeneric DefaultW3D BasicW3D Terrain ObjectsTerrain ObjectsRoads Tree TreeSway Ocean RiverWater \
   BuildingsGenericDamageFill Decal OpenCNCUnderwater NormalMapped ObjectsGenericLightmap \
   GpuParticle GpuParticleDistort GPUParticleLit:Default_M GpuParticleXY GpuParticlePerpendicularBottom GpuParticlePerpendicularCenter \
   Laser Tracer:Additive,Alpha OceanDisplacement:StaticDisplacement,BlurU,BlurV"
python tools/ra3shaders/pack_effects.py build/ra3fx $E --techniques Default TerrainTile Cliff Road Scorch Alpha Add Multiply Tint Caustics _CreateShadowMap \
       --out Core/GameEngineDevice/Source/W3DDevice/GameClient/RA3/RA3EffectData.cpp
```

在 Linux 上可以用 Windows 版 DXC 加 wine（路径参数映射成 `Z:`）；生成时用的是 DXC 1.8.2403。

## 转换做了什么

1. **预处理**：用 `dxc -P`，定义 `_WW3D_`（游戏里编译）、`EA_PLATFORM_WINDOWS` 和 `DISABLE_EXPRESSION_EVALUATORS`（渲染状态写成显式表达式，如 `AlphaBlendEnable = (BlendMode != 0)`，由引擎按当前参数计算）。
2. **解析顶层**：结构体、函数、全局参数、贴图/采样器、着色器数组、technique/pass。
3. **改写成现代 HLSL**：
   - **参数**：全部放进一个 float4 数组 `_c[]`（Vulkan 常量块，binding 0），布局与 D3D9 常量寄存器相同。`RegisterMap.fxh` 里显式指定的寄存器保留原编号，其余从 256 起往后排。每个入口先把寄存器复制到同名的 static 变量，原代码不用改。矩阵按 column_major 存放（每列一个寄存器）。`WorldBones` 这类 float4 数组直接改写成 `_c[基址 + i]`，不复制。
   - **采样器**：每个 sampler 变成一个 combined image sampler（binding 1 起）。`sampler2D`/`tex2D` 等用小结构体和辅助函数模拟。
   - **顶点输入和阶段间变量**：按 D3D9 语义分配固定 location（`POSITION0`=0、`NORMAL0`=2、`TEXCOORDn`=10+n……），所以任何顶点着色器都能接任何像素着色器。
   - **入口**：`compile vs_3_0 VS_H(1, 0)` 里的编译期参数由生成的 `_main` 传入。
   - **透明度测试**：D3D9 的 alpha test 在 Vulkan 里没有，改在像素着色器里 discard。保留寄存器的 x=开关、y=参考值、z=比较函数、w=1 时输出转回 gamma 空间（交换链不是 sRGB 时）。
   - **Y 轴**：D3D 的裁剪空间 Y 向上，编译时加 `-fvk-invert-y`。
   - **只编译入口用得到的函数**：FXC 忽略死代码里的错误（比如单骨骼时 `Position[1]` 越界），DXC 不会。
   - **`lit()`**：DXC 编 SPIR-V 时把高光项算成 `n·h × m`，正确的是 `pow(n·h, m)`。结果是所有带高光的表面（地形、单位）都发白。所以原代码里的 `lit` 改名为 `_lit`，由前置代码按 D3D 的定义实现（R3.5）。
4. **编译**：每个 pass 用到的着色器都编成 SPIR-V。
5. **JSON 说明**：渲染状态里的 static 常量已代入。参数（寄存器、SasBindAddress、默认值）、采样器（绑定和状态）、technique/pass（渲染状态，以及着色器数组怎么按 `NumJointsPerVertex`、`HasRecolorColors` 等参数选取，枚举成一张表）。

## OpenCNC 自己写的 Effect（`opencnc/`）

和原版一起转换、一起打包，用到原版的头文件（`--include` 指向游戏的 Shaders 目录）：

- `OpenCNCUnderwater.fx`（R3.5/R3.6）：原版的水下效果（`UnderwaterDeferred.fx`：按深度变暗、焦散）是读深度贴图的全屏处理；这里改为把水下的地形格子再画一遍，用的是原版的同一组函数（`CommonUnderwater.fxh`）。technique `Tint`（相乘）和 `Caustics`（相加）。

打包时把它加进 Effect 列表，technique 列表加上 `Tint Caustics`。

## 现状

- 89 个 `.fx` 全部编译通过（R3.4）。后来补上的写法：
  - 编译期传入的 sampler 参数（地形 `PS_Default(..., SAMPLER(BaseSamplerClamped), ...)`）：入口里改成调用对应的取样器函数；
  - 着色器数组下标里的结构体成员（粒子 `Draw.ShaderType`、`Fog.IsEnabled`）和向量分量（`SourceTextureSize.x`），各当作一个变量枚举（整数成员取 0–5，尺寸取 2 的幂）；
  - 下标表达式里的 `clamp`；
  - `f(void)` 形式的参数表；
  - 静态常量初始值里调用的函数（`fixup(...)`）不再当成死代码删掉。
- 立方体贴图由引擎绑定（R3.3）；3D 贴图（后期的颜色查找表）还不支持。
