function render(ctx) {
  var now = new Date();
  function pad(value) { return value < 10 ? "0" + value : "" + value; }
  var time = pad(now.getHours()) + ":" + pad(now.getMinutes());
  if (ctx.config.showSeconds) time += ":" + pad(now.getSeconds());
  return {
    type: "column",
    gap: 4,
    children: [
      {type: "text", role: "title", text: ctx.config.label || "JS 时钟"},
      {type: "text", role: "body", text: time},
      {type: "text", role: "caption", text: "由声明式 JavaScript 组件渲染"}
    ]
  };
}