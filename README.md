# Borelis

Borelis 是面向北极海上搜救演练的 Qt 6 / OpenGL 桌面海图。当前版本 **Borelis 02** 将船舶、航空器、救援站点和海冰多边形放在同一张地图上，支持目标查询、模拟运动和航线冰情分析。

[使用指南](docs/usage.md) · [JSON 接口](docs/targets-json.md) · [报文格式](docs/targets.schema.json) · [测试与验证](docs/verification.md)

![北极圆图上的本船、遇险船舶、救援资源和冰区](docs/images/polar.png)

## 主要功能

- **双投影海图**　在北极圆图（EPSG:3413，北纬 60° 及以北）和世界展开图之间切换，保留各自视图和当前选择。
- **目标交互**　悬停查看摘要，单击查看属性，双击定位，右键跟踪、测距或查询附近救援力量。同一艘船可以同时具有本船、受管理、救援和遇险身份。
- **冰情分析**　启动时检查 USNIC 每日北极冰图，支持离线缓存和历史回看。用原始多边形查询[最近冰缘](docs/images/edges.png)、[范围分布](docs/images/area.png)与[分级航段长度](docs/images/route.png)。
- **数据交换**　用 JSON 全量快照和增量报文更新目标，用 SQLite 保存状态和航迹。可按船舶或资源 ID 批量高亮，也可用 [Excel 模板](examples/Borelis-Targets.xlsx)离线维护数据。

> 目标、标识、遇险信息和救援能力均为模拟数据。当前没有接入实时 AIS、船岸通信或救援决策服务。仅供开发与演示，不可用于实船导航或调度。

## 在 Windows 上构建

使用 PowerShell 7、CMake 3.24 及以上、Ninja 和 Visual Studio 的 MSVC x64 工具集。构建脚本使用 MSVC 14.44。Qt 和 GDAL 需使用兼容的 x64 架构。

| 依赖 | 所需组件 |
| --- | --- |
| Qt 6.5 及以上 | Widgets、OpenGLWidgets、Concurrent、Network、Sql，以及 Windows、SQLite、Schannel 插件 |
| GDAL 3.9 及以上 | 带 Shapefile 驱动的 GDAL SDK，提供 include、lib、bin 和 share，含 GEOS、PROJ、geodesic.h 及 proj.lib |
| 图形环境 | 支持 OpenGL 3.3 Core 的显卡与驱动 |

```powershell
git clone https://github.com/Pyrivelle/Borelis.git
Set-Location Borelis

# 按本机安装位置修改
$qt = 'C:/Qt/6.8.3/msvc2022_64'
$gdal = 'C:/SDK/gdal'
./build.ps1 -Qt $qt -Gdal $gdal
```

脚本会配置 Release 构建，复制运行库到 `out/` 并运行 CTest。已设置 `GDAL_ROOT` 且 Qt 位于 `.deps/Qt/` 时，可直接运行 `./build.ps1`。重新编译前请关闭正在使用该目录的程序。加 `-Fresh` 可重新配置并清理编译产物。

## 准备底图并启动

从 Natural Earth 下载 1:10m 的 [Land](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-land/) 和 [Coastline](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-coastline/)。将两套文件直接解压到仓库根目录的 `10m_physical/`，确保以下文件及同名的 `.shx`、`.dbf`、`.prj` 均在其中。若有 `.cpg` 也请保留。

```text
10m_physical/
  ne_10m_land.shp
  ne_10m_coastline.shp
```

```powershell
Start-Process ./out/BorelisMap.exe
```

首次启动使用[内置快照](examples/targets.json)建立数据库，含 10 艘船、3 架航空器、2 个搜救中心和 2 个救援基地。按 Ctrl+F 搜索 `R001` 可定位救援船 `V003`。在「地图数据 → 粘贴 JSON 更新」中可以填入根据当前目标生成的示例报文，也可查看[示例增量包](examples/update.json)。

程序从 [USNIC](https://usicecenter.gov/Products/ArcticCharts) 获取每日北极冰图，底栏显示产品日期。使用 `--offline` 时只查本地冰图。无可用冰图时仍可浏览底图和目标。数据库及冰图缓存在 `%LOCALAPPDATA%\Borelis\BorelisMap`。

## 构建本地测试包

准备好底图并完成编译后，在同一个 PowerShell 会话中运行 `./package.ps1 -Qt $qt -Gdal $gdal`。脚本读取 Qt 的 SBOM 和 GDAL 的许可文件，输出 `outputs/borelis02/Borelis-02-win64.zip`。目标机需安装 x64 MSVC 运行库。解压后请保留程序旁的 DLL、插件、share 和底图目录。

## 项目结构

| 目录 | 职责 |
| --- | --- |
| [map](map/) | 地图投影、Shapefile 读取、OpenGL 渲染和冰图下载 |
| [environment](environment/) | WGS 84 测地计算、冰区索引、点位和航线查询 |
| [targets](targets/) | 目标模型、角色与状态、JSON 和工作簿导入、[SQLite 表结构](targets/schema.sql) |
| [ui](ui/) | 目标符号、属性面板、地图操作和模拟控制 |
| [tests](tests/) | 几何、数据、持久化及桌面交互测试 |
| [examples](examples/) | 演练场景、增量报文和可选的离线维护模板 |
| [third_party](third_party/) | mapbox/earcut.hpp v2.2.4 及其 [ISC 许可证](third_party/LICENSE-earcut) |

`BorelisCore` 包含目标和环境计算。复用海图时可直接链接 `BorelisMapWidget`，完整交互层由 `BorelisSituation` 提供。初始化 OpenGL、GDAL 和 PROJ 的步骤见 [main.cpp](main.cpp)。
