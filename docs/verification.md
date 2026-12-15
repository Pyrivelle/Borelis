# 测试与验证

执行 [Windows 构建步骤](../README.md)后，`build.ps1` 会运行 CTest。可在项目根目录重复执行以下命令。

```powershell
ctest --test-dir build --output-on-failure
```

| 测试 | 覆盖范围 |
| --- | --- |
| `geometry` | EPSG:3413 控制点正反算、视口切换和缩放锚点、日期变更线、带孔多边形、北纬 60° 裁剪、异常 SHP 与缓存处理 |
| `core` | JSON 快照与增量、乱序及重复报文、SQLite 事务与恢复、同船多身份、模拟航迹、冰缘距离、范围和航线计算 |
| `workbook` | 可选的工作簿解析、字段校验和 JSON 样例一致性，配置时存在 [模板](../examples/Borelis-Targets.xlsx)才启用 |

以上测试使用合成几何或随仓库提供的演练样例，不依赖本机海图目录或在线冰图服务。

## 桌面交互

以下测试需要图形桌面、OpenGL 3.3 Core 和 `10m_physical` 底图。测试使用临时 SQLite 数据库，截图写入指定目录，日志写入 `out/capture.log`。每次执行会替换上一次的日志。通过 Qt 鼠标和键盘事件检查目标悬停、单击、双击、右键、ID 搜索、投影与朝向、跟踪、历史航迹、JSON 粘贴和空间查询。

```powershell
# 仅底图和目标，无冰图
Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/base --exercise' -Wait

# 允许通过 USNIC 获取冰图，下载成功后会写入本机缓存
Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/online --ice --exercise' -Wait

# 仅使用已有冰图缓存
Start-Process ./out/BorelisMap.exe -ArgumentList '--capture build/verification/cache --offline --exercise' -Wait
```

在冰图测试命令中添加 `--history-date 2026-12-12` 可验证历史回看及返回最新图层。离线时需事先缓存对应日期。临时设置 `QT_SCALE_FACTOR=1.5` 可复测 150% 界面缩放。

如需直接检查某个缓存文件的几何查询，可在项目根目录运行以下命令，将日期改为本机已有的文件名。

```powershell
$ice = Join-Path $env:LOCALAPPDATA 'Borelis/BorelisMap/ice/2026-12-13.zip'
./out/BorelisTests.exe . $ice
```

## 参考结果

以下数据来自 2026-12-14 的本机测试，使用 Qt 6.8.3、GDAL 3.9.0、MSVC 14.44 和 OpenGL 3.3。演练目标 V002 的查询位置固定为 169.6°W、66.6°N。原始冰图 ZIP 保持不变，两个日期的产品各修复了两处无效几何。

| USNIC 产品日期 | 边缘冰区 / 密集冰区要素数 | 距冰缘 | 距密集冰边界 |
| --- | --- | --- | --- |
| 2026-12-12 | 38 / 67 | 27.03 km | 13.05 km |
| 2026-12-13 | 37 / 81 | 29.51 km | 16.43 km |

以 12 月 13 日的冰图为例，[四航点测试](images/route.png)从 167.5°W、62.1°N 出发，经 168.6°W、65.85°N 和 170.8°W、69.8°N，到达 179°E、74.7°N。总长 1,517.38 km，其中边缘冰区 248.44 km、密集冰区 856.01 km、冰区面外 412.93 km。统计沿航点之间的测地线计算，不能据此判断航线可通行。

底图来自 Natural Earth 的 1:10m 陆地面和海岸线，分别含 11 和 4,133 个要素。原始底图验证中，世界图生成 425,665 个三角形，北极图生成 139,068 个三角形。在连续 40 次切换中，静态底图网格只上传一次。不同数据版本和设备上的数量与耗时可能不同。
