# Borelis 目标数据接口 · v1

## 先试一条报文

1. 按[使用指南](usage.md)打开 BorelisMap，选中一艘船。
2. 将右侧工具列向下翻三行，选择「粘贴 JSON → 填入增量示例」。程序按当前选中的动态目标生成示例，时间比当前演练时钟晚 1 秒，航向增加 10°。点击「应用更新」才会写入。
3. 再向下翻一行，选择「地图数据 → 导出当前快照」，即可查看当前所有目标。导出的快照包含最新状态。历史航迹、冰图、界面选中状态和临时推演名单单独管理。

![JSON 校验和应用](images/json.png)

程序接收一个 UTF-8 JSON 对象，一次最多 32 MiB、1 至 100,000 条目标记录。这是解析上限，未承诺同屏绘制这个数量的目标。已提供 [全量示例](../examples/targets.json)、[增量示例](../examples/update.json) 和 [JSON Schema](targets.schema.json)。

## 先建立基线，再追加更新

| 方式 | 适用场景 | 行为 |
| --- | --- | --- |
| `snapshot` | 初始化、切换场景、恢复基线 | 用完整对象集替换当前对象和航迹，保留冰图版本。手动导入先确认，覆盖前备份 SQLite。 |
| `patch` | 新位置、状态变化、分配救援任务 | 按目标 `id` 合并，省略字段保持原值。新 ID 需提供完整记录。不会删除未列出的目标。 |

下例适用于首次启动的内置样例。已经运行过模拟时，请将时间调整到对应目标最近一次更新之后，或直接使用窗口生成的示例。

```json
{
  "version": 1,
  "mode": "patch",
  "utc": "2026-12-14T00:10:00Z",
  "targets": [
    {"id": "V001", "lon": 28.484, "lat": 76.228, "headingDeg": 44, "speedKn": 11.8},
    {"id": "V009", "rescue": {"task": "前往现场"}}
  ]
}
```

- `version` 为数字 1。时间采用 UTC，格式为 `YYYY-MM-DDTHH:mm:ss[.SSS]Z`，支持 1 至 3 位小数，晚于 Unix 纪元。
- `snapshot` 可包含 `ownShipId`，指定该场景默认本船，省略或填 `null` 表示不指定。船载视图可临时切换本船。每条快照记录可用 `updatedUtc` 保存不晚于快照时间的原始更新时间。
- `patch` 使用包级 `utc`，按每个目标各自的最后更新时间判断顺序。不同船的报文可交错到达。同一 ID、相同时间、相同内容的重发不会重复写航迹。较早的更新和同一时间的冲突将拒绝整包。
- 经纬度成对更新。只有报文包含位置或新建动态目标才追加航迹，单独改变速度、任务状态或人员数不会重复记录位置。
- 报文内 ID 不得重复，类型不可通过增量改变。一个目标校验失败或 SQLite 写入失败，整包不提交。报错通常带有记录下标和 ID。接收报文和手工导入会暂停正在运行的本地模拟，避免两套时钟交错修改同一条记录。
- 接口约定只使用声明过的字段。未知字段、数值字符串、非整数人数、越界坐标、损坏的站点关联会被拒绝。Schema 检查基本结构，程序还会核对已存在的对象、时间、资源关联和唯一性。

## 对象记录

所有对象都使用 `id`、`type`、`name`、`lon` 和 `lat`。ID 为 1 至 64 位英文字母、数字、点、下划线或短横线，以英文字母或数字开头。程序将 ID 统一成大写。普通文本最多 1,024 个字符。坐标为 WGS 84 十进制度，经度东正西负（−180 至 180），纬度北正南负（−90 至 90）。

