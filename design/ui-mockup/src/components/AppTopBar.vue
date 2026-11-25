<script setup>
import MiIcon from './MiIcon.vue'
import StatusBadge from './StatusBadge.vue'

defineProps({
  title: { type: String, required: true },
  state: { type: String, default: 'connected' },
  transparent: { type: Boolean, default: false }, /* 沉浸式（画布页融合背景） */
})
</script>

<template>
  <header class="topbar" :class="{ transparent }">
    <button class="menu-btn" aria-label="打开抽屉">
      <MiIcon name="menu" :size="22" />
    </button>
    <div class="title-wrap">
      <span class="title">{{ title }}</span>
      <StatusBadge :state="state" />
    </div>
    <div class="actions"><slot /></div>
  </header>
</template>

<style scoped>
.topbar {
  display: flex;
  align-items: center;
  gap: 10px;
  height: 56px;
  padding: 0 16px;
  background: var(--glass);
  backdrop-filter: blur(20px);
  -webkit-backdrop-filter: blur(20px);
  flex: none;
}
.topbar.transparent { background: transparent; backdrop-filter: none; -webkit-backdrop-filter: none; }

.menu-btn {
  width: 40px;
  height: 40px;
  border: none;
  border-radius: 50%;
  background: transparent;
  color: inherit;
  display: flex;
  align-items: center;
  justify-content: center;
  cursor: pointer;
  flex: none;
}
.menu-btn:active { background: var(--card-2); }

.title-wrap { display: flex; align-items: center; gap: 10px; flex: 1; min-width: 0; }
.title { font-size: 17px; font-weight: 600; }
.actions { display: flex; align-items: center; gap: 8px; }
</style>
