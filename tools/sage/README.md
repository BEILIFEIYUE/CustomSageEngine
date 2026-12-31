# sage-dump：读取红警3（SAGE 引擎）的 .big 与资源流

为本项目将来支持 RA3 数据做的研究工具，纯 Python 3，不依赖第三方库，不参与游戏编译。

## 现在能做什么

| 功能 | 状态 |
|---|---|
| `.skudef` 解析 | 完成 |
| BIG4 / BIGF 档案：列出、解包 | 完成 |
| 资源流 manifest（版本 6）：资源列表、引用、校验 | 完成，文件大小逐字节吻合 |
| `.bin` / `.relo` / `.imp` 分段 | 完成 |
| 哈希（类型 ID、实例 ID、字段名） | 完成，与 SDK 的 `StringHashes.xml` 1565/1565 吻合 |
| 解码 Tokenized 类型（GameObject、WeaponTemplate、ArmorTemplate）为 XML | 完成 |
| 解码"Xml"组类型（LogicCommand、SpecialPower、OCL、FXList、粒子、音频、AI 等） | 完成：布局从 XSD 推导，并用重定位表逐个核对指针位置 |
| W3D 美术：W3DMesh、W3DAnimation、W3DHierarchy、W3DContainer、W3DCollisionBox 等 | 完成，可导出为 .w3x |
| Texture | 完成：导出原样的 .dds + 声明 XML |
| OnDemandTexture、Video、AudioFile | 完成（只有元数据，见下文） |
| `export`：按 manifest 记录的源文件路径重建整个 Mod 源码目录 | 完成 |
| RefPack 压缩的资源流（原版游戏的 static/global/audio） | 完成（`refpack.py`；补丁链接只在引擎代码里做） |

**验证**（`compare`，逐字段对照 Mod 源 XML）：

| 样本 | 资源 | 字段一致 | 不一致 / 缺失 |
|---|---|---|---|
| test3 | 41 个（非美术） | 2153 | 0 / 0 |
| test3 | 全部 498 个（含 201 个 W3DMesh、36 个动画、25 张贴图） | 2839822 | 3798 / 0 |
| RA3 Epic War 1.8 | 2190 个（非美术），34 种类型 | 92708 | 106 / 207（99.7%） |

test3 的 3798 处差异全部是动画帧：编译器对动画做了有损压缩（见下文），还原出的帧和源文件相差超过容差。网格、骨骼、碰撞盒、容器全部逐字段一致。

Epic War 剩下的差异基本来自源码本身：同一 id 在多个文件里定义、模块被覆盖或重复、引用了不存在的对象等，不是解码错误。

## 用法

```bash
python sage_dump.py big     test3_1.0.big                  # 列出档案内容
python sage_dump.py extract test3_1.0.big out              # 解包
python sage_dump.py assets  out/data/mod.manifest -v       # 资源列表
python sage_dump.py decode  out/data/mod.manifest GameObject:Nicky \
        --schemas "RA3 MODSDK-X/Schemas/xsd" --names StringHashes.xml
python sage_dump.py decode  out/data/mod.manifest all --schemas ... --out decoded/   # tokenized / xml / all
python sage_dump.py export  out/data/mod.manifest all --schemas ... --names StringHashes.xml --out rebuilt/
                                                            # 还原 Mod 源码：.xml、.w3x、.dds
python learn_enums.py compare.txt --schemas ...            # 从 compare 的差异里推断枚举起始值
python sage_dump.py compare out/data/mod.manifest --schemas ... --source "RA3 MODSDK-X/Mods/test3/data" \
        --names StringHashes.xml
```

- `--names`：XML 文件或文件夹，用来把哈希还原成名字（`StringHashes.xml`、SDK 的 `SageXml`、Mod 源码都可以）。查不到的名字输出为 `0x????????`。
- `compare`：逐字段对照 Mod 源 XML。源 XML 里的 `=$常量` 和 `xi:include` 无法对照，单独计数。全部一致时返回 0。

## 文件

