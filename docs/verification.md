# 测试与验证

## v0.2.1 · Visual Studio

2026-12-16 使用 Visual Studio 2026 的 MSBuild 和默认工具集 v145，从 [Borelis.sln](../Borelis.sln) 构建 x64 Release 和 Debug。两种配置均通过 `--test-dial`。Release 文件版本与产品版本均为 `0.2.1`。

在项目根目录执行以下命令可复查 Release 的启动与交互。测试需要可见的 OpenGL 窗口和本机冰图缓存，使用临时 SQLite 数据库。

```powershell
& ./out/BorelisMap.exe --capture build/verification/v0.2.1 --offline --ship-demo --ship-check --ship-views | Out-Null
Get-Content out/capture.log
```

本次读取 2026-12-15 的 USNIC 缓存，加载时修复 1 个自相交要素。演练请求、答复、补报和专注切换通过，铺满视图抽检 968 个点，陆地内部颜色异常为 0。

## CMake 与 CTest

执行 [CMake 构建步骤](../README.md)后，`build.ps1` 会运行 CTest。可在项目根目录重复执行以下命令。

```powershell
ctest --test-dir build --output-on-failure
```

| 测试 | 覆盖范围 |
| --- | --- |
| `geometry` | EPSG:3413 控制点正反算、视口切换和缩放锚点、日期变更线、带孔多边形、原圆框外的极区几何和裁剪、异常 SHP 与缓存处理 |
| `dial` | 圆框与切角按钮命中、分类和工具翻页、抽屉与控件遮挡、无动画终态、跨投影专注状态 |
| `core` | JSON 快照与增量、乱序及重复报文、SQLite 事务与恢复、同船多身份、模拟航迹、冰缘距离、范围和航线计算 |
| `workbook` | 可选的工作簿解析、字段校验和 JSON 样例一致性，配置时存在 [模板](../examples/Borelis-Targets.xlsx)才启用 |

以上测试使用合成几何或随仓库提供的演练样例，不依赖本机海图目录或在线冰图服务。

## 船端演练验收记录（原 06 阶段）

2026-12-15 在 Windows x64、Qt 6.8.3 和 GTX 1060 上运行 Release 主程序。使用本地 Natural Earth 1:10m 底图和 2026-12-14 的 USNIC 离线缓存，冰图包含 115 个 CT18 要素和 82 个 CT81 要素。截图由 Qt 客户区直接抓取。演练报文未接入网络。

| 操作 | 本次结果 |
| --- | --- |
| 接收两条，读一条，稍后重开 | [请求页](images/ship-request.png)和通信组件显示未读 1、待应答 2。再次查看仍只有一条已阅回执。样例两船测地距离 86.5 海里，航速 14.0 kn，预计 6 小时 11 分，未计冰况。 |
| 接受岸基请求，拒绝他船求援 | [航行页](images/ship-accepted.png)保留金色圆环和原工具，增加一项「当前任务」。拒绝可返回重选，确认后在[通信记录](images/ship-log.png)查到发给不同发起方的答复。未读和待应答均归零。 |
| 离线查看和接受 | 断开北斗后回执和应答排队。切换到铱星后两条各补发一次。原请求仍标北斗，重复请求和乱序回执未生成重复任务。 |
| 本船报警与补报 | 断网连点两次只生成一份无预设首报。两次[补报](images/ship-supplement.png)共用原事件，送达后仍为[等待接警](images/ship-progress.png)。手动接警、确认结束后归档。新事件清空勾选，只填一组也可发送。 |
| 身份与原始数据 | 选中他船不会改变首报主体。切换本船后任务隔离，协助期间报警会通知发起方并中断任务，解除后未自动恢复。JSON 增量保留首报原文，零航速的航时显示待核实。退出临时样例后核对了目标快照和 SQLite 中的数据。 |
| [专注模式](images/ship-focus.png)与工具 | 归正后 120°E 朝下，旋转后目标可拾取。双击空白铺满并返回，保留相机与选择。专注模式可拾取北纬 60° 以南的目标。查找、测距及航线编辑时来信未夺取操作。 |
| 窗口 | 在 1024 × 768、1280 × 720、1440 × 900、1600 × 900 和 1920 × 1080 检查四角、双侧面板和中央地图命中。另用 150% 缩放和开启动画的 1280 × 720 逻辑窗口完成来信、答复、报警、补报与专注返回。检查了动画中途反向和静止后的 GL 帧数。 |

