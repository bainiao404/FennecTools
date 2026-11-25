<script setup>
/* 触摸板拟物面：复刻现网 0.20.1 黑色拟物风
   炭黑 #212226 定值 + 顶缘内凹阴影 + 细密点阵 + 四角取景角标 + 底部手势提示 */

defineProps({
  hint: {
    type: String,
    default: '单指移动 / 点按左键 · 双指点按右键 · 双指滑动滚轮',
  },
})
</script>

<template>
  <div class="touchpad">
    <i class="corner tl" /><i class="corner tr" /><i class="corner bl" /><i class="corner br" />
    <span class="hint">{{ hint }}</span>
  </div>
</template>

<style scoped>
.touchpad {
  position: relative;
  width: 100%;
  height: 100%;
  background:
    radial-gradient(rgba(255, 255, 255, 0.1) 1.1px, transparent 1.1px) 0 0 / 11px 11px,
    #212226;
  border-radius: 18px;
  box-shadow:
    inset 0 14px 22px -10px rgba(0, 0, 0, 0.5),
    inset 0 -6px 14px -8px rgba(255, 255, 255, 0.05),
    0 4px 16px rgba(0, 0, 0, 0.35);
}
.corner {
  position: absolute;
  width: 12px;
  height: 12px;
  border-color: rgba(255, 255, 255, 0.38);
  border-style: solid;
  border-width: 0;
}
.corner.tl { top: 13px; left: 13px; border-top-width: 2px; border-left-width: 2px; border-top-left-radius: 4px; }
.corner.tr { top: 13px; right: 13px; border-top-width: 2px; border-right-width: 2px; border-top-right-radius: 4px; }
.corner.bl { bottom: 13px; left: 13px; border-bottom-width: 2px; border-left-width: 2px; border-bottom-left-radius: 4px; }
.corner.br { bottom: 13px; right: 13px; border-bottom-width: 2px; border-right-width: 2px; border-bottom-right-radius: 4px; }

.hint {
  position: absolute;
  bottom: 12px;
  left: 0;
  right: 0;
  text-align: center;
  font-size: 11px;
  color: rgba(255, 255, 255, 0.45);
  pointer-events: none;
}
</style>
