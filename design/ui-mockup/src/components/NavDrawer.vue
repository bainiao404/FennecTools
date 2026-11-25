<script setup>
import MiIcon from './MiIcon.vue'

/* 全局抽屉（0.9.0 语义）：磨砂面板 + 右侧圆角 + 门控灰显
   active: 当前高亮项 id */

defineProps({
  active: { type: String, default: 'connection' },
})

const items = [
  { id: 'connection', icon: 'link', label: '连接', on: true, color: '#3482ff' },
  { id: 'workspace', icon: 'touch', label: '触摸板', on: true, color: '#3482ff' },
  { id: 'text', icon: 'text', label: '文本', on: true, color: '#a66bff' },
  { id: 'files', icon: 'folder', label: '文件互传', on: true, color: '#ff9500' },
  { id: 'audio', icon: 'audio', label: '音频输出', on: false, color: '#00c2b2' },
  { id: 'clipboard', icon: 'clipboard', label: '剪贴板', on: true, color: '#35c759' },
  { id: 'settings', icon: 'settings', label: '设置', on: true, color: '#8e8e93' },
]
</script>

<template>
  <div class="drawer-layer">
    <div class="scrim" />
    <aside class="panel">
      <div class="brand">
        <div class="logo"><MiIcon name="touch" :size="22" /></div>
        <div>
          <div class="app-name">SimpleTouch</div>
          <div class="app-sub">蓝牙外设 · 已连接</div>
        </div>
      </div>

      <nav class="items">
        <button
          v-for="it in items"
          :key="it.id"
          class="item"
          :class="{ active: it.id === active, off: !it.on }"
          type="button"
        >
          <span class="ic" :style="{ color: it.on ? it.color : undefined }"><MiIcon :name="it.icon" :size="20" /></span>
          <span class="lb">{{ it.label }}</span>
          <span v-if="!it.on" class="tag">连接后可用</span>
        </button>
      </nav>

      <footer class="foot">SimpleTouch · v0.31.0</footer>
    </aside>
  </div>
</template>

<style scoped>
.drawer-layer { position: absolute; inset: 0; z-index: 60; }
.scrim {
  position: absolute;
  inset: 0;
  background: var(--scrim);
  backdrop-filter: blur(3px);
  -webkit-backdrop-filter: blur(3px);
}
.panel {
  position: absolute;
  top: 0;
  bottom: 0;
  left: 0;
  width: 278px;
  display: flex;
  flex-direction: column;
  background: var(--glass);
  backdrop-filter: blur(32px);
  -webkit-backdrop-filter: blur(32px);
  border-radius: 0 26px 26px 0;
  box-shadow: var(--shadow-float);
  animation: slide-in 0.22s cubic-bezier(0.3, 1.1, 0.4, 1);
}
@keyframes slide-in {
  from { transform: translateX(-40px); opacity: 0; }
}

.brand {
  display: flex;
  align-items: center;
  gap: 12px;
  padding: 46px 20px 18px;
}
.logo {
  width: 42px;
  height: 42px;
  border-radius: 14px;
  background: linear-gradient(135deg, var(--accent), #6fa4ff);
  color: #fff;
  display: flex;
  align-items: center;
  justify-content: center;
  flex: none;
}
.app-name { font-size: 16px; font-weight: 700; }
.app-sub { font-size: 12px; color: var(--text-2); margin-top: 2px; }

.items { flex: 1; padding: 6px 12px; overflow-y: auto; }
.item {
  display: flex;
  align-items: center;
  gap: 14px;
  width: 100%;
  border: none;
  background: transparent;
  border-radius: 16px;
  padding: 12px 14px;
  margin-bottom: 2px;
  font-family: inherit;
  font-size: 15px;
  font-weight: 500;
  color: var(--text-1);
  cursor: pointer;
  text-align: left;
}
.item.active { background: var(--accent-tint); color: var(--accent); font-weight: 600; }
.item.off { color: var(--text-3); cursor: default; }
.ic { display: flex; flex: none; }
.lb { flex: 1; }
.tag {
  font-size: 10px;
  color: var(--text-3);
  background: var(--card-2);
  border-radius: var(--r-pill);
  padding: 3px 8px;
  flex: none;
}

.foot {
  padding: 16px 22px;
  font-size: 11px;
  color: var(--text-3);
}
</style>
