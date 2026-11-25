<script setup>
import MiIcon from './MiIcon.vue'

defineProps({
  /* connected | listening | stopped */
  state: { type: String, default: 'stopped' },
  label: { type: String, default: '' },
})

const META = {
  connected: { text: '已连接', color: 'var(--ok)', tint: 'var(--ok-tint)' },
  listening: { text: '监听中', color: 'var(--warn)', tint: 'var(--warn-tint)' },
  stopped: { text: '未监听', color: 'var(--text-3)', tint: 'var(--card-2)' },
}
</script>

<template>
  <span class="badge" :style="{ background: META[state].tint, color: META[state].color }">
    <span class="dot" :style="{ background: META[state].color }" />
    {{ label || META[state].text }}
  </span>
</template>

<style scoped>
.badge {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  border-radius: var(--r-pill);
  font-size: 12px;
  font-weight: 600;
  padding: 5px 12px;
  line-height: 1;
}
.dot { width: 7px; height: 7px; border-radius: 50%; }
</style>
