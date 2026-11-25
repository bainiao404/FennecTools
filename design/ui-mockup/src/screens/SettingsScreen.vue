<script setup>
import { reactive } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import AppTopBar from '../components/AppTopBar.vue'
import MiSwitch from '../components/MiSwitch.vue'
import MiSlider from '../components/MiSlider.vue'

/* 设置页：MIUI 分组卡片 + 彩色语义图标（无背景容器）
   条目对齐现网 SettingsScreen 的 8 个配置项 */

const s = reactive({
  sensitivity: 14,
  naturalScroll: false,
  scrollThreshold: 32,
  sound: true,
  soundVolume: 60,
  vibration: false,
  vibrationIntensity: 70,
  clipboardSync: true,
})

const ICON = {
  sensitivity: '#3482ff',
  naturalScroll: '#a66bff',
  scroll: '#00c2b2',
  sound: '#ff9500',
  volume: 'var(--text-3)',
  vibration: '#ff5c8a',
  intensity: 'var(--text-3)',
  clipboard: '#35c759',
  about: '#8e8e93',
}
</script>

<template>
  <div class="settings">
    <AppTopBar title="设置" state="connected" />
    <div class="mi-page body">
      <!-- 触摸板 -->
      <section class="mi-group">
        <div class="mi-group-title">触摸板</div>
        <div class="mi-card">
          <div class="mi-row col">
            <div class="row-line">
              <div class="mi-row-icon" :style="{ color: ICON.sensitivity }"><MiIcon name="gauge" :size="24" /></div>
              <div class="mi-row-main">
                <div class="mi-row-title">指针灵敏度</div>
              </div>
              <span class="val t-mono">{{ (s.sensitivity / 10).toFixed(1) }}×</span>
            </div>
            <MiSlider v-model="s.sensitivity" :min="5" :max="30" :step="1" />
            <div class="mi-row-sub">Windows 指针加速开启时建议调低</div>
          </div>
          <div class="mi-row">
            <div class="mi-row-icon" :style="{ color: ICON.naturalScroll }"><MiIcon name="rotate" :size="24" /></div>
            <div class="mi-row-main">
              <div class="mi-row-title">自然滚动</div>
              <div class="mi-row-sub">内容随手指方向移动</div>
            </div>
            <MiSwitch v-model="s.naturalScroll" />
          </div>
          <div class="mi-row col">
            <div class="row-line">
              <div class="mi-row-icon" :style="{ color: ICON.scroll }"><MiIcon name="scroll" :size="24" /></div>
              <div class="mi-row-main">
                <div class="mi-row-title">滚动阈值</div>
              </div>
              <span class="val t-mono">{{ s.scrollThreshold }} px</span>
            </div>
            <MiSlider v-model="s.scrollThreshold" :min="8" :max="64" :step="4" />
          </div>
        </div>
      </section>

      <!-- 触发反馈 -->
      <section class="mi-group">
        <div class="mi-group-title">触发反馈</div>
        <div class="mi-card">
          <div class="mi-row">
            <div class="mi-row-icon" :style="{ color: ICON.sound }"><MiIcon name="note" :size="24" /></div>
            <div class="mi-row-main">
              <div class="mi-row-title">触发音效</div>
            </div>
            <MiSwitch v-model="s.sound" />
          </div>
          <div v-if="s.sound" class="mi-row col">
            <div class="row-line">
              <div class="mi-row-icon" :style="{ color: ICON.volume }"><MiIcon name="vol-up" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">音效音量</div></div>
              <span class="val t-mono">{{ s.soundVolume }}%</span>
            </div>
            <MiSlider v-model="s.soundVolume" :min="0" :max="100" :step="5" />
          </div>
          <div class="mi-row">
            <div class="mi-row-icon" :style="{ color: ICON.vibration }"><MiIcon name="vibration" :size="24" /></div>
            <div class="mi-row-main">
              <div class="mi-row-title">触发震动</div>
            </div>
            <MiSwitch v-model="s.vibration" />
          </div>
          <div v-if="s.vibration" class="mi-row col">
            <div class="row-line">
              <div class="mi-row-icon" :style="{ color: ICON.intensity }"><MiIcon name="tune" :size="24" /></div>
              <div class="mi-row-main"><div class="mi-row-title">震动强度</div></div>
              <span class="val t-mono">{{ s.vibrationIntensity }}%</span>
            </div>
            <MiSlider v-model="s.vibrationIntensity" :min="5" :max="100" :step="5" />
          </div>
        </div>
      </section>

      <!-- 剪贴板 -->
      <section class="mi-group">
        <div class="mi-group-title">剪贴板</div>
        <div class="mi-card">
          <div class="mi-row">
            <div class="mi-row-icon" :style="{ color: ICON.clipboard }"><MiIcon name="clipboard" :size="24" /></div>
            <div class="mi-row-main">
              <div class="mi-row-title">PC 剪贴板同步</div>
              <div class="mi-row-sub">连接时自动接收 PC 复制的文本与图片</div>
            </div>
            <MiSwitch v-model="s.clipboardSync" />
          </div>
        </div>
      </section>

      <!-- 关于 -->
      <section class="mi-group">
        <div class="mi-group-title">关于</div>
        <div class="mi-card">
          <div class="mi-row">
            <div class="mi-row-icon" :style="{ color: ICON.about }"><MiIcon name="info" :size="24" /></div>
            <div class="mi-row-main"><div class="mi-row-title">版本</div></div>
            <span class="val">0.31.0</span>
          </div>
        </div>
      </section>
    </div>
  </div>
</template>

<style scoped>
.settings { flex: 1; display: flex; flex-direction: column; background: var(--bg); }
.body { flex: 1; overflow-y: auto; padding-top: 16px; }

.mi-row.col {
  flex-direction: column;
  align-items: stretch;
  gap: 10px;
  padding-bottom: 16px;
}
.row-line { display: flex; align-items: center; gap: 14px; }
.val { font-size: 13px; color: var(--text-2); font-weight: 600; flex: none; }
</style>