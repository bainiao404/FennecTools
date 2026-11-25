<script setup>
import MiIcon from '../components/MiIcon.vue'
import AppTopBar from '../components/AppTopBar.vue'
import TouchpadFace from '../components/canvas/TouchpadFace.vue'
import CanvasButton from '../components/canvas/CanvasButton.vue'
import CanvasKnob from '../components/canvas/CanvasKnob.vue'
import CanvasWheel from '../components/canvas/CanvasWheel.vue'
import CanvasTaskbar from '../components/canvas/CanvasTaskbar.vue'
import PageIndicator from '../components/canvas/PageIndicator.vue'

/* 工作台·运行态（横屏方案）：MIUI 顶栏 + 深色沉浸画布
   组件布局演示默认方案语义：触摸板左 / 组件右 / 任务栏 dock / 页点 */
</script>

<template>
  <div class="ws">
    <AppTopBar title="工作台" state="connected" transparent>
      <button class="mi-chip scheme-chip">
        默认 · 横屏
        <MiIcon name="chevron-down" :size="14" />
      </button>
      <button class="mi-btn mi-btn-sm edit-btn">
        <MiIcon name="edit" :size="15" />
        编辑布局
      </button>
    </AppTopBar>

    <div class="canvas">
      <!-- 触摸板 -->
      <div class="pad-zone">
        <TouchpadFace />
      </div>

      <!-- 组件列 -->
      <div class="widget-col">
        <div class="btn-row">
          <CanvasButton label="音量+" icon="vol-up" />
          <CanvasButton label="音量−" icon="vol-down" />
        </div>
        <div class="knob-row">
          <CanvasKnob :size="112" />
          <CanvasWheel :width="42" :height="112" />
        </div>
        <CanvasButton label="文本输入" icon="text" wide />
        <CanvasButton label="WASD" icon="gamepad" wide />
      </div>

      <!-- 任务栏 dock -->
      <div class="dock-pos">
        <CanvasTaskbar />
      </div>

      <!-- 页点 -->
      <div class="page-pos">
        <PageIndicator :pages="3" :current="2" />
      </div>
    </div>
  </div>
</template>

<style scoped>
.ws {
  flex: 1;
  display: flex;
  flex-direction: column;
  background: var(--canvas-bg);
  color: var(--canvas-text);
}
/* 顶栏在深色画布上翻白 */
.ws :deep(.topbar) { color: var(--canvas-text); }
.ws :deep(.badge) { background: var(--ok-tint); }
.scheme-chip { background: rgba(255, 255, 255, 0.1); color: var(--canvas-text); }
.edit-btn {
  background: var(--accent);
  color: #fff;
}

.canvas {
  position: relative;
  flex: 1;
  display: flex;
  gap: 14px;
  padding: 10px 16px 12px;
  overflow: hidden;
}

.pad-zone { flex: 1.55; min-width: 0; margin-bottom: 40px; }

.widget-col {
  width: 200px;
  flex: none;
  display: flex;
  flex-direction: column;
  gap: 12px;
  margin-bottom: 40px;
}
.btn-row { display: flex; gap: 10px; }
.btn-row > * { flex: 1; }
.btn-row :deep(.cbtn) { width: 100%; padding: 0 10px; font-size: 12px; }
.knob-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  padding: 0 2px;
}

.dock-pos {
  position: absolute;
  left: 50%;
  bottom: 8px;
  transform: translateX(-50%);
}
.page-pos {
  position: absolute;
  right: 18px;
  bottom: 14px;
}
</style>
