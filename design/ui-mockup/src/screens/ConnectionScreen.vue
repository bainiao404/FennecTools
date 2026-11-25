<script setup>
import MiIcon from '../components/MiIcon.vue'
import StatusBadge from '../components/StatusBadge.vue'
import AppTopBar from '../components/AppTopBar.vue'

const LOGS = [
  ['14:31:58', 'RFCOMM 监听中 · UUID 8b6d7c1a-…-3c4d'],
  ['14:32:01', 'PC 已连接 · DESKTOP-5700G（caps=0x1FFF）'],
  ['14:32:07', 'HELLO ver=1.9 name=「Xiaomi Pad 5 Pro」'],
  ['14:32:07', 'READY · 延迟 P50=16.7ms P95=43ms'],
]

const ENTRIES = [
  { icon: 'touch', label: '触摸板', color: 'var(--accent)' },
  { icon: 'text', label: '文本', color: '#a66bff' },
  { icon: 'folder', label: '文件互传', color: '#ff9500' },
]
</script>

<template>
  <div class="conn">
    <AppTopBar title="连接" state="connected" />
<div class="mi-page body">
      <!-- 状态主卡 -->
    <div class="mi-card hero">
      <div class="hero-top">
        <div class="dev-ic"><MiIcon name="monitor" :size="34" /></div>
        <div class="hero-main">
          <div class="dev-name">DESKTOP-5700G</div>
          <div class="t-sub">已连接 00:42:17</div>
        </div>
      </div>
      <button class="mi-btn mi-btn-lg mi-btn-stop">
        <MiIcon name="power" :size="19" />
        停止监听
      </button>
    </div>

    <!-- MIUI 电池白名单引导（现网 M4 引导卡语义） -->
    <div class="mi-card guide">
      <div class="mi-row">
        <div class="mi-row-icon" style="color: var(--warn)">
          <MiIcon name="shield" :size="24" />
        </div>
        <div class="mi-row-main">
          <div class="mi-row-title">加入电池优化白名单</div>
          <div class="mi-row-sub">MIUI 后台清理可能断开连接，建议开启「无限制」</div>
        </div>
        <button class="mi-btn mi-btn-tint mi-btn-sm">去设置</button>
      </div>
    </div>

    <!-- 快捷入口：彩色图标直达，无背景容器 -->
    <div class="mi-card entries">
      <button v-for="e in ENTRIES" :key="e.label" class="entry">
        <span class="e-ic" :style="{ color: e.color }"><MiIcon :name="e.icon" :size="30" /></span>
        <span class="e-lb">{{ e.label }}</span>
      </button>
    </div>

    <!-- 日志 -->
    <div class="mi-card log-card">
      <div class="log-head">
        <span class="t-h2" style="font-size: 15px">运行日志</span>
        <span class="t-cap">最近 50 条</span>
      </div>
      <div class="log-body t-mono">
        <div v-for="l in LOGS" :key="l[0]" class="log-line">
          <span class="lg-t">{{ l[0] }}</span>{{ l[1] }}
        </div>
      </div>
    </div>
    </div>
  </div>
</template>

<style scoped>
.conn { flex: 1; display: flex; flex-direction: column; background: var(--bg); }
.body { flex: 1; overflow-y: auto; }

.hero { padding: 18px; margin-bottom: 14px; }
.hero-top { display: flex; align-items: center; gap: 14px; margin-bottom: 18px; }
.dev-ic {
  width: 44px;
  height: 44px;
  display: flex;
  align-items: center;
  justify-content: center;
  color: var(--accent);
  flex: none;
}
.hero-main { flex: 1; min-width: 0; }
.dev-name { font-size: 17px; font-weight: 700; margin-bottom: 3px; }

/* 停止=实心危险色块（扎实反馈） */
.mi-btn-stop { background: var(--danger); color: #fff; }

.entries {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  padding: 16px 6px;
  margin-bottom: 14px;
}
.entry {
  border: none;
  background: transparent;
  font-family: inherit;
  cursor: pointer;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 9px;
  padding: 6px 0;
}
.e-ic {
  height: 46px;
  display: flex;
  align-items: center;
  justify-content: center;
}
.e-lb { font-size: 13px; font-weight: 500; color: var(--text-1); }

.log-card { overflow: hidden; }
.log-head {
  display: flex; align-items: center; justify-content: space-between;
  padding: 14px 18px 10px;
}
.log-body { padding: 0 18px 14px; display: flex; flex-direction: column; gap: 7px; }
.log-line { font-size: 11px; color: var(--text-2); }
.lg-t { color: var(--text-3); margin-right: 8px; }
</style>