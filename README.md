# Borelis v0.2.1

Borelis 是面向北极海上搜救演练的 Qt 6 / OpenGL 桌面海图。**Borelis v0.2.1** 支持单机接收求援、答复、断链补发和本船遇险演练。船舶、航空器、站点与冰情共用同一套地理坐标，名单和详情在左侧原位切换。界面由 Qt Widgets 和 QPainter 绘制，地图由 OpenGL 渲染。

[使用指南](docs/usage.md) · [JSON 接口](docs/targets-json.md) · [报文格式](docs/targets.schema.json) · [测试与验证](docs/verification.md)

![Borelis v0.2.1 中的岸基请求及两船位置](docs/images/ship-request.png)

按 **D** 打开演练控制，选择「载入独立演练样例」，按 **K** 接收岸基请求。点「查看详情」比较两船位置和航时，接受后可重看[当前任务](docs/images/ship-accepted.png)。按 **J** 模拟他船直接求援，按 **M** 查看通信记录。右上角触发本船遇险演练，可在右侧[补充险情](docs/images/ship-supplement.png)。所有演练收发均在本机内存中完成。

打开[目标列表](docs/images/list.png)，选择[永盛](docs/images/yongsheng.png)查看详情。拖动刻度环旋转，双击空白地图进入[专注视图](docs/images/ship-focus.png)。点击黄色的「世界展开图」切换投影，按 `1` 返回圆图。

## 主要功能

- **双投影海图**　北极圆图采用 EPSG:3413，归正后东经 120° 朝下。专注视图将极区地图铺满窗口，补足北纬 60° 以南可见的陆地、网格和目标。圆图和世界展开图保留各自的相机。
- **目标交互**　悬停查看摘要，单击查看属性，双击定位，右键跟踪、测距或查询附近救援力量。同一艘船可以同时具有本船、受管理、救援和遇险身份。
- **冰情分析**　启动时检查 USNIC 每日北极冰图，支持离线缓存和历史回看。用原始多边形查询[最近冰缘](docs/images/edges.png)、[范围分布](docs/images/area.png)与[分级航段长度](docs/images/route.png)。
- **数据交换**　用 JSON 全量快照和增量报文更新目标，用 SQLite 保存状态和航迹。可按船舶或资源 ID 批量高亮，也可用 [Excel 模板](examples/Borelis-Targets.xlsx)离线维护数据。

> 目标、标识、遇险信息和救援能力均为模拟数据。当前没有接入实时 AIS、船岸通信或救援决策服务。仅供开发与演示，不可用于实船导航或调度。

## 使用 Visual Studio

打开 [Borelis.sln](Borelis.sln)，选择 **Release | x64**，按 **Ctrl+Shift+B** 生成，按 **F5** 启动。唯一的启动项目是 BorelisMap。Release 程序位于 `out/BorelisMap.exe`，Debug 输出到 `build/debug/`。构建自动编译 Qt 资源并部署 DLL、插件和坐标转换数据。底图按下方说明放置。

- 安装 Visual Studio 的「使用 C++ 的桌面开发」及 Windows SDK。项目使用 VS 默认 MSVC 工具集，无需 Qt VS Tools、CMake 或 Ninja。
- 默认使用仓库内的 `.deps\Qt` 与 `D:\SDK\gdal`。如需更换，打开 VS 前设置环境变量 `QTDIR` 和 `GDAL_ROOT`，分别指向两个 SDK 的根目录。调试需要 Qt 的 Debug 库和插件。
- [version.h](version.h) 定义桌面版本号，程序标题、Windows 文件信息及打包名称共用该版本。JSON 接口版本独立维护。

## 可选的 CMake 构建与测试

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

# 直接进入临时船端样例，仍需按 K 或 J 模拟请求
Start-Process ./out/BorelisMap.exe -ArgumentList '--ship-demo'
```

首次启动使用[内置快照](examples/targets.json)建立数据库，含 10 艘船、3 架航空器、2 个搜救中心和 2 个救援基地。按 Ctrl+F 搜索 `R001` 可定位救援船 `V003`。将右侧工具向下翻到[最后几行](docs/images/more.png)，在「粘贴 JSON」中可以填入根据当前目标生成的示例报文，也可查看[示例增量包](examples/update.json)。

程序从 [USNIC](https://usicecenter.gov/Products/ArcticCharts) 获取每日北极冰图，图面右下方显示产品日期和历史状态。使用 `--offline` 时只查本地冰图。无可用冰图时仍可浏览底图和目标。数据库及冰图缓存在 `%LOCALAPPDATA%\Borelis\BorelisMap`。

## 构建本地测试包

准备好底图并完成编译后，在同一个 PowerShell 会话中运行 `./package.ps1 -Qt $qt -Gdal $gdal`。脚本读取 Qt 的 SBOM 和 GDAL 的许可文件，输出 `outputs/v0.2.1/Borelis-v0.2.1-win64.zip`。目标机需安装 x64 MSVC 运行库。解压后请保留程序旁的 DLL、插件、share 和底图目录。

## 历史 HTML 原型（本地存档）

| 版本 | 本地入口 |
| --- | --- |
| v0.1.0 | 四视图合并版 `HTML/dist/v0.1.0/Borelis-v0.1.0.html` |
| v0.1.1 | `HTML/dist/v0.1.1/` 下的 `Borelis-船端-v0.1.1.html` 和 `Borelis-岸基-v0.1.1.html` |

v0.1.1 的两个页面放在同一目录，用同一浏览器配置打开即可联动。原型和 `docs/references` 中的设计资料仅在本地存档，克隆仓库时不包含这些文件，编译桌面版也无需这些文件。

## 项目结构

| 目录 | 职责 |
| --- | --- |
| [ship](ship/) | 本船事件、任务、首报与修订、模拟通信及离线队列 |
| [map](map/) | 地图投影、Shapefile 读取、OpenGL 渲染和冰图下载 |
| [environment](environment/) | WGS 84 测地计算、冰区索引、点位和航线查询 |
| [targets](targets/) | 目标模型、角色与状态、JSON 和工作簿导入、[SQLite 表结构](targets/schema.sql) |
| [ui](ui/) | 圆盘与按钮绘制、界面布局与动效、名单、属性面板、手势及业务操作 |
| [tests](tests/) | 几何、数据、持久化及桌面交互测试 |
| [examples](examples/) | 演练场景、增量报文和可选的离线维护模板 |
| [third_party](third_party/) | mapbox/earcut.hpp v2.2.4 及其 [ISC 许可证](third_party/LICENSE-earcut) |

`BorelisCore` 包含目标和环境计算。复用海图时可直接链接 `BorelisMapWidget`，完整交互层由 `BorelisSituation` 提供。初始化 OpenGL、GDAL 和 PROJ 的步骤见 [main.cpp](main.cpp)。