| 文件 | 内容 |
|---|---|
| `sagehash.py` | SAGE 哈希（EA 改过的 SuperFastHash） |
| `sagefiles.py` | `.skudef`、BIG 档案、manifest、资源流 |
| `xsd.py` | 读取 SDK 的 XSD |
| `decode.py` | Tokenized 类型解码、简单值和枚举 |
| `xmldecode.py` | "Xml"组类型解码（从 XSD 推导结构布局） |
| `w3dmesh.py` | W3DMesh 的顶点缓冲（按声明字符串拆回 Vertices/Normals/TexCoords 等） |
| `w3danim.py` | W3DAnimation 运行时格式（Timecoded / 自适应 Delta）还原为逐帧通道 |
| `art.py` | Texture（DDS）与 AudioFile |
| `refpack.py` | RefPack 解压 |
| `stream_test.cpp` | 脱离引擎测试引擎里的加载代码（`SageAssetStream.cpp`、`SageAssetDatabase.cpp`、`SageW3D.cpp`、`SageTokenized.cpp`、`SageXmlView.cpp`、`SageObjectImport.cpp`、`SageApt.cpp`）。环境变量：`IMPORT=<GameObject>` 打印导入成引擎对象后的定义和略去的模块；`IMPORTDUMP=1` 全部单位的导入结果（`IMPORTSCIENCE=1`：当作引擎有全部科技，协议技能的那部分也走到），`FACTSDUMP=1` 全部单位、装甲、属性修正、老兵等级的数值（两版对照用）；`XMLDUMP=<文件>` 按当前游戏的布局表读出全部"Xml"组资源写成 XML（给 `xmlcheck.py check`）；`DUMPASSET=Type:Name,...` 把资源原样存成 `.asset`；`MESHCHECK=1` 把全部网格交给 `readMesh`，列出读不了的、顶点格式的种类和每个 Effect 有几个网格（0.6），`MODEL=W3DContainer:<名字>` 打印模型的骨架（父骨骼、位移、旋转）和每个子物体网格的顶点格式、Effect、材质常量，`MAPS=<文件夹>` 逐张载入地图自己的流（加 `SHADERS=1` 统计地图网格用到的 Effect）；`APT=<界面>[,...]` 打印界面的结构，`APT=all` 读全部界面并汇总，加 `APTOUT=<文件夹>` 时把每个界面的结构和文件写到那里（给 `apt.py check`）；`DRAWCHECK=all|<阵营>[,...]`（多游戏接入 1.1）每个有造价的物体（CC4 还有有指挥点的，3.1a）的模型要的东西：默认状态的模型、网格的 Effect、数据里没有的贴图、动画在不在、动画的骨架和模型的按骨骼名对不对得上（`ok by name` 引擎会放，`SKELETON` 不放），给 `drawcheck.py --offline`；`EVA=1`（多游戏接入 1.1）列出引擎拿到的全部 EVA 事件（EvaEvent 资源，CC3 / 凯恩之怒是 `data\ini\eva.ini`）：优先级、时间、按阵营的语音，语音在数据里找不到的标 `(missing)`。读散文件时 `GAME=uprising / cc3 / kw / cc4` 选游戏，`ALSO=<manifest>,...` 再叠加几个流 |
| `ra3map.py` | 地图文件（`.map`）：块树（`chunks`）、高度图、混合贴图（`blend`：各版本的平面，见下文"只装 CC3 也能启动"）、物体、水面；`scan2 <档案>...` 检查每张图的混合贴图都正好读到块尾 |
| `decode_raw.py` | 把 `DUMPASSET` 存下的资源解码成 XML（原版游戏的资源不用解包档案就能看） |
| `layout.py` | 打印"Xml"组类型的编译布局（每个字段的偏移），引擎按固定偏移读这类类型时用 |
| `gen_enums.py` | 从各游戏的 XSD 生成 `EngineCore/GameEngine/Include/Common/SageEnums.h`（KindOf、DamageType 等枚举名，每个游戏一套） |
| `gen_layout.py` | 从各游戏的 XSD 生成 `EngineCore/GameEngine/Include/Common/SageLayout.h`（引擎按固定偏移读的字段，每个游戏一栏） |
| `gen_xml_layout.py` | 从一个游戏的 XSD 生成它全部"Xml"组类型的编译布局表 `EngineCore/GameEngine/Source/Common/System/SageXmlLayout_<游戏>.inl`（`Sage::XmlView` 按字段名读，见下文"五个游戏的统一读取"） |
| `xmlcheck.py` | 引擎按布局表读出的每个"Xml"组资源（`stream_test` 的 `XMLDUMP`）和 `xmldecode.py` 逐个对照 |
| `unitcheck.py` | （多游戏接入 0.4）导入后的单位（`stream_test` 的 `IMPORTDUMP`）和 SDK 的原版 XML 对数值：血量、造价、建造时间、视野、速度、护甲、武器的射程 / 弹夹 / 伤害。`python unitcheck.py --xml "<SDK>/Tiberium Wars/Xml" --dump <IMPORTDUMP 的输出> --game cc3 [--cmp <离线测试的 cmp_cc3.txt>] [--known unitcheck_known.txt]`。对不上的分成"导入的问题"和"源数据说不清的"（数据是补丁后的版本、SDK 里有两份、值来自常量、`unitcheck_known.txt` 写明原因的）。引擎名字的前缀（0.5：红警 3 的物体不带、定义带 `RA3_`；CC3 / 凯恩之怒 / CC4 都带 `CC3_` / `KW_` / `CC4_`）按 `--game` 认 |
| `drawcheck.py` | （多游戏接入 1.1）`lineup` 场景（`tools/ra3/scenarios/cc3_all_*.txt`）带 `CSE_RA3_DRAWREPORT=1` 跑出的日志：每个摆出的物体画的是什么模型、第几个模型状态和动画状态，没画出来的原因（没有绘制模块、没有模型、从没画过），缺的 Effect，引擎没有的模型条件。`python drawcheck.py <日志>`。小队（1.3.1）自己不画，引擎在日志里写 `[ra3horde] <小队>: <n> members: <成员> x<数量>`，成员都画出来就算小队画出来了。不开游戏时：`python drawcheck.py --offline <stream_test DRAWCHECK=all 的输出> --effects <Sage<游戏>EffectData.cpp> [--xml <XMLDUMP 的输出> --bitflags EngineCore/GameEngine/Source/Common/BitFlags.cpp]`，汇总没有模型的物体（小队另算）、没打包的 Effect、数据里没有的贴图、数据里没有的动画、别的骨架做的动画，以及数据里有、引擎没有的模型条件 |
| `learn_enums.py` | 从对照差异推断枚举的起始值 |
| `compare.py` | 与源 XML 对照 |
| `sage_dump.py` | 命令行入口 |
| `apt.py`、`aptxml.py` | 界面影片（APT，R7.2）：读 `.apt`、`.const`、`.dat`、`.ru`，打印结构；和转换工具的 XML、EA 的 `.tac` 对照；和引擎读到的逐行对照（见下文"APT"） |
| `aptplay.py` | 界面影片的播放（R7.3）：和引擎同样的规则播放界面，列出画的东西，`apt.py layout` 用它和引擎的 `RA3_APT_DUMP` 逐项对照（见下文"APT 的播放和绘制"） |

## 格式要点

### BIG4
`"BIG4"` + 档案大小（u32 **小端**）+ 文件数（u32 大端）+ 表头结束位置（u32 大端）。之后每个文件一条：偏移、大小（u32 大端）、以 0 结尾的路径。

### 哈希
SuperFastHash 的 EA 变体，种子为字符串长度。参考实现见 OpenSAGE `AssetHash.cs`。
- 类型 ID、字段名：原样计算（区分大小写）。
- 实例 ID：先转小写。
- `StringHash` 类型的字段：原样计算。

### 资源流
- `.manifest`：0x30 字节文件头，每个资源 48 字节（类型 ID、实例 ID、类型哈希、实例哈希、引用偏移/数量、名字偏移、源文件名偏移、实例/重定位/导入数据大小、未知），之后是引用表（每项 8 字节：类型 ID、实例 ID）、引用的其他 manifest、资源名、源文件名。
- `.bin` / `.relo` / `.imp`：4 字节流校验和 + 各资源数据按 manifest 顺序拼接。
- `.relo`：每个资源一串"实例内需要修正的指针位置"，以 0xFFFFFFFF 结尾。

