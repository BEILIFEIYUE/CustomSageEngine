# ra3shaders：把红警3的 D3D9 着色器转成 Vulkan SPIR-V

RA3 的着色器是 D3D9 Effect 文件（`.fx`）：Shader Model 2/3 的 HLSL，再加上 Effect 框架的语法（texture/sampler_state 声明、注解、着色器数组、technique/pass）。DXC 和 glslang 都不认这些写法，所以要先转换。

源文件在 SDK 的 `CnC_Modding_Support\Red Alert 3\Shaders`（89 个 `.fx`，19 个 `.fxh`）。转换只在开发时离线做一次，结果放进仓库，游戏构建不需要 DXC。

## 用法

需要能输出 SPIR-V 的 DXC：用微软 GitHub 发布的版本或 Vulkan SDK 里的版本。Windows SDK 自带的 dxc 不行，它没有 SPIR-V 输出。

```bash
SH=".../CnC_Modding_Support/Red Alert 3/Shaders"
python tools/ra3shaders/fx2spirv.py "$SH/ObjectsAllied.fx" ... --include "$SH" --out build/ra3fx --dxc dxc.exe
python tools/ra3shaders/pack_effects.py build/ra3fx ObjectsAllied ... --techniques Default \
       --out EngineCore/GameEngineDevice/Source/W3DDevice/GameClient/RA3/RA3EffectData.cpp
```

`Effect:TechA,TechB` 表示这个 Effect 只保留列出的 technique，不用 `--techniques`。

`fx2spirv.py` 为每个 Effect 输出转换后的 HLSL、SPIR-V 和一份 JSON 说明。`pack_effects.py` 把选中的 Effect 打包成引擎用的 C++ 数据。数据结构见 `RA3EffectData.h`。

目前打包的 Effect（原版 45 个 + CustomSageEngine 1 个，只保留高画质的 technique：`Default`、地形的 `TerrainTile` / `Cliff` / `Road` / `Scorch`、贴花的 `Alpha` / `Add` / `Multiply`，以及画阴影贴图的 `_CreateShadowMap`（R3.10））：

- 单位和建筑：ObjectsAllied、ObjectsAlliedTread、ObjectsSoviet、ObjectsJapan、ObjectsGeneric、Infantry、BuildingsAllied/Soviet/Japan/Generic、BuildingsGenericDamageFill、DefaultW3D、BasicW3D；
- 地图：Terrain、ObjectsTerrain、ObjectsRoads、Tree、TreeSway、Ocean、RiverWater、Decal、NormalMapped、ObjectsGenericLightmap。
- 粒子（R3.9）：GpuParticle、GpuParticleDistort、GPUParticleLit（只有 `Default_M`）、GpuParticleXY、GpuParticlePerpendicularBottom、GpuParticlePerpendicularCenter。
- 光束和曳光弹（R5.3）：Laser（`LaserDraw` 的材质）、Tracer（只有 `Additive`、`Alpha`，`TracerModelDraw` 用）。
- 海浪（R3.12）：OceanDisplacement（只有 `StaticDisplacement`、`BlurU`、`BlurV`：每帧生成海面的位移贴图）。
- （R10.15）模型上的特殊效果：FXLightning（幻影坦克的力场球、磁暴的电光）、Lightning、MuzzleFlash（只有 `Additive`、`Multiply`：直升机的旋翼）、InfantryRadiation（辐射的光团）；属性修正的 `Shader` 换上的（ShaderOverrides.xml）：ObjectsFrozen、ObjectsFactionFrozen、InfantryFrozen、BuildingsGenericFrozen、BuildingsFactionFrozen（冻住）、ObjectsIronCurtain（铁幕）、ObjectsChronoRift、InfantryChronoRift（时空裂缝）、ObjectsTesla。

生成的 .cpp 约 11.4 MB，其中 SPIR-V 3.5 MB（R10.15）。后期等 Effect 用到时再打包。

