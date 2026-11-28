<script setup>
import { reactive } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import MiSwitch from '../components/MiSwitch.vue'
import MiSlider from '../components/MiSlider.vue'
import PageHeader from '../components/PageHeader.vue'

const demo = reactive({
  a: true,
  b: false,
  slider: 62,
  seg: 'auto',
})

const COLORS = [
  { name: 'Accent', token: '--accent', value: '#3482FF', note: '主操作 / 选中 / 链接' },
  { name: 'Success', token: '--ok', value: '#35C759', note: '在线 / 成功 / 可用' },
  { name: 'Warning', token: '--warn', value: '#FF9F0A', note: '注意 / 降级 / 待处理' },
  { name: 'Danger', token: '--danger', value: '#FF3B30', note: '断开 / 失败 / 删除' },
  { name: 'Purple', token: '--purple', value: '#A66BFF', note: '辅助语义（文本/网络）' },
  { name: 'Teal', token: '--teal', value: '#00C2B2', note: '辅助语义（滚动/设备）' },
]

const TYPE = [
  { token: '--f-page · 26px / 700', sample: '页面标题', cls: 't-page' },
  { token: '--f-h2 · 17px / 600', sample: '卡片标题', cls: 't-h2' },
  { token: '--f-body · 14.5px / 500', sample: '正文与设置行标题', cls: 't-body' },
  { token: '--f-sub · 13px / 400', sample: '辅助说明与分组标题', cls: 't-sub' },
  { token: '--f-cap · 12px / 400', sample: '时间戳 / 元信息 / 标签', cls: 't-cap' },
]

const RADII = [
  { name: '窗口', token: '--r-window', value: '16px' },
  { name: '卡片', token: '--r-card', value: '20px' },
  { name: '面板', token: '--r-panel', value: '24px' },
  { name: '行内块', token: '--r-row', value: '14px' },
  { name: '输入/缩略', token: '--r-inner', value: '10px' },
]
</script>

