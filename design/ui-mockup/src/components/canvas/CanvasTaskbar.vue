<script setup>
/* 画布任务栏 dock（MIUI 化深色）：PC 任务栏镜像图标 + 前台指示条 + 堆叠角标 */

const APPS = [
  { id: 'chrome', bg: '#e8eaed', fg: '#1a73e8', glyph: 'C', front: true },
  { id: 'code', bg: '#2eaadc', fg: '#fff', glyph: 'VS' },
  { id: 'files', bg: '#ffd043', fg: '#8a6d00', glyph: 'F' },
  { id: 'music', bg: '#b26ad4', fg: '#fff', glyph: 'M' },
  { id: 'wps', bg: '#e6504d', fg: '#fff', glyph: 'W' },
  { id: 'term', bg: '#2d2f33', fg: '#7bf1a8', glyph: '>' },
  { id: 'stack', bg: '#eceff1', fg: '#607d8b', glyph: 'S', badge: 3 },
  { id: 'pinned', bg: 'transparent', fg: 'rgba(255,255,255,0.4)', glyph: '', pinned: true },
]
</script>

<template>
  <div class="dock">
    <div
      v-for="a in APPS"
      :key="a.id"
      class="tile"
      :class="{ front: a.front, pinned: a.pinned }"
    >
      <div class="icon" :style="{ background: a.bg, color: a.fg }">{{ a.glyph }}</div>
      <span v-if="a.badge" class="badge">{{ a.badge }}</span>
      <i v-if="a.front" class="bar" />
    </div>
  </div>
</template>

<style scoped>
.dock {
  display: flex;
  align-items: center;
  gap: 7px;
  padding: 7px 10px;
  background: rgba(20, 21, 25, 0.72);
  border: 1px solid rgba(255, 255, 255, 0.08);
  border-radius: 18px;
  backdrop-filter: blur(14px);
  -webkit-backdrop-filter: blur(14px);
  box-shadow: 0 6px 18px rgba(0, 0, 0, 0.35);
}
.tile { position: relative; width: 34px; display: flex; flex-direction: column; align-items: center; }
.icon {
  width: 30px;
  height: 30px;
  border-radius: 9px;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 13px;
  font-weight: 700;
}
.tile.pinned .icon {
  border: 1.4px dashed rgba(255, 255, 255, 0.3);
}
.tile:not(.front) .icon { opacity: 0.78; }
.bar {
  width: 14px;
  height: 2.6px;
  border-radius: 2px;
  background: var(--accent);
  margin-top: 3px;
}
.tile:not(.front) .bar { display: none; }
.badge {
  position: absolute;
  top: -5px;
  right: -4px;
  min-width: 15px;
  height: 15px;
  border-radius: var(--r-pill);
  background: var(--accent);
  color: #fff;
  font-size: 9.5px;
  font-weight: 700;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 0 4px;
  box-shadow: 0 0 0 2px rgba(20, 21, 25, 0.9);
}
</style>
