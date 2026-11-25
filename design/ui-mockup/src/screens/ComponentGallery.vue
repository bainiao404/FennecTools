<script setup>
import AppTopBar from '../components/AppTopBar.vue'
import MiIcon from '../components/MiIcon.vue'
import CanvasButton from '../components/canvas/CanvasButton.vue'
import CanvasKnob from '../components/canvas/CanvasKnob.vue'
import CanvasWheel from '../components/canvas/CanvasWheel.vue'
import CanvasJoystick from '../components/canvas/CanvasJoystick.vue'
import CanvasTaskbar from '../components/canvas/CanvasTaskbar.vue'
import TouchpadFace from '../components/canvas/TouchpadFace.vue'

/* 画布组件画廊：逐个展示工作台可放置组件的独立 UI 与变体
   画布组件恒定深色（不随主题），与触摸板机身 #212226 同域 */
</script>

<template>
  <div class="gallery">
    <AppTopBar title="画布组件" state="connected" transparent />

    <div class="body">
      <!-- 说明 -->
      <div class="intro">
        <span class="intro-ic"><MiIcon name="info" :size="16" /></span>
        <span>画布组件恒定深色 UI，不随主题；与触摸板机身 <code>#212226</code> 同域。尺寸按画布比例可调。</span>
      </div>

      <!-- 1. 快捷键按钮 -->
      <section class="grp">
        <div class="grp-head">
          <span class="grp-title">快捷键按钮</span>
          <span class="grp-tag">Action · preset / custom</span>
        </div>
        <div class="panel">
          <div class="variants">
            <div class="v">
              <div class="v-stage"><CanvasButton label="音量+" icon="vol-up" /></div>
              <div class="v-lb">胶囊 · 图标</div>
            </div>
            <div class="v">
              <div class="v-stage"><CanvasButton label="Ctrl+S" /></div>
              <div class="v-lb">胶囊 · 纯文字</div>
            </div>
            <div class="v">
              <div class="v-stage"><CanvasButton label="音量−" icon="vol-down" shape="square" /></div>
              <div class="v-lb">方角 · 图标</div>
            </div>
            <div class="v">
              <div class="v-stage"><CanvasButton label="上一页" icon="scroll" selected /></div>
              <div class="v-lb">编辑态选中（手柄）</div>
            </div>
          </div>
          <div class="params">
            形状胶囊 / 方角 · 图标可换 · 触发音效与震动可挂 · PC 能力缺失时灰显
          </div>
        </div>
      </section>

      <!-- 2. 文本输入 -->
      <section class="grp">
        <div class="grp-head">
          <span class="grp-title">文本输入</span>
          <span class="grp-tag">Text · 每页至多一个</span>
        </div>
        <div class="panel">
          <div class="v-stage wide"><CanvasButton label="文本输入" icon="text" wide /></div>
          <div class="params">
            运行态点按弹出输入框 · 逐字符直注 + 回删镜像（TextSyncDiff）· 无 PC 文本注入能力时灰显
          </div>
        </div>
      </section>

      <!-- 3. 旋钮 -->
      <section class="grp">
        <div class="grp-head">
          <span class="grp-title">旋钮</span>
          <span class="grp-tag">Knob · 可多个</span>
        </div>
        <div class="panel">
          <div class="variants">
            <div class="v">
              <div class="v-stage tall"><CanvasKnob :size="104" /></div>
              <div class="v-lb">运行态</div>
            </div>
            <div class="v">
              <div class="v-stage tall"><CanvasKnob :size="104" selected /></div>
              <div class="v-lb">编辑态选中</div>
            </div>
          </div>
          <div class="params">
            灵敏度 5–90°/格（默认 15°）· 顺时针 / 逆时针各绑一键 · 松手回弹刻度
          </div>
        </div>
      </section>

      <!-- 4. 滚轮 -->
      <section class="grp">
        <div class="grp-head">
          <span class="grp-title">滚轮</span>
          <span class="grp-tag">Wheel · 可多个</span>
        </div>
        <div class="panel">
          <div class="variants">
            <div class="v">
              <div class="v-stage tall"><CanvasWheel :width="40" :height="104" /></div>
              <div class="v-lb">纵向</div>
            </div>
            <div class="v">
              <div class="v-stage tall"><CanvasWheel orient="horizontal" :width="104" :height="40" /></div>
              <div class="v-lb">横向</div>
            </div>
          </div>
          <div class="params">
            灵敏度 16–96dp/格（默认 32）· 正 / 负方向各绑一键 · 刻度随格距衰减
          </div>
        </div>
      </section>

      <!-- 5. 方向摇杆 -->
      <section class="grp">
        <div class="grp-head">
          <span class="grp-title">方向摇杆</span>
          <span class="grp-tag">Joystick · 可多个</span>
        </div>
        <div class="panel">
          <div class="variants">
            <div class="v">
              <div class="v-stage tall"><CanvasJoystick :size="116" /></div>
              <div class="v-lb">运行态（WASD）</div>
            </div>
            <div class="v">
              <div class="v-stage tall"><CanvasJoystick :size="116" selected /></div>
              <div class="v-lb">编辑态选中</div>
            </div>
          </div>
          <div class="params">
            死区 10–50%（默认 25%）· 四向 + 中心可绑 · 输出走按键按住或虚拟手柄左摇杆轴
          </div>
        </div>
      </section>

      <!-- 6. 任务栏 -->
      <section class="grp">
        <div class="grp-head">
          <span class="grp-title">任务栏</span>
          <span class="grp-tag">Taskbar · 每页至多一个</span>
        </div>
        <div class="panel">
          <div class="v-stage wide"><CanvasTaskbar /></div>
          <div class="params">
            PC 任务栏镜像 · 图标 24–64dp · 同应用堆叠角标 · 点按激活 / 长按关闭（二次确认）
          </div>
        </div>
      </section>

      <!-- 7. 触摸板 -->
      <section class="grp">
        <div class="grp-head">
          <span class="grp-title">触摸板</span>
          <span class="grp-tag">每页独立 · 拟物面</span>
        </div>
        <div class="panel">
          <div class="pad-stage"><TouchpadFace /></div>
          <div class="params">
            单指移动 / 点按左键 · 双指点按右键 · 双指滑动滚轮 · 三指点按中键
          </div>
        </div>
      </section>

      <div class="foot">
        共 7 类组件 · 每页上限 27 个（触摸板占 1 槽位）· 多页可分别布局
      </div>
    </div>
  </div>