<template>
  <div class="page-body">
    <PageHeader
      title="设计规范"
      subtitle="PC 端 MIUI 视觉基线：令牌、排版、组件与桌面布局。改样式先改 tokens.css。"
    >
      <template #actions>
        <span class="mi-tag accent">v0.1 · 参考稿</span>
      </template>
    </PageHeader>

    <!-- 原则 -->
    <section class="principles">
      <div class="mi-card principle">
        <div class="p-ic" style="color: var(--accent)"><MiIcon name="tune" :size="21" /></div>
        <div>
          <div class="p-title">单一强调蓝</div>
          <div class="p-text">主操作、选中态与链接统一使用 MIUI 蓝；危险动作才使用实心红。</div>
        </div>
      </div>
      <div class="mi-card principle">
        <div class="p-ic" style="color: var(--ok)"><MiIcon name="grid" :size="21" /></div>
        <div>
          <div class="p-title">分组卡片</div>
          <div class="p-text">设置按语义分组，组标题在卡片外；卡片内行分隔线从图标右侧起始。</div>
        </div>
      </div>
      <div class="mi-card principle">
        <div class="p-ic" style="color: var(--warn)"><MiIcon name="monitor" :size="21" /></div>
        <div>
          <div class="p-title">桌面密度</div>
          <div class="p-text">保留大圆角与留白，但行高收敛到 56px，信息密度高于手机端。</div>
        </div>
      </div>
    </section>

    <!-- 色彩 -->
    <section class="mi-group">
      <div class="mi-group-title">色彩令牌</div>
      <div class="mi-card swatches">
        <div v-for="c in COLORS" :key="c.name" class="swatch">
          <div class="sw-block" :style="{ background: c.value }" />
          <div class="sw-name">{{ c.name }}</div>
          <div class="sw-token t-mono">{{ c.token }}</div>
          <div class="sw-note">{{ c.note }}</div>
        </div>
      </div>
    </section>

    <div class="two">
      <!-- 排版 -->
      <section class="mi-group">
        <div class="mi-group-title">字阶</div>
        <div class="mi-card type-list">
          <div v-for="t in TYPE" :key="t.token" class="type-row">
            <span :class="t.cls">{{ t.sample }}</span>
            <span class="t-mono type-token">{{ t.token }}</span>
          </div>
        </div>
      </section>

      <!-- 圆角 -->
      <section class="mi-group">
        <div class="mi-group-title">圆角</div>
        <div class="mi-card radius-list">
          <div v-for="r in RADII" :key="r.name" class="radius-row">
            <span class="radius-box" :style="{ borderRadius: r.value }" />
            <span class="radius-name">{{ r.name }}</span>
            <span class="t-mono radius-token">{{ r.value }}</span>
          </div>
        </div>
      </section>
    </div>

    <!-- 组件 -->
    <section class="mi-group">
      <div class="mi-group-title">核心组件</div>
      <div class="mi-card comps">
        <div class="comp-block">
          <div class="comp-label">按钮</div>
          <div class="comp-row">
            <button class="mi-btn mi-btn-primary" type="button"><MiIcon name="link" :size="15" />主操作</button>
            <button class="mi-btn mi-btn-outline" type="button">次级</button>
            <button class="mi-btn mi-btn-ghost" type="button">文字</button>
            <button class="mi-btn mi-btn-danger" type="button">危险</button>
            <button class="mi-btn mi-btn-ghost-danger" type="button">取消</button>
          </div>
        </div>

        <div class="comp-block">
          <div class="comp-label">Chip / 标签</div>
          <div class="comp-row">
            <button class="mi-chip on" type="button">已选中</button>
            <button class="mi-chip" type="button">默认</button>
            <span class="mi-tag accent">accent</span>
            <span class="mi-tag ok">成功</span>
            <span class="mi-tag warn">注意</span>
            <span class="mi-tag danger">失败</span>
          </div>
        </div>

        <div class="comp-block">
          <div class="comp-label">开关与分段</div>
          <div class="comp-row">
            <MiSwitch v-model="demo.a" />
            <MiSwitch v-model="demo.b" />
            <div class="mi-seg" style="width: 230px">
              <button class="mi-seg-item" :class="{ on: demo.seg === 'auto' }" type="button" @click="demo.seg = 'auto'">自动</button>
              <button class="mi-seg-item" :class="{ on: demo.seg === 'bt' }" type="button" @click="demo.seg = 'bt'">蓝牙</button>
              <button class="mi-seg-item" :class="{ on: demo.seg === 'lan' }" type="button" @click="demo.seg = 'lan'">局域网</button>
            </div>
          </div>
        </div>

        <div class="comp-block">
          <div class="comp-label">滑杆与输入</div>
          <div class="comp-row slider-row">
            <MiSlider v-model="demo.slider" :min="0" :max="100" style="max-width: 240px" />
            <span class="t-mono demo-val">{{ demo.slider }}%</span>
            <input class="mi-input" style="max-width: 190px" placeholder="设备名称" />
            <select class="mi-select" style="max-width: 150px">
              <option>自动选择</option>
            </select>
          </div>
        </div>
      </div>
    </section>

    <!-- 桌面布局 -->
    <section class="mi-group">
      <div class="mi-group-title">桌面布局</div>
      <div class="mi-card layout-card">
        <div class="wireframe">
          <div class="wf-title">标题栏 44px</div>
          <div class="wf-body">
            <div class="wf-side">页面栏<br />224px</div>
            <div class="wf-main">
              <div class="wf-pad">内容区 · padding 28px · max 1120px</div>
              <div class="wf-cards">
                <div class="wf-card">卡片 20px</div>
                <div class="wf-card">卡片 20px</div>
              </div>
            </div>
          </div>
        </div>
        <div class="layout-specs">
          <div class="spec"><span>标题栏</span><b class="t-mono">44 px</b></div>
          <div class="spec"><span>页面栏</span><b class="t-mono">224 / 76 px</b></div>
          <div class="spec"><span>内容内边距</span><b class="t-mono">28 px</b></div>
          <div class="spec"><span>卡片间距</span><b class="t-mono">18 px</b></div>
          <div class="spec"><span>卡片圆角</span><b class="t-mono">20 px</b></div>
          <div class="spec"><span>双列断点</span><b class="t-mono">1180 px</b></div>
        </div>
      </div>
    </section>

    <!-- 交互 -->
    <section class="mi-group">
      <div class="mi-group-title">交互约定</div>
      <div class="mi-card">
        <div class="mi-row">
          <div class="mi-row-icon" style="color: var(--accent)"><MiIcon name="activity" :size="22" /></div>
          <div class="mi-row-main"><div class="mi-row-title">悬停与按下</div><div class="mi-row-sub">背景过渡 150 ms；按下 scale 0.975，不做弹跳。</div></div>
        </div>
        <div class="mi-row">
          <div class="mi-row-icon" style="color: var(--ok)"><MiIcon name="check" :size="22" /></div>
          <div class="mi-row-main"><div class="mi-row-title">状态反馈</div><div class="mi-row-sub">开关 200 ms；进度条 400 ms；状态点使用 4 px 同色光晕。</div></div>
        </div>
        <div class="mi-row">
          <div class="mi-row-icon" style="color: var(--warn)"><MiIcon name="shield" :size="22" /></div>
          <div class="mi-row-main"><div class="mi-row-title">危险确认</div><div class="mi-row-sub">断开/移除/清空使用文字红或实心红；破坏性操作保留二次确认。</div></div>
        </div>
      </div>
    </section>
  </div>
