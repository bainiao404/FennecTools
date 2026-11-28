<script setup>
import { reactive } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import PageHeader from '../components/PageHeader.vue'

const props = defineProps({
  connected: { type: Boolean, default: true },
  transport: { type: String, default: '局域网 TCP' },
})
const emit = defineEmits(['update:connected', 'update:transport'])

const form = reactive({
  device: 'Xiaomi Pad 5 Pro',
  address: '',
  retries: 3,
  mode: 'auto',
})

const modes = [
  { id: 'auto', label: '自动' },
  { id: 'bt', label: '蓝牙' },
  { id: 'lan', label: '局域网' },
]

const METRICS = [
  { label: '往返延迟', value: '4 ms', sub: 'P50 · 局域网 TCP' },
  { label: '链路吞吐', value: '5.2 MiB/s', sub: '当前活动链路' },
  { label: '本次会话', value: '00:42:17', sub: '已传输 3 个文件' },
]

const ACTIVITY = [
  ['14:31:58', 'INFO', '局域网通道已认证 · 设备令牌命中'],
  ['14:31:57', 'INFO', '蓝牙 RFCOMM 会话建立 · caps=0xFFFF'],
  ['14:31:56', 'INFO', 'HELLO ver=1.12 name=「Xiaomi Pad 5 Pro」'],
  ['14:31:55', 'INFO', 'READY · 延迟 P50=4ms P95=11ms'],
]

function toggle() {
  emit('update:connected', !props.connected)
  emit('update:transport', props.connected ? '未连接' : '局域网 TCP')
}
</script>

