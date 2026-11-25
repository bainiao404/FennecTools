<script setup>
import { ref } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import MiSwitch from '../components/MiSwitch.vue'
import MiSlider from '../components/MiSlider.vue'
import StatusBadge from '../components/StatusBadge.vue'

const sw = ref(true)
const sv = ref(46)
const seg = ref('a')

const COLORS = [
  { name: '强调色 accent（实心块）', val: '#3482FF', bg: '#3482ff', fg: '#fff' },
  { name: '成功 ok（实心块）', val: '#35C759', bg: '#35c759', fg: '#fff' },
  { name: '警示 warn', val: '#FF9F0A', bg: '#ff9f0a', fg: '#fff' },
  { name: '危险 danger（实心块）', val: '#FF3B30', bg: '#ff3b30', fg: '#fff' },
  { name: '页面底色 bg', val: '#F3F4F7', bg: '#f3f4f7', fg: '#111318' },
  { name: '卡片 card', val: '#FFFFFF', bg: '#ffffff', fg: '#111318' },
  { name: '画布 canvas', val: '#17181C', bg: '#17181c', fg: '#fff' },
  { name: '触摸板机身（定值）', val: '#212226', bg: '#212226', fg: '#fff' },
]

const PRINCIPLES = [
  ['卡片化层级', '全部内容装进 22px 大圆角卡片，组标题置于卡外，页面留白呼吸感（MIUI 设置页骨架）'],
  ['实心色块反馈', '主操作与选中态使用实心饱和色块（蓝 #3482FF / 绿 #35C759 / 红 #FF3B30），不用淡色底——色彩反馈要扎实'],
  ['图标自带色彩', '有图标的控件由彩色图标本身表达语义，去掉彩色背景容器，减少背景色干扰'],
  ['文字操作纯蓝链接', '行内次要操作（去设置 / 取消 / 清空）走纯色文字，不加背景，保持界面干净'],
  ['磨砂玻璃分层', '顶栏 / 抽屉 / 弹层 / 浮动工具条使用 backdrop-blur 半透明材质，随滚动内容透出'],
  ['画布恒定深色', '工作台画布与触摸板机身（#212226）不随主题，浅色外壳 + 深色工具区形成「桌面上的数位板」心智'],
  ['保留拟物资产', '触摸板黑色拟物面（点阵 + 取景角标）为用户多轮迭代确认的视觉资产，原样保留'],
  ['导航必须显式', 'MIUI 全面屏手势拦截边缘手势：抽屉永远保留顶栏 ≡ 显式入口'],
]

/* 彩色语义图标目录（控件中的实际用法） */
const SEMANTIC = [
  { n: 'link', c: '#3482ff' },
  { n: 'touch', c: '#3482ff' },
  { n: 'text', c: '#a66bff' },
  { n: 'folder', c: '#ff9500' },
  { n: 'audio', c: '#00c2b2' },
  { n: 'clipboard', c: '#35c759' },
  { n: 'note', c: '#ff9500' },
  { n: 'vibration', c: '#ff5c8a' },
  { n: 'shield', c: '#ff9f0a' },
  { n: 'settings', c: '#8e8e93' },
]
</script>