```bash
E="ObjectsAllied ObjectsAlliedTread ObjectsSoviet ObjectsJapan ObjectsGeneric Infantry BuildingsAllied BuildingsSoviet \
   BuildingsJapan BuildingsGeneric DefaultW3D BasicW3D Terrain ObjectsTerrain ObjectsRoads Tree TreeSway Ocean RiverWater \
   BuildingsGenericDamageFill Decal CustomSageEngineUnderwater NormalMapped ObjectsGenericLightmap \
   GpuParticle GpuParticleDistort GPUParticleLit:Default_M GpuParticleXY GpuParticlePerpendicularBottom GpuParticlePerpendicularCenter \
   Laser Tracer:Additive,Alpha OceanDisplacement:StaticDisplacement,BlurU,BlurV \
   FXLightning Lightning MuzzleFlash:Additive,Multiply InfantryRadiation ObjectsFrozen ObjectsFactionFrozen InfantryFrozen \
   BuildingsGenericFrozen BuildingsFactionFrozen ObjectsIronCurtain ObjectsChronoRift InfantryChronoRift ObjectsTesla"
python tools/ra3shaders/pack_effects.py build/ra3fx $E --techniques Default TerrainTile Cliff Road Scorch Alpha Add Multiply Tint Caustics _CreateShadowMap \
       --out EngineCore/GameEngineDevice/Source/W3DDevice/GameClient/RA3/RA3EffectData.cpp
```

在 Linux 上可以用 Windows 版 DXC 加 wine（路径参数映射成 `Z:`）；生成时用的是 DXC 1.8.2403。

### 后来加的 Effect（V3，`RA3EffectDataMore.cpp`）

原来的 46 个不重新生成（Linux 版 DXC 1.8.2403 编出的 SPIR-V 和原来的只差变量声明的顺序，功能相同，但不必让它们全变）。后来要的放在另一个文件里，表名 `effectsMore`；引擎找红警 3 的 Effect 时先找这张表：

```bash
python tools/ra3shaders/fx2spirv.py "$SH/FXProtonCollider.fx" "$SH/Trail.fx" "$SH/GPUParticleOceanDisplacement.fx" \
       "$SH/GPUParticleDistortion.fx" "$SH/PostFX_Distortion.fx" tools/ra3shaders/customsage/CustomSageEngineWaveParticles.fx \
       "$SH/UnderwaterDeferred.fx" "$SH/PostFX_LinearDepth.fx" "$SH/LineRenderers.fx" "$SH/SwarmParticle.fx" \
       "$SH/BuildingsJapanBuildup.fx" "$SH/BasicW3DHolographic.fx" --include "$SH" \
       --out build/ra3fx --dxc dxc
python tools/ra3shaders/pack_effects.py build/ra3fx FXProtonCollider Trail GPUParticleOceanDisplacement:Default_M \
       GPUParticleDistortion:Default PostFX_Distortion:Default,Default_M CustomSageEngineWaveParticles \
       UnderwaterDeferred:Tint,Caustics,Caustics_U PostFX_LinearDepth:LinearDepth \
       LineRenderers:Alpha,Additive,AdditiveAlphaTest,AlphaTest,Multiplicative,AdditiveNoDepthTest,AlphaNoDepthTest \
       SwarmParticle:Default BuildingsJapanBuildup:Default,_CreateShadowMap BasicW3DHolographic:Default --table More \
       --game "the Red Alert 3 (more: after R10.15)" --out EngineCore/GameEngineDevice/Source/W3DDevice/GameClient/RA3/RA3EffectDataMore.cpp
```

