<script setup>
import { computed, reactive, ref } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import MiSwitch from '../components/MiSwitch.vue'
import PageHeader from '../components/PageHeader.vue'

const s = reactive({ autoScroll: true })
const query = ref('')
const filter = ref('ALL')

const FILTERS = [
  { id: 'ALL', label: '全部' },
  { id: 'INFO', label: 'INFO' },
  { id: 'WARN', label: 'WARN' },
  { id: 'ERROR', label: 'ERROR' },
]

const LOGS = [
  ['14:32:10', 'INFO', 'CLIPBOARD_SET 148B → phone · 文本已推送'],
  ['14:32:07', 'INFO', 'FILE_DATA tid=3 1024/1024 · 设计稿_v3.pdf'],
  ['14:32:01', 'INFO', 'LAN heartbeat · 5 s · rtt 4 ms'],
  ['14:31:58', 'INFO', 'AUTH mode=TOKEN device=pad5pro · 令牌命中'],
  ['14:31:57', 'INFO', 'RFCOMM session established · caps=0xFFFF'],
  ['14:31:56', 'INFO', 'HELLO ver=1.12 name=「Xiaomi Pad 5 Pro」'],
  ['14:31:55', 'INFO', 'READY · latency P50=18ms P95=41ms'],
  ['14:31:52', 'WARN', 'AUDIO_STAT underrun=2 · bufferedMs=57'],
  ['14:31:50', 'INFO', 'Audio mirror started · AAC-LC 128 kbps'],
  ['14:31:44', 'INFO', 'Injection worker ready · ViGEmBus 1.22'],
  ['14:31:40', 'ERROR', 'RFCOMM service lookup empty · retry in 1 s'],
  ['14:31:39', 'INFO', 'Agent started · config=%LOCALAPPDATA%\\SimpleTouch\\Agent'],
]

const visible = computed(() =>
  LOGS.filter((l) => filter.value === 'ALL' || l[1] === filter.value)
    .filter((l) => !query.value || l[2].toLowerCase().includes(query.value.toLowerCase())),
)

const DIAG = `SimpleTouch Agent 0.39.0
protocol v1.12 · Qt 6.8.3 · Windows 10 19044
session: connected · LAN 192.168.98.12:47821
caps: 0xFFFF · gamepad ready · audio ready · mic ready
config: %LOCALAPPDATA%\\SimpleTouch\\Agent`
</script>

<template>
  <div class="page-body">
    <PageHeader
      title="日志"
      subtitle="运行日志仅保存在当前进程内（最近 1,000 条）；诊断摘要可一键复制到剪贴板。"
    >
      <template #actions>
        <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button"><MiIcon name="trash" :size="14" />清空</button>
        <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button"><MiIcon name="folder-open" :size="14" />配置目录</button>
        <button class="mi-btn mi-btn-outline mi-btn-sm" type="button"><MiIcon name="copy" :size="14" />复制诊断</button>
      </template>
    </PageHeader>

    <div class="grid-2">
      <section class="mi-card log-card">
        <div class="toolbar">
          <div class="filters">
            <button
              v-for="f in FILTERS"
              :key="f.id"
              class="mi-chip"
              :class="{ on: filter === f.id }"
              type="button"
              @click="filter = f.id"
            >{{ f.label }}</button>
          </div>
          <div class="search">
            <MiIcon name="search" :size="14" />
            <input v-model="query" class="search-input" placeholder="搜索日志…" />
          </div>
        </div>

        <div class="console t-mono">
          <div v-for="(l, i) in visible" :key="i" class="log-line">
            <span class="ln">{{ String(i + 1).padStart(2, '0') }}</span>
            <span class="lt">{{ l[0] }}</span>
            <span class="lv" :class="l[1].toLowerCase()">{{ l[1] }}</span>
            <span class="lm">{{ l[2] }}</span>
          </div>
          <div v-if="!visible.length" class="no-log">没有匹配的日志</div>
        </div>

        <div class="log-foot">
          <span>{{ visible.length }} 条 · 仅内存</span>
          <label class="auto">
            <span>自动滚动</span>
            <MiSwitch v-model="s.autoScroll" />
          </label>
        </div>
      </section>

      <div class="stack">
        <section class="mi-card">
          <div class="card-head"><div class="title">会话信息</div><span class="mi-tag ok">已连接</span></div>
          <div class="info-row"><span>版本</span><b class="t-mono">0.39.0 · Qt 6.8.3</b></div>
          <div class="info-row"><span>协议</span><b class="t-mono">v1.12 · caps 0xFFFF</b></div>
          <div class="info-row"><span>连接</span><b>蓝牙 + 局域网</b></div>
          <div class="info-row"><span>配置目录</span><b class="t-mono ellip">%LOCALAPPDATA%\SimpleTouch\Agent</b></div>
          <div class="info-row"><span>运行时长</span><b class="t-mono">00:42:17</b></div>
        </section>

        <section class="mi-card diag">
          <div class="card-head">
            <div class="title">诊断摘要</div>
            <span class="t-cap">不含剪贴板内容/令牌</span>
          </div>
          <pre class="diag-text t-mono">{{ DIAG }}</pre>
          <div class="diag-foot">
            <button class="mi-btn mi-btn-outline mi-btn-sm" type="button"><MiIcon name="copy" :size="14" />复制摘要</button>
          </div>
        </section>

        <section class="mi-card level-card">
          <div class="level-row">
            <span class="mi-tag accent">INFO</span>
            <span>常规事件与状态转换</span>
            <b>10</b>
          </div>
          <div class="level-row">
            <span class="mi-tag warn">WARN</span>
            <span>可恢复异常（欠载/重试）</span>
            <b>1</b>
          </div>
          <div class="level-row">
            <span class="mi-tag danger">ERROR</span>
            <span>需要人工关注的失败</span>
            <b>1</b>
          </div>
        </section>
      </div>
    </div>
  </div>
