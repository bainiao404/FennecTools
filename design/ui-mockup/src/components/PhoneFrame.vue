<script setup>
import StatusBar from './StatusBar.vue'

/* 设备外框：竖屏 400×848 / 横屏 880×436（内容区）
   dark = 状态栏翻白（深色画布页） */
defineProps({
  orient: { type: String, default: 'portrait' },
  dark: { type: Boolean, default: false },
})
</script>

<template>
  <div class="device" :class="orient">
    <div class="screen">
      <StatusBar :dark="dark" />
      <div class="viewport" :class="{ dark }">
        <slot />
      </div>
    </div>
  </div>
</template>

<style scoped>
.device {
  background: #0b0b0d;
  padding: 11px;
  box-shadow: var(--shadow-float), 0 0 0 1px rgba(255, 255, 255, 0.06);
}
.device, .screen { border-radius: 44px; }
.screen {
  position: relative;
  overflow: hidden;
  background: var(--bg);
  color: var(--text-1);
}
.viewport {
  position: absolute;
  inset: 0;
  padding-top: 30px;
  overflow: hidden;
  display: flex;
  flex-direction: column;
}
/* 尺寸 */
.device.portrait { padding: 12px; }
.device.portrait .screen { width: 402px; height: 852px; border-radius: 42px; }
.device.landscape { padding: 9px; }
.device.landscape .screen { width: 880px; height: 436px; border-radius: 34px; }
</style>