<template>
  <div class="page-body">
    <PageHeader
      title="连接"
      subtitle="蓝牙 RFCOMM 与局域网 TCP 双通道；自动模式下优先局域网，断线自动回退。"
    >
      <template #actions>
        <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button">
          <MiIcon name="refresh" :size="15" />刷新设备
        </button>
        <button class="mi-btn" :class="connected ? 'mi-btn-ghost-danger' : 'mi-btn-primary'" type="button" @click="toggle">
          <MiIcon :name="connected ? 'power' : 'link'" :size="16" />
          {{ connected ? '断开连接' : '启动连接' }}
        </button>
      </template>
    </PageHeader>

    <div class="grid-2">
      <div class="stack">
        <!-- 状态主卡 -->
        <section class="mi-card hero" :class="{ off: !connected }">
          <div class="hero-glow" />
          <div class="hero-top">
            <div class="dev-ic"><MiIcon name="tablet" :size="30" /></div>
            <div class="hero-main">
              <div class="live">
                <span class="status-dot" :class="connected ? 'ok' : ''" />
                <span>{{ connected ? '已连接' : '等待连接' }}</span>
                <span class="live-sub" v-if="connected">· {{ transport }}</span>
              </div>
              <div class="dev-name">{{ form.device }}</div>
              <div class="dev-sub">M2105K81AC · Android 11 · {{ connected ? '会话 00:42:17' : '未建立会话' }}</div>
            </div>
            <button class="round-btn" type="button" title="切换设备">
              <MiIcon name="chevron-down" :size="16" />
            </button>
          </div>

          <div class="transport-row">
            <div class="mi-seg">
              <button
                v-for="m in modes"
                :key="m.id"
                class="mi-seg-item"
                :class="{ on: form.mode === m.id }"
                type="button"
                @click="form.mode = m.id"
              >{{ m.label }}</button>
            </div>
            <span class="mi-tag" :class="connected ? 'ok' : ''">
              <MiIcon name="shield" :size="11" />
              {{ connected ? '已认证' : '待认证' }}
            </span>
          </div>

          <div class="metrics">
            <div v-for="m in METRICS" :key="m.label" class="metric">
              <div class="m-label">{{ m.label }}</div>
              <div class="m-value" :class="{ dim: !connected }">{{ connected ? m.value : '—' }}</div>
              <div class="m-sub">{{ m.sub }}</div>
            </div>
          </div>

          <div class="hero-actions">
            <button class="mi-btn mi-btn-primary" type="button" @click="toggle">
              <MiIcon name="bolt" :size="16" />
              {{ connected ? '重新连接' : '启动连接' }}
            </button>
            <span class="hero-hint">断线按 1→2→4→8→15→30 s 退避重连</span>
          </div>
        </section>

        <!-- 目标设备 -->
        <section class="mi-card">
          <div class="card-head">
            <div class="title">目标设备</div>
            <span class="mi-tag accent"><MiIcon name="bt" :size="11" />已配对</span>
          </div>
          <div class="form">
            <label class="field">
              <span>设备名称</span>
              <input v-model="form.device" class="mi-input" />
            </label>
            <label class="field">
              <span>蓝牙地址 <em>可选</em></span>
              <input v-model="form.address" class="mi-input" placeholder="留空 = 按名称发现" />
            </label>
            <label class="field">
              <span>连接方式</span>
              <select v-model="form.mode" class="mi-select">
                <option value="auto">自动（优先局域网）</option>
                <option value="bt">仅蓝牙</option>
                <option value="lan">仅局域网</option>
              </select>
            </label>
            <div class="field">
              <span>断线重连</span>
              <div class="stepper">
                <button type="button" @click="form.retries = Math.max(0, form.retries - 1)">−</button>
                <b>{{ form.retries }}</b>
                <button type="button" @click="form.retries = Math.min(20, form.retries + 1)">＋</button>
                <em>次</em>
              </div>
            </div>
          </div>
          <div class="form-foot">
            <span class="t-cap">参数保存于 %LOCALAPPDATA%\SimpleTouch\Agent</span>
            <button class="mi-btn mi-btn-outline mi-btn-sm" type="button">保存参数</button>
          </div>
        </section>

        <!-- 最近活动 -->
        <section class="mi-card">
          <div class="card-head">
            <div class="title">最近活动</div>
            <button class="mi-btn mi-btn-tint mi-btn-sm" type="button">查看全部</button>
          </div>
          <div class="mini-log t-mono">
            <div v-for="row in ACTIVITY" :key="row[0]" class="line">
              <span class="lg-time">{{ row[0] }}</span>
              <span class="lg-level" :class="row[1].toLowerCase()">{{ row[1] }}</span>
              <span class="lg-msg">{{ row[2] }}</span>
            </div>
          </div>
        </section>
      </div>

      <div class="stack">
        <!-- 局域网 -->
        <section class="mi-card">
          <div class="card-head">
            <div class="title">局域网直连</div>
            <span class="mi-tag ok"><span class="status-dot ok" style="width: 6px; height: 6px" />运行中</span>
          </div>
          <div class="lan-hero">
            <div class="lan-ic"><MiIcon name="router" :size="24" /></div>
            <div>
              <div class="lan-name">PC · TCP Server</div>
              <div class="lan-addr t-mono">192.168.98.12:47821</div>
            </div>
          </div>
          <div class="lan-grid">
            <div><span>配对码</span><b class="t-mono">AB12 CD34</b></div>
            <div><span>发现端口</span><b class="t-mono">UDP 47820</b></div>
            <div><span>已配对</span><b>2 台设备</b></div>
          </div>
          <div class="lan-actions">
            <button class="mi-btn mi-btn-outline mi-btn-sm" type="button"><MiIcon name="copy" :size="14" />复制配对码</button>
            <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button">管理设备</button>
          </div>
        </section>

        <!-- 能力概览 -->
        <section class="mi-card">
          <div class="card-head"><div class="title">能力概览</div></div>
          <div class="cap-row">
            <span class="cap-ic" style="color: var(--accent)"><MiIcon name="bt" :size="17" /></span>
            <span>蓝牙 RFCOMM</span><span class="mi-tag ok">可用</span>
          </div>
          <div class="cap-row">
            <span class="cap-ic" style="color: var(--purple)"><MiIcon name="wifi" :size="17" /></span>
            <span>局域网 TCP</span><span class="mi-tag ok">运行中</span>
          </div>
          <div class="cap-row">
            <span class="cap-ic" style="color: var(--warn)"><MiIcon name="gamepad" :size="17" /></span>
            <span>ViGEm 虚拟手柄</span><span class="mi-tag ok">可用</span>
          </div>
          <div class="cap-row">
            <span class="cap-ic" style="color: var(--pink)"><MiIcon name="audio" :size="17" /></span>
            <span>AAC 音频 / 麦克风</span><span class="mi-tag ok">可用</span>
          </div>
        </section>

        <!-- 首次配对提示 -->
        <section class="tip-card">
          <div class="tip-ic"><MiIcon name="info" :size="18" /></div>
          <div>
            <div class="tip-title">首次配对要点</div>
            <div class="tip-text">自定义 RFCOMM 服务需在手机端监听时配对；由手机发起配对，SDP 记录才会进入 Windows 缓存。</div>
          </div>
        </section>
      </div>
    </div>
  </div>
</template>

<style scoped>
.hero { position: relative; overflow: hidden; padding: 20px; }
.hero-glow {
  position: absolute;
  right: -60px;
  top: -90px;
  width: 260px;
  height: 260px;
  border-radius: 50%;
  background: radial-gradient(circle, rgba(52, 130, 255, 0.16), transparent 66%);
  pointer-events: none;
}
.hero.off .hero-glow { opacity: 0.3; }

