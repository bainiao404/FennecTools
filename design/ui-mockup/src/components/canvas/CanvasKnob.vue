<script setup>
/* 画布旋钮组件（MIUI 化深色）：刻度环 + 金属盘 + 指针 */

defineProps({
  size: { type: Number, default: 116 },
  selected: { type: Boolean, default: false },
})
</script>

<template>
  <div class="knob-wrap" :class="{ selected }" :style="{ width: size + 'px', height: size + 'px' }">
    <svg :width="size" :height="size" viewBox="0 0 120 120">
      <!-- 刻度环 -->
      <circle
        cx="60" cy="60" r="52"
        fill="none"
        stroke="rgba(255,255,255,0.22)"
        stroke-width="7"
        stroke-dasharray="1.6 5.2"
      />
      <!-- 金属盘 -->
      <defs>
        <linearGradient id="knobFace" x1="0" y1="0" x2="0" y2="1">
          <stop offset="0" stop-color="#33353b" />
          <stop offset="1" stop-color="#1e1f23" />
        </linearGradient>
      </defs>
      <circle cx="60" cy="60" r="42" fill="url(#knobFace)" stroke="rgba(255,255,255,0.12)" stroke-width="1" />
      <circle cx="60" cy="60" r="36" fill="none" stroke="rgba(255,255,255,0.06)" stroke-width="1" />
      <!-- 指针 -->
      <g transform="rotate(28 60 60)">
        <line x1="60" y1="26" x2="60" y2="40" stroke="var(--accent)" stroke-width="4" stroke-linecap="round" />
      </g>
      <circle cx="60" cy="60" r="5" fill="#fff" opacity="0.9" />
      <!-- 选中框 -->
      <rect
        v-if="selected"
        x="3" y="3" width="114" height="114" rx="26"
        fill="none" stroke="var(--accent)" stroke-width="1.6" stroke-dasharray="4 3"
      />
    </svg>
    <i v-if="selected" class="handle" />
  </div>
</template>

<style scoped>
.knob-wrap { position: relative; filter: drop-shadow(0 4px 10px rgba(0, 0, 0, 0.4)); }
.handle {
  position: absolute;
  right: -7px;
  bottom: -7px;
  width: 15px;
  height: 15px;
  border-radius: 50%;
  background: #fff;
  border: 2.5px solid var(--accent);
  box-shadow: 0 2px 6px rgba(0, 0, 0, 0.4);
}
</style>
