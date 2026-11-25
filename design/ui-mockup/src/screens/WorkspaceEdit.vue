<script setup>
import { ref } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import AppTopBar from '../components/AppTopBar.vue'
import TouchpadFace from '../components/canvas/TouchpadFace.vue'
import CanvasButton from '../components/canvas/CanvasButton.vue'
import CanvasKnob from '../components/canvas/CanvasKnob.vue'
import CanvasWheel from '../components/canvas/CanvasWheel.vue'
import PageIndicator from '../components/canvas/PageIndicator.vue'
import EditToolbar from '../components/canvas/EditToolbar.vue'

/* 工作台·编辑态（横屏方案）：网格 + 选中手柄 + 浮动工具栏 + 右侧属性面板
   属性面板为 MIUI 化居中 Dialog（对齐现网 WidgetPropertySheet 单弹层 pane 切换） */

const shape = ref('capsule')
</script>

<template>
  <div class="ws">
    <AppTopBar title="工作台" state="connected" transparent>
      <span class="editing-hint">正在编辑「默认」</span>
    </AppTopBar>

    <div class="canvas">
      <!-- 编辑网格底纹（置于最底层） -->
      <i class="grid-overlay" />

      <!-- 组件列（编辑态靠左，避让右侧属性面板） -->
      <div class="widget-col">
        <CanvasButton label="音量+" icon="vol-up" />
        <CanvasButton label="音量−" icon="vol-down" selected />
        <div class="knob-row">
          <CanvasKnob :size="104" />
          <CanvasWheel :width="40" :height="104" />
        </div>
        <CanvasButton label="文本输入" icon="text" wide />
      </div>

      <div class="pad-zone">
        <TouchpadFace />
      </div>

      <!-- 属性面板（居中 Dialog 的 MIUI 化） -->
      <div class="prop-sheet">
        <div class="ps-head">
          <span class="ps-title">属性 · 音量−</span>
          <button class="ps-close"><MiIcon name="close" :size="16" /></button>
        </div>
        <div class="ps-body">
          <div class="ps-row">
            <span class="ps-k">绑定</span>
            <span class="mi-chip on">媒体音量− <MiIcon name="chevron-down" :size="13" /></span>
          </div>
          <div class="ps-row">
            <span class="ps-k">形状</span>
            <div class="seg">
              <button class="seg-i" :class="{ on: shape === 'capsule' }" @click="shape = 'capsule'">胶囊</button>
              <button class="seg-i" :class="{ on: shape === 'square' }" @click="shape = 'square'">方角</button>
            </div>
          </div>
          <div class="ps-row">
            <span class="ps-k">图标</span>
            <span class="mi-chip">内置 vol-down <MiIcon name="chevron-down" :size="13" /></span>
          </div>
          <div class="ps-row">
            <span class="ps-k">音效</span>
            <span class="mi-chip">咔哒 <MiIcon name="chevron-down" :size="13" /></span>
          </div>
          <div class="ps-row">
            <span class="ps-k">震动</span>
            <span class="mi-chip">轻点 <MiIcon name="chevron-down" :size="13" /></span>
          </div>
        </div>
      </div>

      <!-- 编辑工具栏 -->
      <div class="toolbar-pos">
        <EditToolbar />
      </div>

      <!-- 页点（编辑态恒显 + 加页） -->
      <div class="page-pos">
        <PageIndicator :pages="3" :current="1" editing />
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
.ws :deep(.topbar) { color: var(--canvas-text); }
.ws :deep(.badge) { background: var(--ok-tint); }
.editing-hint { font-size: 13px; font-weight: 600; color: var(--accent); }

.canvas {
  position: relative;
  flex: 1;
  display: flex;
  gap: 14px;
  padding: 10px 16px 14px;
  overflow: hidden;
}

/* 10×10 编辑网格 */
.grid-overlay {
  position: absolute;
  inset: 0;
  pointer-events: none;
  background:
    linear-gradient(var(--canvas-line) 1px, transparent 1px) 0 0 / 100% 10%,
    linear-gradient(90deg, var(--canvas-line) 1px, transparent 1px) 0 0 / 10% 100%;
  opacity: 0.55;
}

.pad-zone { flex: 1.5; min-width: 0; margin-bottom: 42px; }

.widget-col {
  width: 188px;
  flex: none;
  display: flex;
  flex-direction: column;
  gap: 11px;
  margin-bottom: 42px;
}
.widget-col > .cbtn { width: 100%; }
.knob-row { display: flex; align-items: center; justify-content: space-between; gap: 8px; padding: 0 4px; }

.prop-sheet {
  position: absolute;
  top: 12px;
  right: 14px;
  width: 250px;
  background: var(--glass);
  backdrop-filter: blur(28px);
  -webkit-backdrop-filter: blur(28px);
  border-radius: var(--r-card);
  box-shadow: var(--shadow-float);
  overflow: hidden;
  z-index: 10;
}
.ps-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 13px 16px 10px;
}
.ps-title { font-size: 14px; font-weight: 700; }
.ps-close {
  border: none;
  background: transparent;
  color: var(--text-2);
  cursor: pointer;
  display: flex;
  padding: 4px;
}
.ps-body { padding: 0 16px 14px; display: flex; flex-direction: column; gap: 11px; }
.ps-row { display: flex; align-items: center; justify-content: space-between; gap: 8px; }
.ps-k { font-size: 13px; color: var(--text-2); flex: none; }

.seg { display: flex; background: var(--card-2); border-radius: var(--r-pill); padding: 2.5px; }
.seg-i {
  border: none;
  background: transparent;
  font-family: inherit;
  font-size: 12px;
  font-weight: 600;
  color: var(--text-2);
  padding: 5px 12px;
  border-radius: var(--r-pill);
  cursor: pointer;
}
.seg-i.on { background: var(--card); color: var(--accent); box-shadow: 0 1px 4px rgba(0, 0, 0, 0.12); }

.toolbar-pos {
  position: absolute;
  left: 50%;
  bottom: 10px;
  transform: translateX(-50%);
  z-index: 12;
}
.page-pos { position: absolute; right: 16px; bottom: 14px; z-index: 5; }
</style>