<template>
  <div class="mi-page spec">
    <div class="mi-page-head">
      <div>
        <div class="t-title">设计规范</div>
        <div class="t-sub sub">MIUI 风格语言 × SimpleTouch 安卓端 · 令牌一览</div>
      </div>
    </div>

    <!-- 设计原则 -->
    <div class="mi-card principles">
      <div v-for="p in PRINCIPLES" :key="p[0]" class="p-row">
        <div class="p-key">{{ p[0] }}</div>
        <div class="p-val">{{ p[1] }}</div>
      </div>
    </div>

    <!-- 色彩 -->
    <h3 class="sec-title">色彩</h3>
    <div class="color-grid">
      <div v-for="c in COLORS" :key="c.name" class="swatch mi-card">
        <div class="chip" :style="{ background: c.bg, color: c.fg }">{{ c.val }}</div>
        <div class="sw-name">{{ c.name }}</div>
      </div>
    </div>

    <!-- 字体 -->
    <h3 class="sec-title">字体</h3>
    <div class="mi-card type-card">
      <div class="type-row"><span class="t-title">大标题 26 / 700</span><span class="t-cap">页面标题</span></div>
      <div class="type-row"><span class="t-h2">区块标题 18 / 600</span><span class="t-cap">卡片内分组</span></div>
      <div class="type-row"><span class="t-body">正文 15 / 400</span><span class="t-cap">设置行标题</span></div>
      <div class="type-row"><span class="t-sub">辅助 13 / 400</span><span class="t-cap">说明文字</span></div>
      <div class="type-row"><span class="t-cap">角标 12 / 400</span><span class="t-cap">元信息</span></div>
    </div>

    <!-- 圆角 -->
    <h3 class="sec-title">圆角</h3>
    <div class="radius-row">
      <div class="rd" style="border-radius: 22px">22 卡片</div>
      <div class="rd" style="border-radius: 16px">16 行块</div>
      <div class="rd" style="border-radius: 12px">12 内格</div>
      <div class="rd" style="border-radius: 999px">胶囊</div>
    </div>

    <!-- 按钮 -->
    <h3 class="sec-title">按钮（实心反馈）</h3>
    <div class="mi-card ctrl-card">
      <div class="ctrl-row">
        <button class="mi-btn mi-btn-primary">主操作</button>
        <button class="mi-btn mi-btn-outline">次级操作</button>
        <button class="mi-btn mi-btn-danger">危险操作</button>
      </div>
      <div class="ctrl-row">
        <button class="mi-btn mi-btn-tint mi-btn-sm">去设置</button>
        <button class="mi-btn mi-btn-ghost-danger mi-btn-sm">取消</button>
        <span class="mi-tag">连接后可用</span>
        <StatusBadge state="connected" />
        <StatusBadge state="listening" />
        <StatusBadge state="stopped" />
      </div>
    </div>

    <!-- 分段选择器 -->
    <h3 class="sec-title">分段选择器（实心色块选中）</h3>
    <div class="mi-seg">
      <button class="mi-seg-item" :class="{ on: seg === 'a' }" @click="seg = 'a'">选项一</button>
      <button class="mi-seg-item green" :class="{ on: seg === 'b' }" @click="seg = 'b'">选项二</button>
      <button class="mi-seg-item" :class="{ on: seg === 'c' }" @click="seg = 'c'">选项三</button>
    </div>

    <!-- 开关与滑杆 -->
    <h3 class="sec-title">开关与滑杆</h3>
    <div class="mi-card ctrl-card">
      <div class="ctrl-row">
        <MiSwitch v-model="sw" />
        <div class="slider-demo"><MiSlider v-model="sv" /></div>
        <span class="t-sub t-mono">{{ sv }}</span>
      </div>
    </div>

    <!-- 彩色语义图标 -->
    <h3 class="sec-title">彩色语义图标（控件用法：无背景容器）</h3>
    <div class="mi-card sem-card">
      <div v-for="s in SEMANTIC" :key="s.n" class="sem" :style="{ color: s.c }">
        <MiIcon :name="s.n" :size="24" />
      </div>
    </div>

    <!-- 图标集 -->
    <h3 class="sec-title">图标集</h3>
    <div class="mi-card icon-card">
      <span
        v-for="n in ['menu','link','touch','text','folder','audio','clipboard','settings','edit','plus','close','trash','chevron-down','chevron-right','check','image','doc','send','wifi','bt','vol-up','vol-down','tune','rotate','scroll','note','vibration','shield','download','copy','monitor','tablet','power','gauge','gamepad','knob','wheel','joystick','paste']"
        :key="n"
        class="ic"
        :title="n"
      ><MiIcon :name="n" :size="21" /></span>
    </div>
  </div>
</template>

<style scoped>
.spec { overflow-y: auto; height: 100%; }
.principles { padding: 6px 0; }
.p-row { padding: 11px 18px; position: relative; }
.p-row + .p-row::before { content: ""; position: absolute; top: 0; left: 18px; right: 18px; height: 1px; background: var(--divider); }
.p-key { font-size: 14px; font-weight: 600; margin-bottom: 3px; }
.p-val { font-size: 12.5px; color: var(--text-2); line-height: 1.55; }

.sec-title { font-size: 14px; font-weight: 600; color: var(--text-2); margin: 20px 4px 10px; }

.color-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
.swatch { padding: 10px; }
.chip {
  height: 44px;
  border-radius: 12px;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 12px;
  font-weight: 600;
  font-family: "Cascadia Mono", Consolas, monospace;
}
.sw-name { font-size: 11.5px; color: var(--text-2); margin-top: 7px; }

.type-card { padding: 4px 18px; }
.type-row { display: flex; align-items: baseline; justify-content: space-between; padding: 11px 0; position: relative; }
.type-row + .type-row::before { content: ""; position: absolute; top: 0; left: 0; right: 0; height: 1px; background: var(--divider); }

.radius-row { display: flex; gap: 10px; }
.rd {
  flex: 1;
  height: 62px;
  background: var(--card);
  box-shadow: var(--shadow-card);
  display: flex;
  align-items: flex-end;
  justify-content: center;
  padding-bottom: 6px;
  font-size: 11px;
  color: var(--text-3);
}

.ctrl-card { padding: 14px 18px; display: flex; flex-direction: column; gap: 14px; }
.ctrl-row { display: flex; align-items: center; gap: 10px; flex-wrap: wrap; }
.slider-demo { flex: 1; min-width: 120px; }

.sem-card { padding: 14px 16px; display: flex; justify-content: space-between; }
.sem { display: flex; align-items: center; justify-content: center; }

.icon-card { padding: 12px 16px; display: grid; grid-template-columns: repeat(7, 1fr); gap: 6px; }
.ic {
  height: 42px;
  border-radius: 10px;
  background: var(--card-2);
  display: flex;
  align-items: center;
  justify-content: center;
  color: var(--text-2);
}
</style>