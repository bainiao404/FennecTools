<script setup>
/* 画布方向摇杆（MIUI 化深色）：四箭头 + 中心钮 + 跟随点 */

defineProps({
  size: { type: Number, default: 130 },
  selected: { type: Boolean, default: false },
})
</script>

<template>
  <div class="joy" :class="{ selected }" :style="{ width: size + 'px', height: size + 'px' }">
    <svg :width="size" :height="size" viewBox="0 0 130 130">
      <circle cx="65" cy="65" r="60" fill="rgba(255,255,255,0.045)" stroke="rgba(255,255,255,0.12)" stroke-width="1.4" />
      <!-- 四向箭头 -->
      <g stroke="rgba(255,255,255,0.6)" stroke-width="3.4" stroke-linecap="round" stroke-linejoin="round" fill="none">
        <path d="M65 12l-6.5 9h13z" fill="rgba(255,255,255,0.6)" stroke="none" />
        <path d="M65 118l-6.5-9h13z" fill="rgba(255,255,255,0.6)" stroke="none" />
        <path d="M12 65l9-6.5v13z" fill="rgba(255,255,255,0.6)" stroke="none" />
        <path d="M118 65l-9-6.5v13z" fill="rgba(255,255,255,0.6)" stroke="none" />
      </g>
      <!-- 中心钮 -->
      <circle cx="65" cy="65" r="24" fill="url(#joyFace)" stroke="rgba(255,255,255,0.16)" stroke-width="1.2" />
      <defs>
        <linearGradient id="joyFace" x1="0" y1="0" x2="0" y2="1">
          <stop offset="0" stop-color="#34363c" />
          <stop offset="1" stop-color="#212227" />
        </linearGradient>
      </defs>
      <circle cx="72" cy="58" r="7" fill="#fff" opacity="0.22" />
      <rect
        v-if="selected"
        x="3" y="3" width="124" height="124" rx="30"
        fill="none" stroke="var(--accent)" stroke-width="1.6" stroke-dasharray="4 3"
      />
    </svg>
    <i v-if="selected" class="handle" />
  </div>
</template>

<style scoped>
.joy { position: relative; filter: drop-shadow(0 4px 12px rgba(0, 0, 0, 0.4)); }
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
