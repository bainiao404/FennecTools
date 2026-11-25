<script setup>
import MiIcon from './MiIcon.vue'

/* 顶部系统状态栏：time 左 / 图标右，随 dark 翻色 */
defineProps({ dark: { type: Boolean, default: false } })
</script>

<template>
  <div class="statusbar" :class="{ dark }">
    <span class="time">14:32</span>
    <span class="icons">
      <MiIcon name="wifi" :size="13" />
      <MiIcon name="bt" :size="13" />
      <MiIcon name="battery" :size="16" />
    </span>
  </div>
</template>

<style scoped>
.statusbar {
  position: absolute;
  top: 0;
  left: 0;
  right: 0;
  height: 30px;
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 0 18px;
  font-size: 12px;
  font-weight: 600;
  color: var(--text-1);
  z-index: 40;
  pointer-events: none;
}
.statusbar.dark { color: rgba(255, 255, 255, 0.88); }
.time { letter-spacing: 0.4px; }
.icons { display: flex; align-items: center; gap: 5px; }
</style>