在 1600 × 900 的铺满视图中，对北纬 59° 以南的 1,456 个位置执行经纬度正反算。原始 Natural Earth 面判定其中 712 个为陆地，2 个位于海岸线抗锯齿范围，内陆样本与 GL 颜色全部相符。150% 缩放下另测了 970 个位置。

使用已配置的测试构建和本地冰图缓存，在项目根目录运行。测试在临时库中驱动同一个 `BorelisMap.exe`。退出码应为 0，完整结果见 `out/capture.log`。

```powershell
ctest --test-dir build --output-on-failure -R 'geometry|dial'
Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/ui06 --offline --ship-check' -Wait
Copy-Item -LiteralPath out/capture.log -Destination build/verification/ui06/capture.log -Force

# 以动画和 150% 缩放检查独立样例
$previous = $env:QT_SCALE_FACTOR
try {
    $env:QT_SCALE_FACTOR = '1.5'
    Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/ui06-hidpi --offline --ship-demo --ship-check --ship-views' -Wait
    Copy-Item -LiteralPath out/capture.log -Destination build/verification/ui06-hidpi/capture.log -Force
} finally {
    $env:QT_SCALE_FACTOR = $previous
}
```

船端状态与收发分别在 [exercise.cpp](../ship/exercise.cpp)、[alarm.cpp](../ship/alarm.cpp) 和 [radio.cpp](../ship/radio.cpp)。四角、展开页和动作由 [ShipDeck](../ui/shipdeck.h) 负责。对应实机验证代码见 [tests/ship.cpp](../tests/ship.cpp)。

## 其他桌面交互

以下测试需要图形桌面、OpenGL 3.3 Core 和 `10m_physical` 底图。测试使用临时 SQLite 数据库，截图写入指定目录，日志写入 `out/capture.log`。每次执行会替换上一次的日志。通过 Qt 鼠标和键盘事件检查目标悬停、单击、双击、右键、ID 搜索、投影与朝向、跟踪、历史航迹、JSON 粘贴和空间查询。

```powershell
# 仅底图和目标，无冰图
Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/base --exercise' -Wait

# 允许通过 USNIC 获取冰图，下载成功后会写入本机缓存
Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/online --ice --exercise' -Wait

# 仅使用已有冰图缓存
Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/cache --offline --exercise' -Wait
```

只改界面布局时可单独加 `--matrix` 并省略 `--exercise`，跳过业务演练和连续投影切换。它使用演练库依次显示圆图、名单、详情、专注、展开图、展开图名单和展开图工具，检查控件与换行文字边界。

```powershell
# 在项目根目录执行，按需替换已有缓存日期
Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/ui04 --offline --exercise --matrix --history-date 2026-12-12' -Wait

# 同一个程序，只检查高 DPI 布局
$oldScale = $env:QT_SCALE_FACTOR
try {
    $env:QT_SCALE_FACTOR = '1.5'
    Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/ui04-dpi150 --offline --matrix' -Wait
} finally {
    $env:QT_SCALE_FACTOR = $oldScale
}
```

在冰图测试命令中添加 `--history-date 2026-12-12` 可验证历史回看及返回最新图层。离线时需事先缓存对应日期。临时设置 `QT_SCALE_FACTOR=1.5` 可复测 150% 界面缩放。

如需直接检查某个缓存文件的几何查询，可在项目根目录运行以下命令，将日期改为本机已有的文件名。

```powershell
$ice = Join-Path $env:LOCALAPPDATA 'Borelis/BorelisMap/ice/2026-12-13.zip'
./out/BorelisTests.exe . $ice
```

## 桌面验收记录（原 04 阶段）

2026-12-15 在 Windows x64、Qt 6.8.3、GDAL 3.9.0 和 NVIDIA GTX 1060 上运行 Release 主程序。截图取自运行中的 Qt 客户区，包含 OpenGL 地图和原生覆盖层。参考 HTML 和视频只用于核对画面和交互。