### 原版游戏的数据怎么拼起来
- **.skudef 链**：`RA3_<语言>_1.12.SkuDef` 先列 1.12 的档案，再 `add-config RA3_<语言>_1.11.SkuDef`，一直到 1.0（列出基础档案）。**先列出的档案优先**。Mod 的 .skudef 以 `mod-game 1.12` 开头，表示叠在游戏 1.12 之上。`set-exe`、`set-search-path` 与读数据无关。
- **压缩**：大的资源流（static、global、audio）的 .manifest/.bin/.relo/.imp 各自用 RefPack（`10 FB` 开头）压缩。未压缩的 manifest 以 `00` 开头，未压缩的 .bin/.relo/.imp 以流校验和开头，以此区分。
- **版本**：`data\static.version` 的内容是 `.12`，表示真正要加载的是 `data\static.12.manifest`。它依赖 `static.11.manifest`，依次往下，最老的补丁依赖原始的 `static.manifest`（这一步不再按 .version 跳转）。Mod 依赖的 `static.manifest` 则要跳到当前版本。
- **链接的资源**：补丁流列出全部资源，但只带这次补丁改过的那些的数据。其余条目大小为 0，数据取自更老版本里**实例哈希相同**的那一份（引用表、重定位表、导入表也一起取）。`static_l`、`mod_l` 这类低/中画质流同理。
- **cdata**：`data\static\cdata\9312b9ac.f8488ede.xxxxxxxx.xxxxxxxx.cdata` 这类文件，第一段是 OnDemandTexture 的类型 ID，应是按需加载贴图的外部数据；其余各段的含义还没核实，加载层暂不处理。
- 实测（RA3 1.12 + test3）：18 个流、35824 个资源、360 MB；154318 个条目链接到老版本，0 个找不到数据；71779 个引用只剩 13 个指向 Mod 自身缺失的 FX/命令。

### Tokenized 类型的实例
GameObject、WeaponTemplate、ArmorTemplate 这 3 种（XSD 中 `xas:typeGroup="Tokenized"`）自带字段表：

- **字段表**：每项 12 字节，依次是字段名哈希、字段类型哈希（C++ 类型名的哈希，如 `float_t`、`int32_t`、`size_t`、`SageTime`）、值在实例内的偏移。全 0 项结束。偏移为 0 表示未设置。
- **简单值**：
  - float。Angle 存弧度；Time 存秒；Percentage 存小数；Velocity 存"每逻辑帧"，即源值 ÷ 5。
  - int32、1 字节 bool、int32 枚举、位标志（32 位一组）。
  - 强引用 = 资源引用表的序号（从 1 开始）；弱引用和 StringHash = 名字的哈希。
  - 字符串 = {长度, 指针}。
- **复杂值**：偏移指向该类型自己的字段表。若该类型有基类型，前面先有 `[1][基类型哈希][基类型块指针]`。
- **列表**：先是一项 `Count`（类型 `size_t`，偏移指向数量），之后每个元素一项（字段哈希固定为 0xB151A0EB）。
- **多态值**（模块、choice）：`[种类][具体类型哈希][块指针]`。
- **按值存储的类型**（Color4、Vector3 等，XSD 中 `xas:byValue` 或 `VectorHack`/`ColorTag`）：直接内联，按属性顺序排列。

### "Xml"组类型的实例（普通 C 结构）
除上面 3 种以外的类型（XSD 中 `xas:typeGroup="Xml"`，以及它们引用的子类型）是按 XSD 生成的 C 结构，没有字段表，布局规则如下：

- **开头**：资源本身以 4 字节头开始（来自 `BaseAssetType`）。多态对象以具体类型名的哈希开始（4 字节），内联在数组里的多态类型这 4 字节为 0。
- **字段顺序**：从最上层基类型往下，每层先属性后子元素，按 XSD 顺序。然后每层内部按对齐**稳定排序**，大的在前，所以 bool/byte 都排到这一层的末尾。
- **大小**：
  - float、int、枚举、强引用（序号）、弱引用（哈希）都是 4 字节。
  - bool、byte 1 字节；位标志每 32 个值占 4 字节。
  - 字符串 {长度, 指针} 8 字节；简单值列表 {数量, 指针} 8 字节。
  - Color3/Color4（`ColorTag`）是一个 32 位 D3DCOLOR，字节顺序 B、G、R、A。
- **可选属性**（`use="optional"`）放在结构外，字段本身是指针（空 = 未设置）；带默认值（或 `xas:byValue`）的可选属性内联（五个游戏都是，见下文"格式规则"）。
- **子元素**：
  - 可重复（maxOccurs > 1）：{数量, 指向数组的指针}。
  - 只有一个 choice 的类型（模块等）：指针，指向的多态对象以类型哈希开头。
  - 可重复 choice 类型（nugget 列表等）：{数量, 指向"指针数组"的指针}，可选时再包一层指针（`xas:byValue` 时不包）。
  - 可选（minOccurs=0）：指针，除非标了 `xas:byValue`。
  - 必选：内联。
  - 带值的元素（`simpleContent`，如 `<Sound Weight="..">名字</Sound>`）：先存值，再存属性。
- **校验**：解码时记录读到的每个指针位置，和该资源的 `.relo` 重定位表比对。不一致会给出警告，这个检查能可靠地发现布局错误。

### 枚举的数值
XSD 只给名字，数值规则如下：
- 默认从 0 开始。
- 第一项是 `INVALID` 的从 -1 开始，所以 INVALID 永远不占位标志位。
- 有 `xas:forceValue` 的按它来，可以是数字，也可以是前面某项的名字。
- 例外写在 `decode.py` 的 `ENUM_FIRST`，都是对照编译结果得出的：
  - `DamageFXType`、`WeaponCategory`、`UnitCategory`、`TerrainScorchType` 从 -1 开始。
  - `BuildPlacementType`、`ArmorSetType` 和 3 个粒子系统枚举虽然第一项是 INVALID，但从 0 开始。

新样本里如果再出现枚举整体错一位，跑 `learn_enums.py` 就能找出该加的例外。游戏程序里没有这些枚举的名字表（IDA 导出的字符串里找不到），所以只能靠样本对照。

**XSD 的版本**：MODSDK-X 的 Schemas 在 `DamageFX`、`ObjectStatus` 里加了几项枚举，和 test3 的编译结果对不上。解码请用原版 SDK 的 XSD（`CnC_Modding_Support` 里的版本）。（R6.10（二））`ObjectStatusType` 第一项多出的 `HERO_INFANTRY` 已在 `decode.py` 的 `ENUM_SKIP` 里跳过（否则所有状态错一位，比如机场科技建筑的 `AIRBORNE_TARGET` 显示成 `NO_SPECIAL_ABILITY`），用 MODSDK-X 的 XSD 时状态名也对了；`DamageFX` 的仍然对不上。

### W3D 美术资源
W3D 类型（`xas:typeGroup="W3D"`）的布局规则和"Xml"组相同，另有几处特殊：

