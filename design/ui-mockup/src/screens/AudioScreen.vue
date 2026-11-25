<script setup>
import { computed, ref } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import AppTopBar from '../components/AppTopBar.vue'
import MiSlider from '../components/MiSlider.vue'

/* 音频输出页：模式二选改 MIUI 实心色块分段（镜像=蓝 / 驱动=绿，语义色彩） */

const mode = ref('driver')
const running = ref(true)
const level = ref(28)

const desc = computed(() =>
  mode.value === 'driver'
    ? {
        icon: 'tablet',
        color: 'var(--ok)',
        title: '手机成为 PC 声卡',
        sub: 'PC 默认输出接管到虚拟声卡，全系统声音只走手机（需 VB-CABLE / VAC）',
      }
    : {
        icon: 'audio',
        color: 'var(--accent)',
        title: 'PC 与手机同时出声',
        sub: 'PC 正常播放，同时把声音镜像推送到手机',
      },
)
</script>

<template>
  <div class="audio">
    <AppTopBar title="音频输出" state="connected" />
    <div class="mi-page body">
      <!-- 模式二选：实心色块选中 -->
      <div class="mi-seg mode-seg">
        <button class="mi-seg-item" :class="{ on: mode === 'mirror' }" @click="mode = 'mirror'">
          镜像模式
        </button>
        <button class="mi-seg-item green" :class="{ on: mode === 'driver' }" @click="mode = 'driver'">
          驱动模式
        </button>
      </div>

      <!-- 当前模式说明：彩色图标无底 -->
      <div class="mi-card mode-desc">
        <div class="mi-row">
          <div class="mi-row-icon" :style="{ color: desc.color }">
            <MiIcon :name="desc.icon" :size="26" />
          </div>
          <div class="mi-row-main">
            <div class="mi-row-title">{{ desc.title }}</div>
            <div class="mi-row-sub">{{ desc.sub }}</div>
          </div>
        </div>
      </div>

      <!-- 输出控制 -->
      <button v-if="!running" class="mi-btn mi-btn-primary mi-btn-lg start">
        <MiIcon name="play" :size="19" />
        开始输出
      </button>
      <button v-else class="mi-btn mi-btn-lg stop">
        <MiIcon name="pause" :size="19" />
        停止输出
      </button>

      <!-- 实时状态 -->
      <div v-if="running" class="mi-card stat">
        <div class="stat-row">
          <span class="stat-k">采样格式</span>
          <span class="stat-v">AAC-LC · 48 kHz · 128 kbps</span>
        </div>
        <div class="stat-row">
          <span class="stat-k">帧率</span>
          <span class="stat-v">46 帧/s</span>
        </div>
        <div class="stat-row col">
          <span class="stat-k">缓冲液位 <b class="t-mono">≈57 ms</b></span>
          <MiSlider v-model="level" :min="0" :max="120" />
        </div>
        <div class="live">
          <i class="live-dot" />实时 · 零欠载
        </div>
      </div>

      <!-- 说明 -->
      <div class="mi-card note">
        <div class="mi-row">
          <div class="mi-row-icon" style="color: var(--text-3)">
            <MiIcon name="info" :size="24" />
          </div>
          <div class="mi-row-main">
            <div class="mi-row-sub">文件互传期间音频自动挂起，结束后自动恢复（协议级互斥）。</div>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
.audio { flex: 1; display: flex; flex-direction: column; background: var(--bg); }
.body { flex: 1; overflow-y: auto; padding-top: 16px; }

.mode-seg { margin-bottom: 12px; }
.mode-desc { padding: 2px 0; margin-bottom: 16px; }

.start { margin-bottom: 16px; }
/* 停止 = 实心危险色块 */
.stop { background: var(--danger); color: #fff; margin-bottom: 16px; }

.stat { padding: 16px; margin-bottom: 14px; }
.stat-row { display: flex; justify-content: space-between; align-items: center; padding: 7px 0; }
.stat-row.col { flex-direction: column; align-items: stretch; gap: 10px; padding-top: 12px; }
.stat-k { font-size: 13px; color: var(--text-2); }
.stat-k b { color: var(--accent); font-size: 13px; }
.stat-v { font-size: 13.5px; font-weight: 600; }

.live {
  display: inline-flex;
  align-items: center;
  gap: 7px;
  margin-top: 10px;
  font-size: 12px;
  font-weight: 600;
  color: var(--ok);
}
.live-dot { width: 7px; height: 7px; border-radius: 50%; background: var(--ok); animation: pulse 1.4s infinite; }
@keyframes pulse { 50% { opacity: 0.3; } }

.note { padding: 2px 0; }
</style>