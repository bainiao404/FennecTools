function render(ctx) {
  var demo = ctx.data.device || {};
  return {
    type: "column",
    gap: 4,
    children: [
      {type: "text", role: "title", text: ctx.config.label || "时钟"},
      {type: "text", role: "caption", text: demo.ok ? "宿主可用" : "示例组件"}
    ]
  };
}