- **W3DMesh**：XSD 里的 Vertices、Normals、Tangents、Binormals、VertexColors、TexCoords、BoneInfluences 在编译后不再分开存放，而是换成一个指向 `VertexData` 的指针：
  `{顶点数, 步长, 指向顶点缓冲, 声明字符串长度, 指向声明字符串, 骨骼调色板数量, 指向调色板}`。
  声明字符串形如 `p0:00:3f32 n0:0C:3f32 c0:18:4u8n t0:1C:2f32 i0:24:4u8 w0:28:4u8n`：元素（p 位置、n 法线、g 切线、b 副法线、c 颜色、t 贴图坐标、i 骨骼序号、w 权重）+ 序号 : 偏移 : 格式。
  - 贴图坐标 V 被翻转（存的是 1-v）。
  - 顶点色是 R、G、B、A 顺序的字节。
  - 骨骼权重是字节（÷255）。
  - 骨骼序号经过调色板，调色板每项是 u16。
  - ShadeIndices 不保存。
- **W3DContainer** 里的子对象是"引用的 choice"：只占一个引用槽，引用目标的类型决定是哪一项。
- **W3DAnimation** 编译后实际是 `W3DAnimationRuntime`，通道有两种压缩：
  - **Timecoded**：每个关键帧是 u16 帧号（最高位 = 瞬移，不插值）+ 值；中间帧线性插值，四元数用球面插值（取较近的方向）。
  - **自适应 Delta**：和将军 `WW3D2/motchan.cpp` 相同的算法。滤波表是 16 个 10 的幂 + `1 - sin(90°·i/240)`。每 16 帧一个包（`1 + 16×位数/8` 字节），4 位或 8 位有符号增量，第 0 帧是初值。
  还原结果是每帧一个值的 ChannelScalar / ChannelQuaternion。压缩有损，编译器还会把变化很小的平移通道简化成一个关键帧，所以和原始 .w3x 不会逐帧相同，但播放效果一样。
- **Texture**：`[头][指向 DDS 的指针][DDS 大小]` + 完整 DDS 文件，导出时原样写出。File、OutputFormat、GenerateMipMaps 等是 `pipelineOnly`，不进游戏数据；导出时 File 写成 `<id>.dds`（与声明同目录），格式和 mipmap 从 DDS 文件头推回来，AllowAutomaticResize 无法还原。
- **OnDemandTexture**：游戏数据里只有 Type，图片本身不在资源流里。
- **AudioFile**：运行时是 `AudioFileInfo`（字幕字符串名、采样数、采样率、8 字节 EA 音频头），声音数据在单独的 .snd 文件里，源文件路径也不保存，导出时 File 写成 `AUDIO:<id>.wav` 占位。
- **Video**：普通"Xml"组类型，只有文件名、音量等元数据。

### APT（界面影片，R7.2）
红警 3 的每个界面是 `Apt.big`（和补丁档案）里的一个资源流 `data\aptui\<界面>.manifest`，有补丁的界面有 `.version` 和 `.12.manifest` 这样的新版本（引擎的 `AssetDatabase` 照常处理）：

| 资源 | 内容 |
|---|---|
| `AptAptData:<界面>_apt` | 影片（`.apt` 文件） |
| `AptConstData:<界面>_const` | 常量（`.const` 文件）：动作代码按序号取的字符串 |
| `AptDatData:<界面>_dat` | 图片在哪（`.dat` 文本）：`<图片>-><图集>` 在一张图集里；`<图片>=左 上 右 下` 有自己的贴图（`Texture:apt_<界面>_<图片>`，四个数是用到的部分） |
| `AptGeometryData:<界面>_<n>` | 一个形状的三角形和线（`.ru` 文本），n 是形状的 geometry |
| `Texture:apt_<界面>_<n>` | 图集和图片自己的贴图 |

前三种的实例是 12 字节的头（0、指向内容的指针、内容长度）加上原来的文件；几何是 16 字节的头（多一个 n）。原版 SDK 界面包里的 `.apt` 和游戏里最新版本的 172 个里有 170 个逐字节相同。

**`.const`**：`"Apt constant file\x1a"`，`+0x14` 影片记录在 `.apt` 里的偏移，`+0x18` 常量个数，`+0x1C` 常量表的偏移；每个常量 `{类型, 值}`，类型 1 是字符串（值是它在 `.const` 里的偏移）。

**`.apt`**：`"Apt Data:74\x1a"` 开头，之后全是 32 位小端的定长记录，指针是文件内的偏移，字符串以 0 结尾。每个"角色"（character）以 `{类型, 0x09876543}` 开头：

| 类型 | 记录（从 +8 起） |
|---|---|
| 9 影片（角色 0） | 帧数、帧表、0、角色数、角色偏移表（每项 4 字节，0 = 空槽：导入的角色）、舞台宽、高、每帧毫秒数、导入数、导入表（每项 16 字节：影片路径、名字、角色、0）、导出数、导出表（每项 8 字节：名字、角色）、0 |
| 5 影片剪辑 | 帧数、帧表、0 |
| 1 形状 | 边界 x0 y0 x1 y1（浮点）、geometry |
| 7 图片 | 图片号 |
| 2 文字框 | 边界、字体、对齐（0 左 1 右 2 中）、颜色、字高、只读、多行、换行、初始文字（`$KEY` 是游戏字符串）、变量名 |
| 3 字体 | 名字、字形数、字形表 |
| 4 按钮 | 菜单、边界、三角形数、顶点数、顶点表（x y 浮点）、三角形表（每个 3 个 u16）、记录数、记录表（每项 68 字节：状态、角色、深度、矩阵 6 个浮点、颜色乘数 4 个、颜色加数 4 个）、动作数、动作表（每项 8 字节：条件、代码） |
| 8 变形 | 起始形状、结束形状 |
| 6 声音、10 静态文字 | 游戏里各只有 1 个和 3 个，没读 |

帧表每项 8 字节：`{项数, 项指针表}`。帧里的项以类型开头：

| 类型 | 内容 |
|---|---|
| 1 动作 | 代码 |
| 2 帧标签 | 名字、标志、帧号 |
| 3 放置（64 字节） | 标志、深度、角色、矩阵 `m00 m01 m10 m11 tx ty`、颜色、未知、ratio（浮点）、实例名、遮罩深度、剪辑事件（`{个数, 表}`，每项 12 字节：事件、按键、代码） |
| 4 移除 | 深度 |
| 5 背景色 | 颜色 |
| 8 初始化动作 | 影片剪辑、代码 |