| 类型 | 完整记录附加必填字段 | 可选字段 |
| --- | --- | --- |
| 船舶 `ship` | `mmsi`、`shipClass`、`crew`、`speedKn`、`headingDeg`、`navigation`、`link` | `managed`、`equipment`、`communications`、`distress`、`rescue` |
| 固定翼 `plane`、直升机 `helicopter` | `speedKn`、`headingDeg`、`rescue` | 航空器 ID 与资源 ID 相同 |
| 搜救中心 `center`、救援基地 `base` | 无 | `region`、`contact`、`support` |

`mmsi` 是不可重复的九位数字字符串，保留前导零。`crew` 为在船人数，`managed` 为布尔值。`speedKn` 为节（0 至 2,000），`headingDeg` 为从真北顺时针计算的度数，范围为 [0,360)。人员数及接收人数均为非负整数，上限 1,000,000。

### 救援身份与遇险状态

同一艘船可以同时是本船、受管理船、救援力量和遇险船。把业务字段附在原目标上即可。下例将演练船 `V001` 加入救援力量并记录一次模拟遇险，两者可以分别改变。

```json
{
  "version": 1,
  "mode": "patch",
  "utc": "2026-12-14T00:11:00Z",
  "targets": [{
    "id": "V001",
    "rescue": {
      "id": "R017", "stationId": "S004", "task": "待命",
      "services": "医疗", "rangeKm": 500, "iceMeters": 1, "capacity": 20
    },
    "distress": {
      "utc": "2026-12-14T00:10:01Z", "emergency": "演练", "risks": "动力不足"
    }
  }]
}
```

- 首次分配 `rescue` 时须提供唯一的资源 ID、已登记的站点 ID、任务状态、服务说明、航程（公里）和可接收人数。救援船还要提供破冰厚度 `iceMeters`（米，0 至 100，0 表示无破冰能力），航空器省略它。航程范围为 0 至 1,000,000 公里。
- 首次指定 `distress` 时需给出遇险时间与险情，风险说明 `risks` 可选。已有嵌套对象按字段合并。`"distress": null` 解除模拟遇险，`"rescue": null` 取消船舶救援身份。航空器必须保留救援资料。
- 业务更新使用目标 ID，例如 `V003`。算法返回 `R001` 时查找的是同一艘船。按 Ctrl+F 可搜索一个 ID。「更多工具 → 按 ID 高亮多项目标」接受用逗号、空格或换行分隔的多个 ID，例如 `V003 R001 R003 V009`，结果去重为 3 个目标。

## 后续接入接口

当前程序支持文件、粘贴和 C++ 字节入口。报文中无需 Excel 路径或表名。网络传输方式、认证、重连和上游错误应答留给实际接口对接，没有启动监听端口。

- 在界面线程调用 `Situation::acceptJson(const QByteArray&)`，成功后返回更新的目标 ID 列表。重复增量返回空列表。失败抛出 `QString`，由调用方捕获并向上游报告。外部线程可通过 Qt 队列投递完整报文，需在接收线程内捕获异常。
- 不带界面的代码可以使用 `BorelisCore` 的 `decodePacket(bytes, manager.snapshot())`、`store.commit(packet)`、`manager.replace(std::move(packet.data))`。每个 SQLite 连接只在创建它的线程中使用。一个运行数据库由一个写入方维护。全量恢复属于显式管理操作，上游应避免把重发的全量快照当作增量推送。
- UI 的 `Situation::highlightIds(ids)` 用于展示算法输出，返回未匹配的 ID。核心层 `TargetManager::find(id)` 同时支持目标和资源 ID。当前的附近资源列表使用地理距离排序，没有启动救援能力筛选算法。

```cpp
try {
    const auto updated = scene->acceptJson(utf8);
    qInfo() << "Updated" << updated;
} catch (const QString &reason) {
    qWarning() << "Rejected" << reason;
}
```

用于基本格式自检的 PowerShell 7 命令在项目根目录运行。

```powershell
Test-Json -Path ./examples/targets.json -SchemaFile ./docs/targets.schema.json
Test-Json -Path ./examples/update.json -SchemaFile ./docs/targets.schema.json
```