</template>

<style scoped>
.gallery {
  flex: 1;
  display: flex;
  flex-direction: column;
  background: var(--canvas-bg);
  color: var(--canvas-text);
}
.gallery :deep(.topbar) {
  color: var(--canvas-text);
  background: rgba(23, 24, 28, 0.84);
  backdrop-filter: blur(20px);
  -webkit-backdrop-filter: blur(20px);
  position: relative;
  z-index: 20;
}
.gallery :deep(.badge) { background: var(--ok-tint); }

.body {
  flex: 1;
  overflow-y: auto;
  padding: 4px 20px 24px;
}

/* ---------- 说明条 ---------- */
.intro {
  display: flex;
  gap: 9px;
  align-items: flex-start;
  padding: 10px 12px;
  margin-bottom: 18px;
  border-radius: var(--r-row);
  background: rgba(255, 255, 255, 0.045);
  border: 1px solid rgba(255, 255, 255, 0.07);
  font-size: 11.5px;
  line-height: 1.55;
  color: var(--canvas-text-dim);
}
.intro-ic { display: flex; color: var(--accent); flex: none; padding-top: 1px; }
.intro code {
  font-family: "Cascadia Mono", Consolas, monospace;
  background: rgba(255, 255, 255, 0.08);
  border-radius: 5px;
  padding: 1px 4px;
}

/* ---------- 分组 ---------- */
.grp { margin-bottom: 20px; }
.grp-head {
  display: flex;
  align-items: baseline;
  gap: 8px;
  padding: 0 2px 9px;
}
.grp-title { font-size: 15px; font-weight: 600; }
.grp-tag { font-size: 10.5px; color: var(--canvas-text-dim); }

/* 深色玻璃面板（画布上的组件容器） */
.panel {
  padding: 14px;
  border-radius: var(--r-card);
  background: rgba(255, 255, 255, 0.045);
  border: 1px solid rgba(255, 255, 255, 0.075);
}

.variants {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 12px;
}

.v { display: flex; flex-direction: column; gap: 8px; }
.v-stage {
  height: 66px;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 10px;
}
.v-stage.tall { height: 116px; padding: 10px 6px; }
.v-stage.wide { height: auto; padding: 6px 0 4px; }

.v-stage :deep(.cbtn) { max-width: 100%; }

.v-lb {
  text-align: center;
  font-size: 10.5px;
  color: var(--canvas-text-dim);
}

/* 竖屏内任务栏 dock 收窄，避免溢出面板 */
.panel :deep(.dock) { gap: 5px; padding: 6px 8px; }
.panel :deep(.tile) { width: 30px; }
.panel :deep(.tile .icon) {
  width: 27px;
  height: 27px;
  border-radius: 8px;
  font-size: 12px;
}

.pad-stage { padding: 2px 0 4px; }
.pad-stage :deep(.touchpad) { height: 148px; }

.params {
  margin-top: 13px;
  padding-top: 11px;
  border-top: 1px solid rgba(255, 255, 255, 0.06);
  font-size: 11px;
  line-height: 1.6;
  color: var(--canvas-text-dim);
}

.foot {
  text-align: center;
  font-size: 11px;
  color: var(--canvas-text-dim);
  padding: 6px 0 4px;
}
</style>