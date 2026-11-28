<script setup>
import MiIcon from './MiIcon.vue'

defineProps({
  appTitle: { type: String, default: 'SimpleTouch Agent' },
  version: { type: String, default: '0.39.0' },
  connected: { type: Boolean, default: true },
  transport: { type: String, default: '蓝牙' },
  dark: { type: Boolean, default: false },
})
defineEmits(['toggle-dark'])
</script>

<template>
  <header class="titlebar">
    <div class="brand">
      <div class="logo"><MiIcon name="touch" :size="19" /></div>
      <span class="name">{{ appTitle }}</span>
      <span class="ver">v{{ version }}</span>
    </div>

    <div class="conn" :class="{ off: !connected }">
      <span class="status-dot" :class="connected ? 'ok' : ''" />
      <span>{{ connected ? '已连接' : '未连接' }}</span>
      <span v-if="connected" class="conn-sub">· {{ transport }}</span>
    </div>

    <div class="actions">
      <button class="tbtn" type="button" title="切换浅色/深色" @click="$emit('toggle-dark')">
        <MiIcon :name="dark ? 'sun' : 'moon'" :size="15" />
      </button>
      <span class="sep" />
      <button class="tbtn win" type="button" title="最小化"><MiIcon name="minus" :size="15" /></button>
      <button class="tbtn win" type="button" title="最大化"><MiIcon name="maximize" :size="14" /></button>
      <button class="tbtn win close" type="button" title="关闭"><MiIcon name="close" :size="15" /></button>
    </div>
  </header>
</template>

<style scoped>
.titlebar {
  height: var(--titlebar-h);
  flex: none;
  display: flex;
  align-items: center;
  gap: 14px;
  padding: 0 10px 0 14px;
  background: var(--titlebar);
  backdrop-filter: blur(20px) saturate(1.25);
  border-bottom: 1px solid var(--divider);
  user-select: none;
}

.brand { display: flex; align-items: center; gap: 9px; min-width: 0; }
.logo {
  width: 28px;
  height: 28px;
  border-radius: 9px;
  background: var(--accent);
  color: #fff;
  display: flex;
  align-items: center;
  justify-content: center;
  box-shadow: 0 3px 8px rgba(52, 130, 255, 0.35);
}
.name { font-size: 13px; font-weight: 600; letter-spacing: 0.1px; white-space: nowrap; }
.ver {
  font-size: 10px;
  font-weight: 600;
  color: var(--text-2);
  background: transparent;
  padding: 2px 2px 2px 4px;
}

.conn {
  margin-left: auto;
  display: flex;
  align-items: center;
  gap: 7px;
  font-size: 12px;
  font-weight: 500;
  color: var(--text-2);
  background: transparent;
  padding: 5px 2px 5px 4px;
}
.conn.off { color: var(--text-2); }
.conn-sub { color: var(--text-3); }

.actions { display: flex; align-items: center; gap: 2px; }
.sep { width: 1px; height: 16px; background: var(--divider); margin: 0 6px; }

.tbtn {
  width: 30px;
  height: 30px;
  border: none;
  border-radius: 8px;
  background: transparent;
  color: var(--text-2);
  display: flex;
  align-items: center;
  justify-content: center;
  transition: background 0.15s, color 0.15s;
}
.tbtn:hover { background: var(--card-2); color: var(--text-1); }
.tbtn.win { width: 38px; border-radius: 6px; }
.tbtn.close:hover { background: #c42b1c; color: #fff; }
</style>