# 负一屏自定义组件包

负一屏支持两种用户组件包：

- **声明式包**：`widget.json` + JavaScript `render(ctx)`，UI 由 JSON 树描述，跨版本最安全。
- **原生包**：`widget.json` + C++ `provider.dll`，实现 `fennec_widget_api` ABI v2。
  原生 DLL 以主程序权限运行，没有沙箱。声明式包的 `apiVersion` 仍为 1（两种格式独立版本）。

内置组件（时钟、天气、GitHub 等）不受影响。用户包安装在配置目录：

```text
<config>\addons\com.fennectools.negone\
  widgets\<package-id>\widget.json
  widgets\<package-id>\...assets / *.js / provider.dll
  widget-data\<package-id>\...        # 声明式组件可写数据
  widgets.json                        # 启用/信任/权限/授权目录
```

`widgets.json` 由组件包管理界面维护；手工修改后下次启动会重新扫描。发现但未授权的包会以停用状态出现在“组件包管理”中。

## 声明式包示例

```json
{
  "apiVersion": 1,
  "id": "com.example.hello",
  "name": "示例组件包",
  "version": "1.0.0",
  "kind": "declarative",
  "permissions": [
    "host.query.device.status",
    "host.subscribe.device",
    "host.invoke.app.openPage",
    "net.https.api.example.com",
    "files.read",
    "files.write"
  ],
  "widgets": [{
    "type": "com.example.hello.status",
    "title": "示例状态",
    "description": "宿主数据 + JS",
    "category": "自定义",
    "defaultSize": [2, 2],
    "sizes": [[2, 2], [4, 2]],
    "script": "widget.js",
    "config": {
      "fields": [
        {"key": "label", "type": "text", "label": "标题", "default": "设备"},
        {"key": "refreshMin", "type": "number", "label": "刷新分钟", "default": 10,
         "min": 1, "max": 120},
        {"key": "compact", "type": "bool", "label": "紧凑", "default": false},
        {"key": "mode", "type": "select", "label": "模式", "default": "a",
         "options": ["a", "b"]}
      ]
    },
    "data": [{
      "id": "device",
      "type": "host",
      "query": "device.status",
      "events": ["device"]
    }],
    "actions": ["app.openPage"]
  }]
}
```

规则：

- `id` 使用小写点分标识；每个 `type` 必须以 `<id>.` 开头。
- `defaultSize` / `sizes` 每轴 1–4；`defaultSize` 必须包含在 `sizes` 中。
- `script` 必须是包内相对 `.js` 路径（不能是绝对路径或含 `..`）。
- `config.fields` 支持 `text`、`textarea`、`number`、`bool`、`select`、`file`、`folder`。
  `number` 可用 `min`/`max`；`select` 的 `options` 为字符串或 `{value,label}`。
- `data` 每项 `id` 在组件内唯一，类型为 `host` 或 `http`。
  `host` 需声明 `host.query.<query>`；事件需声明 `host.subscribe.<event>`。
  `http` 只能 HTTPS，需声明 `net.https.<host>`，`refreshSeconds` 30–86400，重定向被拒绝。
- `actions` 中的每个操作需声明 `host.invoke.<action>`。

### JavaScript 渲染

脚本导出 `render(ctx)`，返回 JSON UI 树：

```js
function render(ctx) {
  var device = ctx.data.device || {};
  var children = [
    {type: "text", role: "title", text: ctx.config.label || "设备"},
    {type: "text", role: "body",
     text: device.ok ? (device.connected ? "已连接" : "未连接") : "数据不可用"}
  ];
  if (ctx.files) {
    var note = ctx.files.readText("readme.txt");
    if (note) children.push({type: "text", role: "caption", text: note});
  }
  children.push({type: "button", role: "primary", text: "打开应用",
                 action: "app.openPage", args: {page: "messages"}});
  return {type: "column", gap: 6, children: children};
}
```

`ctx` 字段：

| 字段 | 说明 |
|---|---|
| `config` | 当前配置（缺省值已填充） |
| `data` | 声明的 host/http 数据快照，按 data.id 索引 |
| `dark` | 当前深色主题 |
| `width` / `height` | 卡片尺寸 |
| `type` | 组件 type |
| `files.readText(path)` / `files.writeText(path,text)` | 需 `files.read` / `files.write`；只允许文本扩展名和 4MB |
| `files.lastError()` | 最近一次文件错误 |

`files` 路径：

- `readme.txt` 或 `asset:readme.txt`：包目录（只读）。
- `data:notes.md`：`widget-data/<package-id>/`（可写）。
- 绝对路径：仅当位于“权限”对话框中授权的目录内；写权限还需 `files.write`。

UI 节点：