- FXProtonCollider：质子对撞机的光柱模型（模型粒子 `FXAlliedProtonColliderHit01`–`06`）。
- Trail：拖尾（TRAIL、STREAK 粒子）。
- GPUParticleOceanDisplacement：画进海面位移的 GPU 粒子（船停着时的波纹）。
- GPUParticleDistortion、PostFX_Distortion：扭曲（电厂的热气、质子对撞机的冲击）。
- UnderwaterDeferred、PostFX_LinearDepth：水下的深度色调和焦散，按原版的做法画在整个画面上（差距表"下一步 2"）。后端把场景的深度缓冲拷进一张浮点贴图（`VK8_CopySceneDepth`），PostFX_LinearDepth 把它换成视空间深度，UnderwaterDeferred 由它还原每个像素的世界坐标。原来只画地形的 CustomSageEngineUnderwater 留作退路（深度读不了时，或 `CSE_RA3_UNDERWATER=terrain`）。
- LineRenderers：闪电（磁暴的 `STREAK` 系统，画法 `Lightning`；IDA 第七轮 7.9）。按系统的 `Shader` 选 technique，`ADDITIVE_ALPHA_TEST` 是它给闪电用的（贴图按 `FXDistortionFractal` 扰动、随 Time 滚动）。原版传进来的是视空间坐标，只乘 `Projection`；我们传世界坐标，`Projection` 设成整个视图投影。
- BuildingsJapanBuildup、BasicW3DHolographic（2026-10-30，test5）：帝国建筑展开时的材质（模型状态 `STRUCTURE_UNPACKING`、`SOLD` 的 `Material`）。主模型画成绿色全息（BasicW3DHolographic，贴图 `FXJapanBuildMask`），另一个绘制模块的同一个模型按建造动画（`MATCH_UNPACKING`）每根骨骼的可见度逐块显出（BuildingsJapanBuildup：顶点色 alpha × 骨骼可见度作遮罩，`clip` 掉未显出的部分，边缘加绿光）。两个加在表尾，前面 10 个的数据不变。
- SwarmParticle：纳米蜂群（`SWARM` 系统；IDA 第七轮 7.8）。引擎给它 `View`、`ViewInverse`、`WorldViewProjection`、`OpaqueSpeed`、`TransparentSpeed`、`SpeedStretchAmount`。
- CustomSageEngineWaveParticles（`customsageengine/`）：尾迹的波粒子。原版 `OceanDisplacement.fx` 的 RenderWaveParticles 把每个波粒子画成一个点；Vulkan 的点要着色器写点的大小，转换来的着色器没写，所以由引擎算好位置画成小方块。IDA 第七轮以后，点照原版的规则发射、分裂、删除（`RA3Particles.cpp` 的 `emitWaveCircle`、`updateWavePoints`），每个点画成一个贴图像素大小的方块。

DXC 可以用 Linux 版（GitHub 发布的 `linux_dxc_2024_03_07.x86_64.tar.gz`，`LD_LIBRARY_PATH` 指向它的 `lib`）。没有 sampler 的 Effect，`pack_effects.py` 写空指针（C++ 不允许长度为 0 的数组）。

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

## CustomSageEngine 自己写的 Effect（`customsageengine/`）

和原版一起转换、一起打包，用到原版的头文件（`--include` 指向游戏的 Shaders 目录）：

- `CustomSageEngineUnderwater.fx`（R3.5/R3.6）：原版的水下效果（`UnderwaterDeferred.fx`：按深度变暗、焦散）是读深度贴图的全屏处理；这里改为把水下的地形格子再画一遍，用的是原版的同一组函数（`CommonUnderwater.fxh`）。technique `Tint`（相乘）和 `Caustics`（相加）。

打包时把它加进 Effect 列表，technique 列表加上 `Tint Caustics`。

## 现状

- 89 个 `.fx` 全部编译通过（R3.4）。后来补上的写法：
  - 编译期传入的 sampler 参数（地形 `PS_Default(..., SAMPLER(BaseSamplerClamped), ...)`）：入口里改成调用对应的取样器函数；
  - 着色器数组下标里的结构体成员（粒子 `Draw.ShaderType`、`Fog.IsEnabled`）和向量分量（`SourceTextureSize.x`），各当作一个变量枚举（整数成员取 0–5，尺寸取 2 的幂）；
  - 下标表达式里的 `clamp`；
  - `f(void)` 形式的参数表；
  - 静态常量初始值里调用的函数（`fixup(...)`）不再当成死代码删掉。
- 立方体贴图由引擎绑定（R3.3）；3D 贴图（后期的颜色查找表）还不支持。

## 其他 SAGE 游戏（2026-10-22）

同一个转换器也能转换 CC3、凯恩之怒、起义时刻、CC4 的 `.fx`（源码来自 `CnC_Modding_Support` 的 `Tiberium Wars`、`Kanes Wrath`、`Uprising`、`Tiberian Twilight` 的 `Shaders` 目录，`--include` 指向各自的目录）：

| 游戏 | `.fx` | 通过 |
|---|---|---|
| 红警 3 | 89 | 89 |
| CC3 | 59 | 59 |
| 凯恩之怒 | 61 | 61 |
| 起义时刻 | 95 | 95 |
| CC4 | 125 | 125 |

为此补上的写法（红警 3 用不到这些写法，补完后红警 3 的 89 个 Effect 转换结果——HLSL、SPIR-V、JSON 共 3278 个文件——和改动前逐字节相同）：

