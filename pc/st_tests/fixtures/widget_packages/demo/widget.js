function render(ctx) {
  var device = ctx.data.device || {};
  var label = ctx.config.label || "设备";
  var status;
  if (!device.ok) {
    status = "数据不可用";
  } else if (device.connected) {
    status = device.deviceName || "已连接";
  } else {
    status = device.deviceName || "未连接";
  }

  var children = [
    {type: "text", role: "title", text: label},
    {type: "text", role: "body", text: status}
  ];
  if (ctx.config.showDetail && device.ok) {
    var transport = device.transport || "未连接";
    children.push({type: "badge", text: transport});
  }
  if (ctx.files) {
    var asset = ctx.files.readText("readme.txt");
    if (asset) children.push({type: "text", role: "caption", text: asset});
  }
  children.push({type: "text", role: "caption",
                 text: "刷新间隔 " + (ctx.config.refreshMin || 10) + " 分钟"});
  children.push({type: "button", role: "primary", text: "打开应用",
                 action: "app.openPage", args: {page: "messages"}});
  return {type: "column", gap: 6, children: children};
}