- 放置的标志就是 SWF PlaceObject2 的：1 移动、2 有角色、4 有矩阵、8 有颜色、16 有 ratio、32 有名字、64 有遮罩深度、128 有剪辑事件。
- 矩阵：`x' = m00·x + m10·y + tx`，`y' = m01·x + m11·y + ty`。
- 颜色都是 ARGB（`0xAARRGGBB`）。apt2xml 写 XML 时把这四个字节从高到低叫作 red green blue alpha（所以它的"red"是透明度），AptEditor 写的是真的 RGBA。
- 按钮记录的状态：1 弹起、2 悬停、4 按下、8 点击区；按钮动作的条件就是 SWF 的 BUTTONCONDACTION 位（1 进入、2 离开、4 按下、8 在按钮上松开……）。

**`.ru`**（每行一条）：`c` 开始一组；`s s:R:G:B:A` 纯色填充；`s tc:R:G:B:A:图片:m00:m01:m10:m11:tx:ty` 贴图填充（颜色相乘，矩阵把形状坐标变成贴图的像素坐标）；`s l:宽:R:G:B:A` 线；`t x1:y1:x2:y2:x3:y3` 三角形；`l x1:y1:x2:y2` 线段。

**对照**：
- `apt.py compare`：和社区转换工具写的 XML 逐字段对照。SDK 界面包里有两个：`ig_libHUD`（apt2xml）242 项、`TacticalHUDSelectionDetails`（AptEditor）11779 项，全部一致。
- `apt.py check`：引擎（`stream_test APT=all APTOUT=`）读到的 187 个界面，和 Python 再读一遍的结果逐行相同（结构、几何、图片）。
- 和 EA 工具写的 `.tac`（列出动作代码）对照：影片大小、帧数、帧率，哪些影片剪辑的哪些帧有代码、哪些放置有剪辑事件，按钮的事件，导出。172 个界面里 171 个一致；剩下的 `igm_pausemenu`，SDK 里的 `.apt` 本身就和游戏里的不是同一版。
- 导入：845 个，16 个找不到：都是从命令与征服 3 留下来的界面（`GameWindowGadgets`、`ShellContent`、`ShellButtons` 等），红警 3 的数据里没有。
- 贴图填充 1641 处，4 处找不到贴图：`skins`（同上）的 3 处，和 `tacticalhudcommoncommandbar` 的图片 151（游戏运行时才给的图）。

**动作代码**（帧的代码、剪辑事件、按钮动作）：EA 版本的 ActionScript 1/2 字节码。和 SWF 的 DoAction 不同，指令没有长度字段，长度由操作码决定：
- 小于 0x80 的指令只有 1 个字节（SWF 原有的，加上 EA 自己的一组：0x59 `pushzero`、0x5A `pushone`、0x70–0x76 压入 this/global/true/false/null/undefined 等）。
- 0x80 以上的指令参数是定长的；参数里的指针和 32 位数要先对齐到 4 字节（下表的 a），之后是参数：

| 操作码 | 指令 | 参数 |
|---|---|---|
| 0x81 | gotoFrame | a + 帧号（从 0 起） |
| 0x83 | getURL | a + 两个字符串指针 |
| 0x87、0x8B、0x8C、0xA1、0xA4–0xA6 | setRegister、setTarget、gotoLabel、压入字符串（几种） | a + 4 字节（寄存器号或字符串指针） |
| 0x88 | constants | a + 个数 + 指针（指向 u32 表：每项是 `.const` 的常量序号） |
| 0x99、0x9D | jmp、jnz | a + 32 位偏移（从下一条指令算起） |
| 0x9F | gotoFrame2 | a + 4 字节（最低位：跳过去后播放） |
| 0x9A | getURL2 | 无 |
| 0xA2、0xAE、0xAF、0xB0–0xB3、0xB5、0xB9 | 按常量序号压入（字节）、调用函数（几种）、pushbyte、pushregister | 1 字节 |
| 0xA3、0xB6 | 按常量序号压入（双字节）、pushshort | 2 字节 |
| 0xB4、0xB7 | pushfloat、pushlong | 4 字节（不对齐） |
| 0x8E | function2 | a + 名字、参数个数、寄存器数和标志、参数表、函数体长度、8 字节；函数体紧跟在后面 |
| 0x9B | function | a + 名字、参数个数、参数表、函数体长度、8 字节；函数体紧跟在后面 |

这张表和 EA 工具写的 `.tac` 对照过：172 个界面里有代码的 2893 帧逐条相同，16 帧不同（`.tac` 把几条合并的指令展开写了）。

### 命令与征服 3 的界面（R7.8 C1）

- 命令与征服 3 的界面是 EA 构建输出的散文件：每个界面一个目录，`<界面>.apt/.const/.dat/.tac`、`<界面>_geometry\*.ru`、`<界面>_textures\*.tga`、`art\Textures\apt_<界面>_N.tga` 图集；按钮图片在 `Art\images\PackedImages.xml` + TGA 图集页。格式和红警 3 相同。
- 红警 3 没用过的两条指令：`0x96 push`（对齐后两个 4 字节：个数、指针）、`0xA7 pushssm`（对齐后一个 4 字节：字符串）。按钮事件里 `keyPress` 的键码在第 9–15 位（SWF 的 CondKeyPress）。
- `python apt.py loose <目录>`：读目录下全部界面并和 `.tac` 对照。用户提供的 71 个界面：全部读出，1531 个几何全部解析，70 个有 `.tac` 的界面 1963 帧代码全部一致。

### 散文件界面的读取（R7.8 C2）

- `Library::addFolder(<目录>)`：找目录下所有 `<界面>.apt`（旁边要有 `.const`），按名字先于资源流里的同名界面使用；同名出现两次时取路径排序在前的。`Screen::loadFolder` 读 `.apt/.const/.dat`、`<界面>_geometry\<n>.ru`（跳过 `.ru.o`），`.dat` 用到的图集读 `art\Textures\apt_<界面>_<n>.tga`，转成 32 位 DDS 放进界面自己的 Texture 资源，绘制代码不用改。
- 引擎：环境变量 `CSE_APT_FOLDER=<目录>`（`-ra3apt`、`-ra3ui` 都能用）。路径里不要有中文（Windows 下按 ANSI 代码页传）。
- `stream_test`：`APTDIR=<目录>`；`APT=all` 时是目录里的全部界面。
- 结果（用户的 CC3 界面，71 个）：全部读出，几何 1531 个全部找到；引擎读到的和 `apt.py check` 再读一遍逐行相同；图集缺 6 处（`LoadScreen` 4 处没有图集文件，`TacticalHUDCommonCommandBar` 的 97 号是 `.jpg`）；导入找不到 54 个，来自不在这批文件里的 `libHUD`（30）、`MPGameSetup`（17）、`MenuFrameAndBg`（5）、`TOWContentLoader`（2）。红警 3 的 187 个界面读法不变（同样 0 处不同）。