</template>

<style scoped>
.principles { display: grid; grid-template-columns: repeat(3, 1fr); gap: 14px; margin-bottom: 24px; }
.principle { display: flex; gap: 12px; padding: 15px; }
.p-ic {
  width: 34px;
  height: 34px;
  display: flex;
  align-items: center;
  justify-content: center;
  flex: none;
}
.p-title { font-size: 13px; font-weight: 600; margin-bottom: 4px; }
.p-text { font-size: 11px; color: var(--text-2); line-height: 1.6; }

.swatches { display: grid; grid-template-columns: repeat(6, 1fr); gap: 12px; padding: 16px; }
.swatch { min-width: 0; }
.sw-block { height: 52px; border-radius: 12px; box-shadow: inset 0 0 0 1px rgba(0, 0, 0, 0.05); }
.sw-name { font-size: 12px; font-weight: 600; margin-top: 8px; }
.sw-token { font-size: 9.5px; color: var(--text-3); margin-top: 2px; }
.sw-note { font-size: 10px; color: var(--text-2); margin-top: 5px; line-height: 1.4; }

.two { display: grid; grid-template-columns: 1fr 1fr; gap: 18px; }
.type-list, .radius-list { padding: 6px 0; }
.type-row {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 14px;
  padding: 11px 18px;
}
.type-row + .type-row { border-top: 1px solid var(--divider); }
.type-token { font-size: 9.5px; color: var(--text-3); text-align: right; }
.radius-row { display: flex; align-items: center; gap: 12px; padding: 10px 18px; }
.radius-row + .radius-row { border-top: 1px solid var(--divider); }
.radius-box {
  width: 34px;
  height: 34px;
  background: var(--accent-tint);
  border: 1.5px solid var(--accent);
  flex: none;
}
.radius-name { flex: 1; font-size: 12px; }
.radius-token { font-size: 10px; color: var(--text-3); }

.comps { padding: 4px 18px 16px; }
.comp-block { padding: 13px 0; }
.comp-block + .comp-block { border-top: 1px solid var(--divider); }
.comp-label { font-size: 11px; font-weight: 600; color: var(--text-3); margin-bottom: 10px; }
.comp-row { display: flex; align-items: center; gap: 9px; flex-wrap: wrap; }
.slider-row { gap: 14px; }
.demo-val { font-size: 11px; color: var(--text-2); width: 34px; }

.layout-card { display: flex; gap: 22px; padding: 18px; align-items: stretch; }
.wireframe {
  flex: 1;
  border: 1px solid var(--divider);
  border-radius: 12px;
  overflow: hidden;
  background: var(--card-2);
  min-height: 190px;
}
.wf-title {
  height: 30px;
  display: flex;
  align-items: center;
  padding: 0 10px;
  font-size: 9px;
  color: var(--text-3);
  background: var(--card);
  border-bottom: 1px solid var(--divider);
}
.wf-body { display: flex; height: calc(100% - 30px); }
.wf-side {
  width: 74px;
  border-right: 1px solid var(--divider);
  background: var(--card);
  font-size: 8.5px;
  color: var(--text-3);
  padding: 9px 7px;
  line-height: 1.5;
}
.wf-main { flex: 1; padding: 12px; }
.wf-pad {
  border: 1px dashed var(--track);
  border-radius: 8px;
  padding: 10px;
  font-size: 8.5px;
  color: var(--text-3);
}
.wf-cards { display: grid; grid-template-columns: 1fr 1fr; gap: 7px; margin-top: 8px; }
.wf-card {
  height: 54px;
  background: var(--card);
  border-radius: 8px;
  box-shadow: var(--shadow-card);
  font-size: 8.5px;
  color: var(--text-3);
  display: flex;
  align-items: center;
  justify-content: center;
}
.layout-specs {
  width: 210px;
  flex: none;
  display: grid;
  grid-template-columns: 1fr;
  gap: 1px;
  background: var(--divider);
  border-radius: 10px;
  overflow: hidden;
}
.spec {
  display: flex;
  justify-content: space-between;
  align-items: center;
  background: var(--card);
  padding: 8px 11px;
  font-size: 11px;
  color: var(--text-2);
}
.spec b { color: var(--text-1); font-size: 10.5px; }

@media (max-width: 1100px) {
  .principles { grid-template-columns: 1fr; }
  .swatches { grid-template-columns: repeat(3, 1fr); }
  .two { grid-template-columns: 1fr; }
  .layout-card { flex-direction: column; }
  .layout-specs { width: 100%; grid-template-columns: 1fr 1fr; }
}
</style>