.hero-top { display: flex; align-items: center; gap: 15px; position: relative; }
.dev-ic {
  width: 48px;
  height: 48px;
  color: var(--accent);
  display: flex;
  align-items: center;
  justify-content: center;
  flex: none;
}
.hero.off .dev-ic { background: var(--card-2); color: var(--text-3); }
.hero-main { flex: 1; min-width: 0; }
.live { display: flex; align-items: center; gap: 7px; font-size: 12px; font-weight: 600; color: var(--ok); margin-bottom: 5px; }
.live-sub { color: var(--text-3); font-weight: 500; }
.hero.off .live { color: var(--text-2); }
.dev-name { font-size: 22px; font-weight: 700; letter-spacing: -0.3px; }
.dev-sub { font-size: 12px; color: var(--text-2); margin-top: 4px; }
.round-btn {
  width: 30px;
  height: 30px;
  border: none;
  border-radius: 50%;
  background: var(--card-2);
  color: var(--text-2);
  display: flex;
  align-items: center;
  justify-content: center;
}
.round-btn:hover { background: var(--accent-tint); color: var(--accent); }

.transport-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  margin: 18px 0;
  position: relative;
}
.transport-row .mi-seg { flex: 1; max-width: 280px; }

.metrics {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 10px;
  padding: 14px;
  border-radius: 14px;
  background: var(--card-2);
  position: relative;
}
.metric + .metric { border-left: 1px solid var(--divider); padding-left: 14px; }
.m-label { font-size: 11px; color: var(--text-3); margin-bottom: 5px; }
.m-value { font-size: 18px; font-weight: 700; letter-spacing: -0.2px; }
.m-value.dim { color: var(--text-3); }
.m-sub { font-size: 10.5px; color: var(--text-2); margin-top: 3px; }

.hero-actions { display: flex; align-items: center; gap: 12px; margin-top: 16px; }
.hero-hint { font-size: 11px; color: var(--text-3); }

.form {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 14px 16px;
  padding: 4px 18px 16px;
}
.field { display: flex; flex-direction: column; gap: 6px; font-size: 12px; color: var(--text-2); }
.field em { font-style: normal; color: var(--text-3); }
.form-foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  border-top: 1px solid var(--divider);
  padding: 12px 18px;
}
.stepper { display: flex; align-items: center; gap: 8px; height: 38px; }
.stepper button {
  width: 28px;
  height: 28px;
  border: none;
  border-radius: 9px;
  background: var(--card-2);
  color: var(--text-2);
  font-size: 15px;
}
.stepper b { min-width: 22px; text-align: center; font-size: 14px; color: var(--text-1); }
.stepper em { font-style: normal; font-size: 11px; color: var(--text-3); }

.mini-log { padding: 0 18px 16px; display: flex; flex-direction: column; gap: 7px; }
.line { display: flex; gap: 9px; font-size: 11px; align-items: baseline; }
.lg-time { color: var(--text-3); flex: none; }
.lg-level { font-size: 9px; font-weight: 700; letter-spacing: 0.4px; color: var(--accent); min-width: 30px; }
.lg-level.warn { color: var(--warn); }
.lg-level.error { color: var(--danger); }
.lg-msg { color: var(--text-2); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }

.lan-hero { display: flex; align-items: center; gap: 12px; padding: 4px 18px 14px; }
.lan-ic {
  width: 36px;
  height: 36px;
  color: var(--accent);
  display: flex;
  align-items: center;
  justify-content: center;
}
.lan-name { font-size: 13px; font-weight: 600; }
.lan-addr { font-size: 12px; color: var(--text-2); margin-top: 3px; }
.lan-grid {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 8px;
  margin: 0 18px 14px;
  padding: 12px;
  border-radius: 12px;
  background: var(--card-2);
}
.lan-grid div { display: flex; flex-direction: column; gap: 4px; }
.lan-grid span { font-size: 10.5px; color: var(--text-3); }
.lan-grid b { font-size: 12px; font-weight: 600; white-space: nowrap; }
.lan-actions { display: flex; gap: 8px; padding: 0 18px 16px; }

.cap-row {
  display: flex;
  align-items: center;
  gap: 10px;
  padding: 9px 18px;
  font-size: 12.5px;
}
.cap-row + .cap-row { border-top: 1px solid var(--divider); }
.cap-ic { display: flex; width: 22px; }
.cap-row > span:nth-child(2) { flex: 1; }

.tip-card {
  display: flex;
  gap: 11px;
  padding: 15px;
  border-radius: var(--r-card);
  background: var(--accent-tint);
  color: var(--text-1);
}
.tip-ic { color: var(--accent); flex: none; margin-top: 1px; }
.tip-title { font-size: 12.5px; font-weight: 600; margin-bottom: 4px; }
.tip-text { font-size: 11.5px; color: var(--text-2); line-height: 1.6; }
</style>