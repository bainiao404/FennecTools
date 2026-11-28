<script setup>
import MiIcon from './MiIcon.vue'

defineProps({
  items: { type: Array, required: true },
  active: { type: String, required: true },
  connected: { type: Boolean, default: true },
  device: { type: String, default: 'Xiaomi Pad 5 Pro' },
  transport: { type: String, default: '蓝牙 RFCOMM' },
  latency: { type: String, default: '18 ms' },
})
defineEmits(['select'])
</script>

<template>
  <aside class="side">
    <div class="scroll">
      <template v-for="group in [...new Set(items.map((i) => i.group))]" :key="group">
        <div class="g-label">{{ group }}</div>
        <button
          v-for="item in items.filter((i) => i.group === group)"
          :key="item.id"
          class="nav-item"
          :class="{ on: item.id === active }"
          type="button"
          @click="$emit('select', item.id)"
        >
          <span class="nav-ic" :style="{ color: item.id === active ? 'var(--accent)' : item.color }">
            <MiIcon :name="item.icon" :size="19" />
          </span>
          <span class="nav-tx">{{ item.label }}</span>
          <span v-if="item.badge" class="nav-badge" :class="item.badgeTone">{{ item.badge }}</span>
        </button>
      </template>
    </div>

    <footer class="foot">
      <div class="status-card">
        <div class="s-row">
          <span class="status-dot" :class="connected ? 'ok' : ''" />
          <span class="s-state">{{ connected ? '已连接' : '未连接' }}</span>
          <span class="s-lat" v-if="connected">{{ latency }}</span>
        </div>
        <div class="s-dev">{{ connected ? device : '等待设备' }}</div>
        <div class="s-meta">
          <span class="mi-tag" :class="connected ? 'ok' : ''">{{ connected ? transport : '待连接' }}</span>
        </div>
      </div>
      <div class="foot-note">MIUI 设计语言 · 桌面适配参考稿</div>
    </footer>
  </aside>
</template>

<style scoped>
.side {
  width: var(--sidebar-w);
  flex: none;
  background: var(--sidebar);
  border-right: 1px solid var(--divider);
  display: flex;
  flex-direction: column;
  min-height: 0;
  z-index: 2;
}

.scroll { flex: 1; overflow-y: auto; padding: 16px 12px 8px; }

.g-label {
  font-size: 11px;
  font-weight: 600;
  letter-spacing: 0.5px;
  color: var(--text-3);
  padding: 6px 12px 7px;
  text-transform: uppercase;
}

.nav-item {
  width: 100%;
  display: flex;
  align-items: center;
  gap: 11px;
  border: none;
  border-radius: 12px;
  background: transparent;
  color: var(--text-2);
  padding: 10px 12px;
  margin-bottom: 2px;
  font-size: 13.5px;
  font-weight: 500;
  text-align: left;
  transition: background 0.15s, color 0.15s;
}
.nav-item:hover { background: var(--card-2); color: var(--text-1); }
.nav-item.on {
  background: var(--accent-tint);
  color: var(--accent);
  font-weight: 600;
}
.nav-ic { display: flex; flex: none; }
.nav-tx { flex: 1; min-width: 0; }
.nav-badge {
  font-size: 10px;
  font-weight: 700;
  color: #fff;
  background: var(--danger);
  border-radius: var(--r-pill);
  padding: 1px 6px;
}
.nav-badge.warn { background: var(--warn); }
.nav-badge.accent { background: var(--accent); }

.foot { padding: 10px 12px 14px; border-top: 1px solid var(--divider); }
.status-card {
  background: var(--card);
  border-radius: 14px;
  box-shadow: var(--shadow-card);
  padding: 12px;
}
.s-row { display: flex; align-items: center; gap: 7px; }
.s-state { font-size: 12px; font-weight: 600; }
.s-lat { margin-left: auto; font-size: 11px; color: var(--text-3); font-family: "Cascadia Mono", Consolas, monospace; }
.s-dev {
  font-size: 13px;
  font-weight: 600;
  margin: 7px 0 8px;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}
.s-meta { display: flex; }
.foot-note { text-align: center; font-size: 10px; color: var(--text-3); margin-top: 10px; }

@media (max-width: 1080px) {
  .side { width: 76px; }
  .g-label, .nav-tx, .nav-badge, .foot-note, .s-dev, .s-meta { display: none; }
  .nav-item { justify-content: center; padding: 11px 0; }
  .status-card { padding: 9px; }
  .s-row { justify-content: center; }
  .s-lat, .s-state { display: none; }
}
</style>