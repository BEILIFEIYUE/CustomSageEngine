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
| 美术资源（W3DMesh、Texture、动画）、AudioFile、Video | 未做 |

**验证**（`compare`，逐字段对照 Mod 源 XML）：

| 样本 | 资源 | 字段一致 | 不一致 / 缺失 |
|---|---|---|---|
| test3 | 41 个（非美术） | 2153 | 0 / 0 |
| RA3 Epic War 1.8 | 2190 个（非美术），34 种类型 | 92708 | 106 / 207（99.7%） |

Epic War 剩下的差异基本来自源码本身：同一 id 在多个文件里定义、模块被覆盖或重复、引用了不存在的对象等，不是解码错误。

## 用法

```bash
python sage_dump.py big     test3_1.0.big                  # 列出档案内容
python sage_dump.py extract test3_1.0.big out              # 解包
python sage_dump.py assets  out/data/mod.manifest -v       # 资源列表
python sage_dump.py decode  out/data/mod.manifest GameObject:Nicky \
        --schemas "RA3 MODSDK-X/Schemas/xsd" --names StringHashes.xml
python sage_dump.py decode  out/data/mod.manifest all --schemas ... --out decoded/   # tokenized / xml / all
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
| `learn_enums.py` | 从对照差异推断枚举的起始值 |
| `compare.py` | 与源 XML 对照 |
| `sage_dump.py` | 命令行入口 |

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
- **可选属性**（`use="optional"`）放在结构外，字段本身是指针（空 = 未设置）。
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

**XSD 的版本**：MODSDK-X 的 Schemas 在 `DamageFX`、`ObjectStatus` 里加了几项枚举，和 test3 的编译结果对不上。解码请用原版 SDK 的 XSD（`CnC_Modding_Support` 里的版本）。

## 版权说明
这里只有我们自己写的格式读取代码，不含任何 EA 的代码或游戏数据。使用时需要玩家自己的正版 RA3 和 SDK。