- 容器：`column`、`row`（`gap`，`children`）、`grid`（`columns` 1–12，`gap`，`children`）、`spacer`。
- 文本：`text`（`role`: `title` / `body` / `caption` / `accent` / `error` / `chip`，`align`）。
- 控件：`button`（`text`、`action`、`args`、`role: primary`）、`progress`（`value` 0–1 或 0–100）、`badge`、`divider`。
- 图片：`image`（`src` 为包内相对路径或 `asset:`，可给 `width`/`height`）。
- 样式只接受主题角色，不接受任意 QSS。

执行限制：

- 每次 `render` 最多 150ms；独立看门狗线程通过 `JS_SetInterruptHandler` 让 QuickJS 引擎中断，超时卡片显示“脚本超时”。
- 脚本最大 256KB；UI 树最大 12 层 / 256 节点。
- 使用 QuickJS-ng v0.18.0；每个组件引擎硬限制 **16MB 堆 / 1MB JS 栈**，超限抛异常。
- JS 在 GUI 线程执行；单次超时会短暂卡住界面，但不会无限占用内存。
- JS 只能拿到纯 JSON 快照和受控 `ctx.files` C 函数，没有 QObject、文件系统或任意网络对象。

### HTTP 数据源

```json
"data": [{
  "id": "weather",
  "type": "http",
  "url": "https://api.example.com/v1?city={{config.city}}",
  "method": "GET",
  "headers": {"Accept": "application/json"},
  "refreshSeconds": 600
}]
```

- URL 主机部分不能使用模板；`{{config.key}}` 只能出现在路径/查询中。
- 只允许 HTTPS、白名单主机、GET/POST；10 秒超时；响应 512KB 上限；拒绝重定向。
- JSON 响应直接放入 `ctx.data.<id>`；非 JSON 响应为 `{ok:true,text:...}`。
- 网络失败为 `{ok:false,error:...}`。

## 原生包

```json
{
  "apiVersion": 1,
  "id": "com.example.native",
  "name": "原生示例",
  "version": "1.0.0",
  "kind": "native",
  "provider": "provider.dll",
  "permissions": [],
  "widgets": [{
    "type": "com.example.native.hello",
    "title": "原生示例",
    "description": "C++ Widget Provider",
    "defaultSize": [2, 2],
    "sizes": [[2, 2], [4, 2]]
  }]
}
```

`provider.dll` 必须是 Qt 插件：

```cpp
#include "fennec/widget/widget_api.h"

class Provider final : public QObject, public fennec::widget::IWidgetProvider {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.fennectools.widget/2.0" FILE "provider.json")
    Q_INTERFACES(fennec::widget::IWidgetProvider)
public:
    int apiVersion() const override { return fennec::widget::kApiVersion; }
    QWidget* createWidget(const QString& type, const QJsonObject& config,
                          fennec::widget::IWidgetHost* host, QWidget* parent) override;
};
```

接口头文件：`pc/fennec_widget_api/include/fennec/widget/widget_api.h`。完整示例见
`pc/samples/native-widget`。

原生包加载规则：

- 默认不加载；导入后必须勾选“我信任此原生组件（以主程序权限运行）”。
- 首次创建磁贴时 `QPluginLoader` 加载并检查 IID 与 `apiVersion()`；不匹配显示错误。
- `PreventUnloadHint`：DLL 在进程内不会被安全卸载；**更新或删除原生包需重启应用**。
- 原生代码崩溃会带走主程序；没有进程隔离。只安装可信来源的 DLL。
- 使用与主程序相同的 Qt 6.8.3 / MSVC 2022 / `/MD` 工具链。

## 导入与发布

组件包管理入口：

- 负一屏设置 → “管理组件包…”
- 组件库底部 → “管理自定义组件…”

支持导入包含 `widget.json` 的文件夹，或 ZIP（`widget.json` 在根目录或单层文件夹内）。导入时：

- 文件夹/ ZIP 最大 64MB、2000 个文件、单文件 16MB。
- ZIP 额外拒绝绝对路径、`..`、符号链接、大小写重复、加密条目、压缩比 >100:1。
- 只允许 json/js/图片/字体/文本/许可证等资产；`.dll` 仅供 native 包。
- 导入后仍需权限确认才会启用。

发布包不包含用户组件。开发者可把示例目录复制到配置目录的 `widgets/<id>` 下测试；`widgets.json` 会在启动时补一条停用记录。

## 故障排查

- 磁贴显示“组件暂不可用”：包被停用、权限未授权、加载失败或被删除。
- “脚本超时”：检查死循环；单次渲染应远低于 150ms。
- “界面树无效”：`render` 必须返回对象，节点/深度不能超限。
- 原生包“API 版本不兼容”：重新用当前 `widget_api.h` 编译 provider。
- 原生包无法删除：DLL 已加载，关闭应用后删除目录或重新导入。