</template>

<style scoped>
.log-card { display: flex; flex-direction: column; overflow: hidden; min-height: 560px; }
.toolbar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  padding: 14px 16px 12px;
  border-bottom: 1px solid var(--divider);
}
.filters { display: flex; gap: 5px; }
.filters .mi-chip { padding: 5px 11px; font-size: 11px; }
.search {
  display: flex;
  align-items: center;
  gap: 7px;
  background: var(--card-2);
  border-radius: var(--r-pill);
  padding: 6px 12px;
  color: var(--text-3);
  width: 190px;
}
.search-input {
  border: none;
  background: transparent;
  outline: none;
  color: var(--text-1);
  font-size: 11.5px;
  width: 100%;
}

.console {
  flex: 1;
  background: var(--console-bg);
  margin: 0;
  padding: 12px 14px;
  overflow-y: auto;
  display: flex;
  flex-direction: column;
  gap: 1px;
  min-height: 0;
}
.log-line {
  display: grid;
  grid-template-columns: 24px 58px 42px minmax(0, 1fr);
  gap: 9px;
  align-items: baseline;
  padding: 5px 6px;
  border-radius: 6px;
  font-size: 11px;
  line-height: 1.5;
}
.log-line:hover { background: rgba(255, 255, 255, 0.05); }
.ln { color: rgba(255, 255, 255, 0.22); text-align: right; }
.lt { color: rgba(255, 255, 255, 0.34); }
.lv { font-size: 9px; font-weight: 700; letter-spacing: 0.4px; color: #6aa6ff; }
.lv.warn { color: #ffb340; }
.lv.error { color: #ff6961; }
.lm { color: var(--console-text); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.no-log { color: rgba(255, 255, 255, 0.3); font-size: 11px; padding: 24px; text-align: center; }

.log-foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 9px 16px;
  border-top: 1px solid var(--divider);
  font-size: 11px;
  color: var(--text-3);
}
.auto { display: flex; align-items: center; gap: 8px; }

.info-row {
  display: flex;
  justify-content: space-between;
  gap: 12px;
  padding: 9px 18px;
  font-size: 12px;
}
.info-row + .info-row { border-top: 1px solid var(--divider); }
.info-row span { color: var(--text-2); flex: none; }
.info-row b { font-weight: 600; text-align: right; min-width: 0; }
.ellip { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }

.diag-text {
  margin: 0 18px;
  padding: 12px;
  background: var(--card-2);
  border-radius: 11px;
  font-size: 10.5px;
  line-height: 1.7;
  color: var(--text-2);
  white-space: pre-wrap;
  word-break: break-all;
}
.diag-foot { padding: 10px 18px 15px; }

.level-row {
  display: flex;
  align-items: center;
  gap: 9px;
  padding: 9px 18px;
  font-size: 11.5px;
}
.level-row + .level-row { border-top: 1px solid var(--divider); }
.level-row span:nth-child(2) { flex: 1; color: var(--text-2); }
.level-row b { font-size: 13px; }
</style>