- **没有 `RegisterMap.fxh`**（CC3、凯恩之怒）：按空处理，全部参数从 256 起排；
- **uniform 参数的默认值**（CC3 `Terrain.fx`：`uniform bool isTextureAtlasEnabled = false`）：编译时没传的参数用默认值；参数个数恰好相等的函数优先；
- **`tex1D`**（CC3 `postfx.fx` 的景深）：一维贴图按高度 1 的二维贴图绑定；只有用到 `tex1D` 的 Effect 才加这段前置代码；
- **汇编着色器**（CC3、凯恩之怒的 `ps_1_1`，只出现在低画质备用 technique 里，如 `Default_L`、`_Default_L`）：不转换，technique 在 JSON 里标 `"unsupported": "asm"`，`pack_effects.py` 跳过；
- **用 `NORMAL` / `TANGENT` / `BINORMAL` 传阶段间变量**（CC4 地形的深度法线 pass）：location 20–23 / 24–25 / 26–27，排在 TEXCOORD 0–15、COLOR 16–17、FOG 18 之后；
- CC3 的 `WaterShader.FX` 扩展名是大写，脚本要一起列出。

"编译通过"只说明能生成 SPIR-V。

### 打包进引擎（多游戏接入 0.6）

CC3、凯恩之怒、CC4 各打包一份：`EngineCore/GameEngineDevice/Source/W3DDevice/GameClient/RA3/Sage{CC3,KW,CC4}EffectData.cpp`，表名是 `effectsCC3` / `effectCountCC3` 这样。网格的 Effect 由 `RA3Render` 按当前游戏取（起义时刻用红警 3 的）；引擎自己画的地形、水面、粒子、光束（`EffectDraw`）在每个游戏里都用红警 3 的 Effect，它们设的是红警 3 的参数。

- 收哪些 Effect：这个游戏的网格用到的全部 Effect，CC3 24 个、凯恩之怒 25 个、CC4 31 个。清单用 `stream_test` 的 `MESHCHECK=1` 列（每个 Effect 有几个网格）；CC3 / 凯恩之怒要加上 `ALSO=data\static_l.manifest,data\worldbuilder.manifest`，地图物体（`NormalMapped`、`Tree` 这类）的网格在 worldbuilder 流里。CC4 地图自带的网格（`CNC4_Tree`、`CNC4_Terrain_Object`、`ObjectsTerrain`）是截图时日志里 "is not converted" 查出来的。
- 收哪些 technique：网格写明的（`MuzzleFlash` 的 `Additive_M`、`Tiberium` 的 `Default_U`），加上 `Default` 和 `_CreateShadowMap`。网格写的低画质 `_Default_L` 这类按 `Default` 画。
- CC4 物体的 Effect 有 17–19 个贴图采样器，程序的上限（`vk8_core.h` 的 `VK8_MAX_PROGRAM_SAMPLERS`）因此从 16 改为 32。