### 凯恩之怒的界面（R7.8，2026-10-22）

- `Core\1.0\Apt.big`：155 个资源流（`data\aptui\<界面>.manifest`，其中 `aptincludeproxy` 只引用别的流，没有界面），布局和红警 3 一样，资源类型 `AptAptData`、`AptConstData`、`AptDatData`、`AptGeometryData`、`Texture`。
- 资源流清单是第 5 版：文件头和第 6 版相同，每个资源的条目 44 字节（少最后一个字段）。`sagefiles.py` 和引擎的 `SageAssetStream.cpp` 都支持（C2b）。
- 几何多一种样式 `s tw:...`（9 个界面，全局征服的 `MetaGame*` 和 `PhaseBar`）：和 `tc` 一样的贴图三角形，贴图重复（wrap）。`GeometryPart::wrap`，`apt.py` 的部件多一项 `wrap`，dump 里写 ` wrap`。**绘制还没用上**（还按 clamp 画）。
- `stream_test --big <归档> START=<先载入的流>`：不经过 `.skudef` 直接挂载归档，例：`START='data\aptui\aptlevel0.manifest' APT=all APTOUT=<目录> stream_test --big <凯恩之怒>/Core/1.0/Apt.big`。
- 引擎读凯恩之怒的 154 个界面：导入 319 个全部找到，几何全部找到；`apt.py check` 逐行相同。有 8 处贴图部件找不到图集（`.dat` 里没有这些图片，运行时才填，和红警 3 的 4 处同类）。
- `apt.py survey <解开的 Apt.big>`：154 个界面全部读出；3847 个几何全部找到；319 个导入全部找到；`.dat` 的 2411 张图片都有贴图（285 个 Texture，都是 32 位 DDS，和红警 3 同样的头）；6721 段动作代码 186165 条指令，只有一条不认识：`0x58`（`PhaseBar`），当作无参数指令后整段读到结尾，含义未定（上下文是压入一个值再比较）。凯恩之怒的包里没有 `.tac`，代码没法逐帧对照。

### APT 的播放和绘制（R7.3）
游戏里由 `GameClient/RA3Apt.cpp`（播放）和 `W3DDevice/GameClient/RA3/RA3AptRender.cpp`（用 Vulkan 画）做；`aptplay.py` 用 Python 按同样的规则再播放一遍，两边画出来的东西逐项对照。

- **播放**：按 SWF 的语义。每个放进来的影片剪辑有自己的时间轴，按影片的帧率走，到最后一帧回到第一帧；父时间轴先走，子剪辑后走。
  - 放置（PlaceObject2）：只有"有角色"是放新东西；"移动"加"有角色"是换掉角色，其余属性保留；只有"移动"是改属性。
  - 跳到某一帧：显示列表从第 0 帧重新建；同一深度放的还是同一个角色、而且是同一次放置（同一帧的放置标签，换角色的替换算原来那次）时，沿用原来的对象和时间轴。深度先被清空、后面又放进来的，和 Flash 一样是新的实例（R7.6）：选择信息的生命条第 0 帧放一个 load 事件隐藏的条，从第 1 帧起先移除再放一个新的，原来沿用了隐藏的那个，生命条一直看不见。
  - 帧代码：不执行。只跟着做它在最外层无条件地对时间轴做的事：`stop()`、`play()`，以及参数是常量的 `gotoAndStop` / `gotoAndPlay`（`Sage::Apt::frameControls`）；（R7.6）显示或隐藏时间轴上的某个剪辑（`child._visible = true / false`、`setProperty("child", 7, ...)`，名字是常量、直接在这条时间轴上的）。跳过去的帧的代码在这一帧之后接着处理。其余的事由 Lua 做（R7.4）。
  - 放置的 load 事件（R7.6）：最外层无条件地做 `this._visible = false`（`setProperty("", 7, false)`）的，放进来时就是隐藏的（`Sage::Apt::hidesItself`，`apt.py` 的 `hides_itself`）。战术界面的各个舞台、尺寸参考框都是这样，由游戏填进内容后再显示。其他事件代码同样不执行。
  - 放置的 construct 事件（R7.7，剪辑事件标志 0x40000）：组件的参数（`m_label = '$GUI:OK'`、`_type = 'RenderImage'` …，名字 = 常量）读成表（`Sage::Apt::constructParams`，Lua 的 `obj:params()`）；`_type` 是 `RenderImage` 且 `_imageMap` 不为空的剪辑自己显示那张游戏图片（主菜单的标志 `RA3_MainMenu3D_logo` 是按需加载的 `OnDemandTextureImage`，还没画）。`aptplay.py` 没跟着画这些图片，有它们的界面 `apt.py layout` 对照会有这几处不同。
  - 3D（R7.7）：剪辑的 `_xrotation`、`_yrotation`、`_z` 由脚本设（Lua 的 `obj.xrotation` …）：先平着画进一张图，再按透视放进窗口（`GameClient/RA3Apt.h`）。
  - 影片剪辑最多嵌套 32 层（防止数据里的循环）。
- **绘制**：
  - 舞台按比例缩放到窗口里，居中。
  - 形状：纯色和贴图三角形（贴图来自 `.dat` 指定的图集或图片自己的贴图，颜色相乘）、线（画成四边形）。
  - 颜色乘数沿显示列表往下乘。
  - 遮罩：有遮罩深度的放置，它上面到那个深度的东西只画在它里面（用模板缓冲，一层一层加）。
  - 按钮画"弹起"状态的记录。
  - 文字框画初始文字：`$KEY` 是游戏字符串（没有分类的键是界面的：`$TabMap` 即 `APT:TABMAP`），结尾的 `&Outline` / `&DropShadow` 画成带阴影的字。
  - 变形（morph）还没画：游戏里只有一个临时界面用到 2 个。
- **测试用的参数**：
  - `-ra3apt <界面>[@<帧号或帧标签>][,<界面>...]`：在窗口里显示这些界面；有 @ 时根时间轴跳到那里并停住。
  - `RA3_APT_DUMP=<n>`：第 n 次绘制时，把画的每一项写到 stderr（`[ra3apt] ...`）。
  - `RA3_APT_STEP=1`：每画一次，时间轴走一帧（不按时间）。
  - `RA3_APT_HIDE=<实例名>[,...]`：这些名字的实例不画（代替脚本做的隐藏，比如战术界面的 `shroud`）。
