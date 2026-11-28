<script setup>
import { reactive } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import MiSwitch from '../components/MiSwitch.vue'
import MiSlider from '../components/MiSlider.vue'
import PageHeader from '../components/PageHeader.vue'

const s = reactive({
  sensitivity: 120,
  audioMode: 'mirror',
  bitrate: '128',
  virtualDevice: 'auto',
  micAuto: true,
  micRender: 'CABLE Input',
  micCapture: 'CABLE Output',
  lanMode: 'auto',
  lanServer: true,
  lanDiscovery: true,
  lanPort: '47821',
  pairCode: 'AB12CD34',
})

const ICON = {
  sensitivity: '#3482ff',
  audio: '#ff5c8a',
  bitrate: '#8e8e93',
  virtual: '#a66bff',
  mic: '#35c759',
  lan: '#3482ff',
  security: '#ff9f0a',
  config: '#ff9500',
  info: '#8e8e93',
}

const PAIRED = [
  { name: 'Xiaomi Pad 5 Pro', meta: '上次连接 14:31 · 令牌有效' },
  { name: 'Xiaomi 14', meta: '上次连接 昨天 21:08 · 令牌有效' },
]
</script>

<template>
  <div class="page-body">
    <PageHeader
      title="设置"
      subtitle="所有参数即时生效并写入 %LOCALAPPDATA%\SimpleTouch\Agent；改动不会中断当前会话。"
    >
      <template #actions>
        <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button">
          <MiIcon name="external" :size="15" />打开配置目录
        </button>
      </template>
    </PageHeader>

    <div class="settings-grid">
      <div>
        <!-- 输入与指针 -->
        <section class="mi-group">
          <div class="mi-group-title">输入与指针</div>
          <div class="mi-card">
            <div class="mi-row col">
              <div class="row-line">
                <div class="mi-row-icon" :style="{ color: ICON.sensitivity }"><MiIcon name="gauge" :size="24" /></div>
                <div class="mi-row-main">
                  <div class="mi-row-title">指针灵敏度</div>
                  <div class="mi-row-sub">Windows 指针加速开启时建议调低</div>
                </div>
                <span class="val t-mono">{{ (s.sensitivity / 100).toFixed(1) }}×</span>
              </div>
              <MiSlider v-model="s.sensitivity" :min="10" :max="300" :step="10" />
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.info }"><MiIcon name="info" :size="24" /></div>
              <div class="mi-row-main">
                <div class="mi-row-title">手机端手势参数</div>
                <div class="mi-row-sub">自然滚动 / 滚动阈值 / 音效震动在手机「设置」页调整</div>
              </div>
              <span class="mi-tag">手机端</span>
            </div>
          </div>
        </section>

        <!-- 音频 -->
        <section class="mi-group">
          <div class="mi-group-title">
            音频输出
            <span class="mi-tag ok">AAC 可用</span>
          </div>
          <div class="mi-card">
            <div class="mi-row col">
              <div class="row-line">
                <div class="mi-row-icon" :style="{ color: ICON.audio }"><MiIcon name="audio" :size="24" /></div>
                <div class="mi-row-main">
                  <div class="mi-row-title">输出模式</div>
                  <div class="mi-row-sub">镜像：PC 与手机同时出声 · 驱动：手机成为 PC 声卡</div>
                </div>
              </div>
              <div class="mi-seg">
                <button class="mi-seg-item" :class="{ on: s.audioMode === 'mirror' }" type="button" @click="s.audioMode = 'mirror'">镜像</button>
                <button class="mi-seg-item" :class="{ on: s.audioMode === 'driver' }" type="button" @click="s.audioMode = 'driver'">驱动</button>
              </div>
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.bitrate }"><MiIcon name="activity" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">音频码率</div></div>
              <select v-model="s.bitrate" class="mi-select inline">
                <option value="96">96 kbps</option>
                <option value="128">128 kbps</option>
                <option value="192">192 kbps</option>
                <option value="256">256 kbps</option>
              </select>
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.virtual }"><MiIcon name="server" :size="24" /></div>
              <div class="mi-row-main">
                <div class="mi-row-title">虚拟声卡</div>
                <div class="mi-row-sub">驱动模式接管系统默认输出</div>
              </div>
              <select v-model="s.virtualDevice" class="mi-select inline wide">
                <option value="auto">自动选择（第一个虚拟声卡）</option>
                <option value="cable">[虚拟] CABLE Input</option>
                <option value="vac">[虚拟] VoiceMeeter Input</option>
              </select>
            </div>
            <div class="hint-row">
              <MiIcon name="info" :size="13" />
              文件/剪贴板图片传输期间自动暂停，结束后恢复 CFG。
            </div>
          </div>
        </section>

        <!-- 麦克风 -->
        <section class="mi-group">
          <div class="mi-group-title">
            麦克风输入
            <span class="mi-tag warn">需 VB-CABLE</span>
          </div>
          <div class="mi-card">
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.mic }"><MiIcon name="mic" :size="24" /></div>
              <div class="mi-row-main">
                <div class="mi-row-title">自动接管默认录音设备</div>
                <div class="mi-row-sub">会议软件直接收到手机麦克风</div>
              </div>
              <MiSwitch v-model="s.micAuto" />
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.virtual }"><MiIcon name="download" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">渲染端点</div><div class="mi-row-sub">手机上行写入 CABLE Input</div></div>
              <span class="val t-mono">{{ s.micRender }}</span>
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.virtual }"><MiIcon name="mic" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">配对录音端点</div><div class="mi-row-sub">会议软件选择 CABLE Output</div></div>
              <span class="val t-mono">{{ s.micCapture }}</span>
            </div>
          </div>
        </section>
      </div>

      <div>
        <!-- 局域网 -->
        <section class="mi-group">
          <div class="mi-group-title">
            局域网直连
            <span class="mi-tag ok">Server 运行中</span>
          </div>
          <div class="mi-card">
            <div class="mi-row col">
              <div class="row-line">
                <div class="mi-row-icon" :style="{ color: ICON.lan }"><MiIcon name="router" :size="24" /></div>
                <div class="mi-row-main">
                  <div class="mi-row-title">连接方式</div>
                  <div class="mi-row-sub">自动模式下优先局域网，断开后回退蓝牙</div>
                </div>
              </div>
              <div class="mi-seg">
                <button class="mi-seg-item" :class="{ on: s.lanMode === 'auto' }" type="button" @click="s.lanMode = 'auto'">自动</button>
                <button class="mi-seg-item" :class="{ on: s.lanMode === 'bt' }" type="button" @click="s.lanMode = 'bt'">仅蓝牙</button>
                <button class="mi-seg-item" :class="{ on: s.lanMode === 'lan' }" type="button" @click="s.lanMode = 'lan'">仅局域网</button>
              </div>
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.lan }"><MiIcon name="server" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">启用局域网服务</div><div class="mi-row-sub">TCP 47821 · 串行认证</div></div>
              <MiSwitch v-model="s.lanServer" />
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.lan }"><MiIcon name="wifi" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">允许被附近设备发现</div><div class="mi-row-sub">UDP 47820 · 60 s 周期扫描</div></div>
              <MiSwitch v-model="s.lanDiscovery" />
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.security }"><MiIcon name="shield" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">配对码</div><div class="mi-row-sub">6–32 位 ASCII · 首次配对使用</div></div>
              <div class="code-box">
                <span class="t-mono">{{ s.pairCode }}</span>
                <button class="mini-ic" type="button" title="随机生成"><MiIcon name="refresh" :size="13" /></button>
              </div>
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.lan }"><MiIcon name="router" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">TCP 端口</div></div>
              <input v-model="s.lanPort" class="mi-input inline tiny t-mono" />
            </div>
          </div>
          <div class="mi-card paired">
            <div class="paired-head">
              <span>已配对设备</span><span class="t-cap">最多 8 个</span>
            </div>
            <div v-for="d in PAIRED" :key="d.name" class="paired-row">
              <div class="p-ic"><MiIcon name="tablet" :size="18" /></div>
              <div class="p-main"><div class="p-name">{{ d.name }}</div><div class="p-meta">{{ d.meta }}</div></div>
              <button class="mi-btn mi-btn-ghost-danger mi-btn-sm" type="button">移除</button>
            </div>
          </div>
        </section>

        <!-- 配置文件 -->
        <section class="mi-group">
          <div class="mi-group-title">配置文件</div>
          <div class="mi-card">
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.config }"><MiIcon name="folder-open" :size="24" /></div>
              <div class="mi-row-main">
                <div class="mi-row-title">配置目录</div>
                <div class="mi-row-sub t-mono">C:\Users\Administrator\AppData\Local\SimpleTouch\Agent</div>
              </div>
              <button class="mi-btn mi-btn-tint mi-btn-sm" type="button">打开</button>
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.config }"><MiIcon name="tune" :size="24" /></div>
              <div class="mi-row-main">
                <div class="mi-row-title">热键预设</div>
                <div class="mi-row-sub">hotkeys.json · 支持热重载</div>
              </div>
              <span class="val">11 个</span>
            </div>
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.info }"><MiIcon name="gamepad" :size="24" /></div>
              <div class="mi-row-main">
                <div class="mi-row-title">ViGEm 虚拟手柄</div>
                <div class="mi-row-sub">ViGEmBus 1.22 · 16 键 + 左摇杆轴</div>
              </div>
              <span class="mi-tag ok">可用</span>
            </div>
          </div>
        </section>

        <!-- 关于 -->
        <section class="mi-group">
          <div class="mi-group-title">关于</div>
          <div class="mi-card">
            <div class="mi-row">
              <div class="mi-row-icon" :style="{ color: ICON.info }"><MiIcon name="info" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">版本</div><div class="mi-row-sub">Windows 10 19044+ · Qt 6.8.3</div></div>
              <span class="val">0.39.0</span>
            </div>
          </div>
        </section>
      </div>
    </div>
  </div>