```
python tools/ra3shaders/pack_effects.py <CC3 的转换输出> --table CC3 --game "the Command & Conquer 3" \
    --out EngineCore/GameEngineDevice/Source/W3DDevice/GameClient/RA3/SageCC3EffectData.cpp \
    AlienShield:Default_M BasicW3D:Default,_CreateShadowMap DefaultW3D:Default,_CreateShadowMap DefaultW3DNoFogNoCloud:Default DistortingObject:Default_M Infantry:Default,_CreateShadowMap MuzzleFlash:Additive_M,Multiply_M NormalMapped:Default,Default_U,_CreateShadowMap NormalMapped_spec:Default Normal_env2:Default ObjectsAlien:Default,_CreateShadowMap ObjectsAlienBuildup:Default,_CreateShadowMap ObjectsAlienIonHull:Default,_CreateShadowMap ObjectsGDI:Default,_CreateShadowMap ObjectsGeneric:Default,_CreateShadowMap ObjectsGenericEnvMap:Default,_CreateShadowMap ObjectsNOD:Default,_CreateShadowMap PhaseMask:Default Phong:Default ShieldDistortion:Default_M Simple:Default Tiberium:Default_U,_CreateShadowMap Tree:Default,_CreateShadowMap WaterShader:Default
python tools/ra3shaders/pack_effects.py <凯恩之怒的转换输出> --table KW --game "the Kane's Wrath" \
    --out EngineCore/GameEngineDevice/Source/W3DDevice/GameClient/RA3/SageKWEffectData.cpp \
    AlienShield:Default_M BasicW3D:Default,_CreateShadowMap DefaultW3D:Default,_CreateShadowMap DefaultW3DNoFogNoCloud:Default DistortingObject:Default_M FXGlobe:Default Infantry:Default,_CreateShadowMap MuzzleFlash:Additive_M,Multiply_M,MultiplyAlpha_M NormalMapped:Default,Default_U,_CreateShadowMap NormalMapped_spec:Default ObjectsAlien:Default,_CreateShadowMap ObjectsAlienBuildup:Default,_CreateShadowMap ObjectsAlienIonHull:Default,_CreateShadowMap ObjectsGDI:Default,_CreateShadowMap ObjectsGDI2:Default,_CreateShadowMap ObjectsGeneric:Default,_CreateShadowMap ObjectsGenericEnvMap:Default,_CreateShadowMap ObjectsNOD:Default,_CreateShadowMap PhaseMask:Default Phong:Default ShieldDistortion:Default_M Simple:Default Tiberium:Default_U,_CreateShadowMap Tree:Default,_CreateShadowMap WaterShader:Default
python tools/ra3shaders/pack_effects.py <CC4 的转换输出> --table CC4 --game "the Tiberian Twilight" \
    --out EngineCore/GameEngineDevice/Source/W3DDevice/GameClient/RA3/SageCC4EffectData.cpp \
    BasicW3D:Default,_CreateShadowMap CNC4_Burrowing:Default,_CreateShadowMap CNC4_Debris_Fadeoff:Default CNC4_DeployZone:SpawnZoneEffect CNC4_Object:Default,_CreateShadowMap CNC4_Object_GDI:Default,_CreateShadowMap CNC4_Object_GDI_Infantry:Default,_CreateShadowMap CNC4_Object_GDI_MirrorPlating:Default,_CreateShadowMap CNC4_Object_GDI_ProceduralDamage:Default,_CreateShadowMap CNC4_Object_NOD:Default,_CreateShadowMap CNC4_Object_NOD_Infantry:Default,_CreateShadowMap CNC4_Object_NOD_ProceduralDamage:Default,_CreateShadowMap CNC4_Object_ProceduralDamage:Default,_CreateShadowMap CNC4_Object_Tread_GDI:Default,_CreateShadowMap CNC4_Object_Tread_NOD:Default,_CreateShadowMap CNC4_Terrain_Object:Default,_CreateShadowMap CNC4_Tree:Default,_CreateShadowMap CNC4_UpgradeCrate:Default,_CreateShadowMap CNC4_VFX:Default,_CreateShadowMap DefaultW3D:Default,_CreateShadowMap Defaultw3dNoFogNoCloud:Default DistortingObject:Default_M FXLightning:Default FXProtonCollider:Default infantryhuman:Default,_CreateShadowMap MuzzleFlash:Additive ObjectsAllied:Default,_CreateShadowMap ObjectsGeneric:Default,_CreateShadowMap ObjectsHuman:Default,_CreateShadowMap ObjectsTerrain:Default,_CreateShadowMap Ocean:Default
```

引擎绑定的参数，和红警 3 不同的（`RA3Render.cpp`）：

| 游戏 | 参数 |
|---|---|
| CC3、凯恩之怒 | `Sas.NumShadows`、`Sas.Shadow[0]`（整个 `ShadowSetup` 结构）、语义为 `Ambient` 的环境光、`WW3D.NumRecolorColors`、`Terrain.Shroud.ObjectShroudStatus`（有迷雾贴图时为 2，由着色器逐像素查）、`WW3D.AlienPulseFactor`（`4 (sin(2 Time) + 1.5)`，它们自己预览用的公式）；有骨骼权重的网格每个顶点两根骨骼 |
| CC4 | `Sas.AmbientLight`、`Sas.DirectionalLight_<n>_Color` / `_Direction`、`WW3D.RecolorSecondaryColor[0]`（先和阵营色相同） |

其余用各 Effect 的默认值：雾 `WW3D.Fog` 关闭；CC4 的部署区、闪烁、隐形、软阴影参数等。

**回归检查**：改转换器之前，先用旧转换器转换红警 3 的全部 `.fx`（加 `customsageengine/` 的），对所有输出文件算 md5；改完后再转换一遍逐个比较。必须用同一个 DXC：Linux 版和 Windows 版 DXC 1.8.2403 生成的 SPIR-V 内容相同，但有 220 个着色器的变量声明顺序不同。