- **对照**：`apt.py layout <文件夹> <界面> <帧数> <宽> <高> [<引擎的 stderr>]`。没有 stderr 时列出 `aptplay.py` 播放这么多帧后画的东西；有 stderr 时逐项对照引擎的 `RA3_APT_DUMP`（要加 `RA3_APT_STEP=1`，第 n 次绘制对应播放 n − 1 帧）。坐标用 32 位浮点按引擎的顺序算，所以数字逐位相同。

## 起义时刻（2026-10-22）

起义时刻是独立游戏（`RA3EP1_<语言>_1.0.SkuDef`），资源流和红警 3 基本相同，差异见项目文档 `claude/起义时刻数据读取检查.md`。

**资源流第 7 版**：manifest 开头 8 字节 `00 00 00 00 07 00 00 01`（大端、linked、0、版本 7），之后和第 6 版相同（文件头共 0x34 字节，资源条目 48 字节）；`.bin` / `.relo` / `.imp` 在校验和之前多 4 字节标记 `00 00 BB BA` / `00 00 BE BA` / `00 00 B1 BA`。`sagefiles.py` 和引擎（`ManifestLayout`）都已支持。

**按游戏切换**：游戏由 SkuDef 决定（`gameOfSkuDef`），载入时 `Sage::selectGame`（`Common/SageGame.h`）。之后：
- 枚举名用当前游戏的表。起义时刻在 KindOf、ObjectStatus、DamageType、FireWeaponFlags、OCNuggetOption、声音槽（ThingTemplateSoundType）、ParalyzeEffectType、FactionType 中间插入了值，KindOf 和 ObjectStatus 各多一个字。
- 固定偏移用当前游戏的那一栏（AttributeModifier、SpecialPowerTemplate、ObjectFilter、RedAlertTemplate、PlayerTech、LocomotorTemplate 有差异）。
- 字段类型不同的（ExtraCrushLevels 的 ModelConditionMatch：红警 3 是枚举，起义时刻是标志位）按字段表里的类型哈希读（`TokenObject::fieldType`）。

重新生成两个头文件（五个游戏各一栏，见下一节）：

```
python gen_enums.py  --schemas "<RA3 SDK>/Schemas" --uprising-schemas "<Uprising>/Schemas" --cc3-schemas "<Tiberium Wars>/Schemas" \
                     --kw-schemas "<Kanes Wrath>/Schemas" --cc4-schemas "<Tiberian Twilight>/Schemas" --out EngineCore/GameEngine/Include/Common/SageEnums.h
python gen_layout.py （参数同上） --out EngineCore/GameEngine/Include/Common/SageLayout.h
```

XSD 用 `C:\personal\ModBaseDataforClaude\CnC_Modding_Support-main` 里各游戏的 `Schemas`。用红警 3 的 XSD 生成的表和原来的 `SageEnums.h` 逐项相同；起义时刻的 XSD 解码起义时刻全部单位、武器、装甲，和源 XML 对照一致率 99.7%。

`stream_test --game <起义时刻目录>` 会按 SkuDef 选游戏；读散文件时用环境变量 `GAME=uprising`。

## 五个游戏的统一读取（多游戏接入 0.3，2026-10-24）

`Common/SageGame.h` 的 `Game` 有五个：红警 3、起义时刻、命令与征服 3（`TiberiumWars`）、凯恩之怒、泰伯利亚的黄昏（CC4，`TiberianTwilight`）。`SageEnums.h`、`SageLayout.h` 每个游戏一栏；某个游戏没有的枚举是空表。

**格式规则**（`decode.rule`）：CC3 / 凯恩之怒（第 5 版 manifest）用 `RULES_V5` 全部，CC4 用 `RULES_CC4`，红警 3 / 起义时刻用 `RULES_RA3`。红警 3 那几条是这次用全部"Xml"组资源的重定位表查出来的：可选带默认值的属性内联（AITargetingHeuristic、UpgradeTemplate）、pipeline 专用的元素不编译（MissionTemplate）、多态根类型写 0（起义时刻的 PlayerPowerButtonTemplate）、多态列表可以按值存（起义时刻的 UIConfigList）、`anyURI` 是字符串、PathMusicMap 内嵌整个文件。这些都不影响 Tokenized 类型，已生成的红警 3 枚举表、偏移表、AI 布局表逐字节不变。

**引用**：第 5 版的引用槽存 0 起的序号（只有 `.imp` 列出的槽是引用，其余为 0）。引擎载入时（`AssetStream::parse`、`fetch`）把它们加 1，之后所有读的代码都按 1 起处理。

**布局表**：`gen_xml_layout.py --game ra3 / uprising / cc3 / kw / cc4` 给每个游戏生成全部"Xml"组类型的布局表（红警 3、起义时刻、CC4 不含 3 个 Tokenized 类型）。`Sage::structLayout()` 是当前游戏的表（`SageXmlLayouts.cpp`）。规则都在表里：多态根类型的选项类型哈希为 0；多态列表带声明类型，数组不是指针槽时按值读。

**统一接口**：`TokenObject::root(asset)` 在当前游戏的布局表有这个资源的类型时给出结构体视图（`XmlView`），否则是 Tokenized 字段表。两种的值存法相同（数、标志字、1 起的引用序号、{长度, 偏移} 字符串），所以 `offset()` 和按偏移读的函数通用；`list`、`object` 走布局表；`getId`、`ids` 读引用的实例 ID（强引用按引用表）；`flagNamed` 按名字查结构体的标志位（各游戏位号不同，比如 HAS_PUBLIC_TIMER 红警 3 是 13、CC3 是 14）。导入代码（`SageObjectImport.cpp`）读"Xml"组类型（升级、技能、OCL、移动方式、属性修正、老兵、命令集、过滤器、姿态）全部改成按字段名，不再有写死的偏移。

**XSD 里重名的类型**：有几个类型定义了两次，一份在被别的文件包含的文件里，一份在没人包含的旧文件里（CC3 的 `Includes/CrowdResponse.xsd`、`Includes/LargeGroupAudioKeyList.xsd`，各游戏的 `Modules/UpdateModule.xsd`）。`xsd.Schema` 现在取被包含的那份，和文件的读取顺序无关。

**补丁流的命名**：CC3 / 凯恩之怒的补丁流叫 `static_common_9`、`worldbuilder_5`，它们引用的 `worldbuilder.manifest` 指基础流本身，不再按 `.version` 跳到最新版（以前 worldbuilder 会成环、基础流没载入）。

**对照**（`xmlcheck.py`）：