</template>

<style scoped>
.settings-grid {
  display: grid;
  grid-template-columns: minmax(0, 1fr) minmax(0, 1fr);
  gap: 26px;
  align-items: start;
}
.mi-row.col { flex-direction: column; align-items: stretch; gap: 10px; padding-bottom: 17px; }
.row-line { display: flex; align-items: center; gap: 14px; }
.val { font-size: 12px; color: var(--text-2); font-weight: 600; flex: none; }

.mi-select.inline { width: auto; min-width: 104px; padding: 7px 30px 7px 10px; font-size: 12px; }
.mi-select.inline.wide { width: 188px; }
.mi-input.inline.tiny { width: 92px; padding: 7px 10px; text-align: right; }

.hint-row {
  display: flex;
  align-items: center;
  gap: 7px;
  padding: 10px 18px 14px;
  font-size: 11px;
  color: var(--text-3);
}

.code-box {
  display: flex;
  align-items: center;
  gap: 8px;
  background: var(--card-2);
  border-radius: 10px;
  padding: 4px 6px 4px 10px;
  color: var(--text-1);
  font-size: 12.5px;
  letter-spacing: 0.8px;
}
.mini-ic {
  width: 24px;
  height: 24px;
  border: none;
  border-radius: 7px;
  background: transparent;
  color: var(--text-2);
  display: flex;
  align-items: center;
  justify-content: center;
}
.mini-ic:hover { background: var(--accent-tint); color: var(--accent); }

.paired { margin-top: -14px; border-top-left-radius: 0; border-top-right-radius: 0; }
.paired-head {
  display: flex;
  justify-content: space-between;
  padding: 12px 18px 8px;
  font-size: 12px;
  font-weight: 600;
  color: var(--text-2);
}
.paired-row {
  display: flex;
  align-items: center;
  gap: 11px;
  padding: 9px 18px;
  border-top: 1px solid var(--divider);
}
.p-ic {
  width: 34px;
  height: 34px;
  border-radius: 10px;
  color: var(--accent);
  display: flex;
  align-items: center;
  justify-content: center;
}
.p-main { flex: 1; min-width: 0; }
.p-name { font-size: 12.5px; font-weight: 600; }
.p-meta { font-size: 10.5px; color: var(--text-3); margin-top: 2px; }

@media (max-width: 1180px) {
  .settings-grid { grid-template-columns: 1fr; }
}
</style>