| 核对项 | 结果 |
| --- | --- |
| [默认圆图](images/polar.png) | 1600 × 900，圆心位于 (800, 450)，直径 750 逻辑像素。连续缩放十次，圆框和工具按钮位置不变。 |
| [342° 名单](images/list.png) | 分类压缩，搜索框和名单原位展开。选择[永盛](images/yongsheng.png)进入 2.6 倍区域视图，返回恢复搜索和滚动位置。双击目标仍按原来的近距倍率定位。 |
| [专注](images/focus.png)及[展开图](images/world.png) | 空白处双击、目标双击和工具优先级分别验证。两套相机、目标选择、显隐和演练时钟在往返切换时保留。 |
| 交互 | 验证资源别名 R001、空名单、多遇险目标、增量更新、悬停、跟踪、右键操作、工具取点、历史冰图和动画中断反向。暂停并结束动效后，320 ms 采样内无新增 GL 帧。 |
| 布局 | 1600 × 900、1440 × 900、1200 × 900、2100 × 900、1024 × 768、1280 × 720。每种尺寸在 100% 和 150% 下各检查 7 个状态，共 84 个画面。已修正 4∶3 详情经纬度换行被截断的问题。 |
| 旋转与原始面 | 北极相机旋转 37°、缩放 1.85 倍。直接读取 GL 帧缓冲并按坐标对照原始陆地和冰区。圆内 1,501 个采样点中，4 个位于一像素内跨越类别的边界，其余均匹配。圆外 472 个点未见溢出。 |

两张参考图和对应截图按相同尺寸逐区对照，调整了刻度、字形、名单缩进、符号间距和日期位置。对圆心 378 像素以外、顶部 860 行每隔 4 像素取样，每张 57,942 点。默认圆图和名单图的 RGB 每通道平均绝对差约为 2.01 和 3.13（范围 0–255）。此数值只描述外部界面。圆内保留真实海岸与 USNIC 冰缘，轮廓与样稿中的示意图有差异。

几何、圆盘布局、核心数据和工作簿 4 项 CTest 在开发期间通过。最终编译只构建 `BorelisMap`，100% 下执行桌面交互及布局验证，150% 下只执行布局验证。使用 Qt 缩放因子和本地冰图，未实测跨不同 DPI 的物理显示器拖动、其他显卡及当日在线下载。

### 修改范围

| 模块 | 职责 |
| --- | --- |
| `map/data.*`、`map/widget.*` | 旋转正反算、固定裁剪、锚点缩放、平移约束、GL 绘制和地名 |
| `ui/dial.*`、`ui/art.*`、`ui/icons.cpp`、`ui/bezel.cpp`、`ui/faces.cpp` | 布局、命中轮廓、图形、切角和圆盘装饰 |
| `ui/console.*`、`ui/gestures.cpp`、`ui/transition.*`、`ui/actions.cpp` | 视图层级、手势分发、可中断动效和操作映射 |
| `ui/targetlist.*`、`ui/inspector.*`、`ui/dialog.*` | ID 列表及筛选、属性内容、业务对话框 |
| `ui/situation*`、`ui/details.cpp`、`ui/tools.cpp` | 复用原有目标、查询、模拟、历史和导入导出功能 |
| `main.cpp`、`CMakeLists.txt`、`tests/` | 窗口装配、构建接入、渲染及交互验收 |

## 冰图基准

以下前两行数据来自 2026-12-14 的本机测试，使用 Qt 6.8.3、GDAL 3.9.0、MSVC 14.44 和 OpenGL 3.3。演练目标 V002 的查询位置固定为 169.6°W、66.6°N。原始冰图 ZIP 保持不变，前两期产品各修复了两处无效几何，12 月 14 日产品修复了一处。

| USNIC 产品日期 | 边缘冰区 / 密集冰区要素数 | 距冰缘 | 距密集冰边界 |
| --- | --- | --- | --- |
| 2026-12-12 | 38 / 67 | 27.03 km | 13.05 km |
| 2026-12-13 | 37 / 81 | 29.51 km | 16.43 km |
| 2026-12-14 | 115 / 82 | 44.5 km | 10.8 km |

以 12 月 14 日的冰图为例，[四航点测试](images/route.png)从 167.5°W、62.1°N 出发，经 168.6°W、65.85°N 和 170.8°W、69.8°N，到达 179°E、74.7°N。总长 1,517.38 km，其中边缘冰区 400.69 km、密集冰区 995.30 km、冰区面外 121.39 km。统计沿航点之间的测地线计算，不能据此判断航线可通行。

底图来自 Natural Earth 的 1:10m 陆地面和海岸线，分别含 11 和 4,133 个要素。原始底图验证中，世界图生成 425,665 个三角形，北极图生成 139,068 个三角形。在连续 40 次切换中，静态底图网格只上传一次。不同数据版本和设备上的数量与耗时可能不同。