```
GAME=cc3 ALSO=data/static_l.manifest,data/worldbuilder.manifest XMLDUMP=cpp.xml stream_test data/static.manifest
python xmlcheck.py ref --game cc3 --data <含 data/ 的文件夹> --schemas <CC3 Schemas> --start static static_l worldbuilder --out ref.xml
python xmlcheck.py check --ref ref.xml --dump cpp.xml
```

2026-10-24 的结果：红警 3 16453 个资源（232 类）、起义时刻 17302（239 类）、CC3 10910（90 类）、凯恩之怒 15592（97 类）、CC4 19850（251 类），共 80107 个，引擎读的和 Python 逐个相同（只有名字大小写不同：同一个名字在不同补丁里大小写不一样，或不同类型的两个资源同名）。Python 一侧的重定位检查也全部通过（0 个警告）。凯恩之怒的 metagame 流（全局征服）没有拿来对照；CC4 的 3 个 Tokenized 类型不在表里，还是 `TokenObject` 按字段表读。

## 只装 CC3 也能启动（多游戏接入 0.2，2026-10-24）

引擎用 `-cncgame <游戏目录>`（和 `-ra3game` 相同，游戏由 SkuDef 决定）。启动时：

- **字符串表**：CC3 / 凯恩之怒是档案里的 `cnc3.csf`，其余游戏是 `data\gamestrings.csf`（`Sage::stringFileName`）。
- **INI**：CC3 / 凯恩之怒的档案里有它们自己的 `data\ini\*.ini`（格式和引擎的不同），引擎不读（`SageAssetManager::isGameFile`）。阵营来自 `data\ini\playertemplate.ini`（RefPack 压缩、引擎格式），由 `SageGameData` 翻译成引擎的 PlayerTemplate。（1.1）镜头来自 `data\ini\gamedata.ini` 的 `GameData`（`DefaultCameraMinHeight` 等），EVA 来自 `data\ini\eva.ini`（`Sage::readEvaIni`，没写的值取 `default\eva.ini` 的 `DefaultEvaEvent`）。引擎读这几个文件只找档案（`Sage::readGameIni` 配 `RA3Game.cpp` 的 `GameArchiveFiles`）：RA3Base 自己的 `Data\INI\GameData.ini` 和档案里的同名，文件系统会先找到散文件。
- `stream_test`：`GAMEDATA=1` 打印游戏数据（阵营、颜色、多人设置、协议、军衔、AI 数据、鼠标、镜头、单位 AI、起始建筑）；`AUDIODUMP=1` 打印全部声音事件的引擎定义。

**地图**：五个游戏的块版本（`ra3map.py chunks`）：

| 块 | CC3 / 凯恩之怒 | 红警 3 | 起义时刻 | CC4 |
|---|---|---|---|---|
| BlendTileData | 24 | 27 | 27（3 张库地图是 24、25） | 27 |
| GlobalLighting | 9 | 11 | 11（2 张库地图是 9、10） | 12（2 张是 11） |
| EnvironmentData | 4 | 5（2 张是 4） | 6（9 张是 4、5） | 6 |
| SidesList | 6 | 6 | 6 | 7（6 张是 6） |
| StandingWaveAreas | 3 | 4 | 4 | 4 |

BlendTileData 在四个索引数组之后是平面：位平面每行 `(宽+7)/8` 字节，字节平面每个顶点一字节。顺序（`blend_planes`）：不可通行、玩家不可通行、通道宽度、可污染（24）、额外通行、可燃（24，字节）、可见、可建造、飞机不可通行、泰伯利亚生长、灌木密度（25 起，字节）。CC3 96 张、凯恩之怒 90 张、红警 3 117 张、起义时刻 94 张、CC4 69 张地图（各档案里最新的那份），按这个顺序都正好读到块尾。

GlobalLighting 第 9 版是绝命时刻的第 3 版的布局（每个时段：地面的太阳、物体的太阳和两个辅助光、地面的两个辅助光），后面再加步兵的太阳和两个辅助光（引擎没有，跳过），最后 5 个值（其中有阴影颜色）没读。

引擎（`WorldHeightMap.cpp`）读 BlendTileData 24、25、27 和 GlobalLighting 9。CC3 的 25 张官方多人地图都能开局（`-cncgame <CC3 目录> -ra3skirmish <地图> -headless`）：地图自己的资源流载入，地图上的物体按 CC3 的 GameObject 导入（找不到的是道路、路面标线、焦痕这些不是 GameObject 的名字，还有几个原版也没有的旧名字），两个玩家各有建造场。

**凯恩之怒、CC4**（0.2.7）：`-cncgame` 同样能无窗口启动、开局。
- 凯恩之怒 1.02：9 个阵营各有建造场。
- CC4：阵营是 PlayerTemplate 资源（GDI、NOD；Alien 不能玩）。CC4 开局本来是选职业后给对应的爬行者，现在先固定给进攻型（`<阵营>CrawlerAVehicle`）。
- CC4 地图的块：GlobalLighting 第 12 版是第 11 版在每个时段前多一个值；SidesList 第 7 版的读法和第 6 版相同，阵营写成 `PlayerTemplate:GDI` / `Nod`。
- 导入：爬行者自己的技能才唤醒的寿命（`WaitForWakeUp`：`RecycleLifetimeUpdate`、`WakeupLifetimeSpecialPower` 指名的 `LifetimeUpdate`）先不导入。以前爬行者开局 2 秒就死了。

**界面**（0.2.6）：`-cncgame <CC3 目录> -win -ra3apt <界面>` 用安装目录的 `Core\1.0\Apt.big` 和补丁链里的界面流（`data\aptui\<界面>.manifest`，按 `.version` 取最新）；字体是 `Misc.big` 顶层的 `russellsquare.ttf`，中文是 `cnc3.csf` 的文字。主菜单、选项、遭遇战、战术界面四个界面，引擎画的和 `apt.py layout` 逐项相同（CC3 的运行里第 n 次绘制对应播放 n − 2 帧，比红警 3 多一次，原因没查）。按钮文字（"LabelLabel"）、标题、遭遇战的内容、战术界面的各部分都要脚本填，等 C3–C5。`stream_test` 取一个界面和它导入的界面：`APT=mainmenu,gamewindowgadgets,shellcontent,shellbuttons APTOUT=<文件夹> stream_test --game <CC3 目录>`。

## 版权说明
这里只有我们自己写的格式读取代码，不含任何 EA 的代码或游戏数据。使用时需要玩家自己的正版 RA3 和 SDK。
