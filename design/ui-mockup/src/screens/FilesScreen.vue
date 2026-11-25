<script setup>
import MiIcon from '../components/MiIcon.vue'
import AppTopBar from '../components/AppTopBar.vue'

const HISTORY = [
  { name: '设计稿_v2.fig', size: '5.1 MB', time: '13:58', dir: 'up', state: 'ok' },
  { name: '会议纪要_1124.md', size: '18 KB', time: '13:21', dir: 'down', state: 'ok' },
  { name: 'IMG_2031.png', size: '3.6 MB', time: '12:47', dir: 'up', state: 'fail' },
]
</script>

<template>
  <div class="files">
    <AppTopBar title="文件互传" state="connected" />
    <div class="mi-page body">
      <!-- 发送卡 -->
      <div class="mi-card send-card">
        <button class="mi-btn mi-btn-primary mi-btn-lg">
          <MiIcon name="send" :size="19" />
          选择文件并发送
        </button>
        <div class="t-cap send-sub">蓝牙直传 · 双端自动接收 · SHA-256 校验</div>
      </div>

      <!-- 进行中 -->
      <div class="mi-card prog-card">
        <div class="prog-head">
          <span class="prog-name"><MiIcon name="doc" :size="16" /> demo_video.mp4</span>
          <span class="t-sub t-mono">2.3 / 5.1 MB · 95 KB/s</span>
        </div>
        <div class="prog-track"><i style="width: 45%" /></div>
        <div class="prog-foot">
          <span class="t-cap">45% · 预计 31 秒</span>
          <button class="mi-btn mi-btn-ghost-danger mi-btn-sm">取消</button>
        </div>
      </div>

      <!-- 历史 -->
      <div class="mi-group">
        <div class="mi-group-title">互传历史（50 条）</div>
        <div class="mi-card">
          <div v-for="h in HISTORY" :key="h.name" class="mi-row">
            <div class="mi-row-icon" :style="h.dir === 'up'
              ? 'color: var(--accent)'
              : 'color: var(--ok)'">
              <MiIcon :name="h.dir === 'up' ? 'send' : 'download'" :size="24" />
            </div>
            <div class="mi-row-main">
              <div class="mi-row-title name">{{ h.name }}</div>
              <div class="mi-row-sub">{{ h.size }} · {{ h.time }}</div>
            </div>
            <span v-if="h.state === 'ok'" class="state ok">已完成</span>
            <span v-else class="state fail">已中断</span>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
.files { flex: 1; display: flex; flex-direction: column; background: var(--bg); }
.body { flex: 1; overflow-y: auto; padding-top: 16px; }

.send-card { padding: 16px; margin-bottom: 14px; }
.send-sub { text-align: center; margin-top: 10px; }

.prog-card { padding: 16px; margin-bottom: 18px; }
.prog-head { display: flex; justify-content: space-between; align-items: center; margin-bottom: 10px; }
.prog-name { display: inline-flex; align-items: center; gap: 7px; font-size: 14px; font-weight: 600; }
.prog-track { height: 5px; border-radius: 999px; background: var(--track); overflow: hidden; }
.prog-track i { display: block; height: 100%; border-radius: inherit; background: var(--accent); transition: width 0.3s; }
.prog-foot { display: flex; justify-content: space-between; align-items: center; margin-top: 10px; }

.name { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.state { font-size: 12px; font-weight: 600; flex: none; }
.state.ok { color: var(--ok); }
.state.fail { color: var(--danger); }
</style>
