<script setup>
import { computed, ref } from 'vue'
import MiIcon from './components/MiIcon.vue'
import PhoneFrame from './components/PhoneFrame.vue'
import NavDrawer from './components/NavDrawer.vue'
import SpecScreen from './screens/SpecScreen.vue'
import ComponentGallery from './screens/ComponentGallery.vue'
import ConnectionScreen from './screens/ConnectionScreen.vue'
import WorkspaceRun from './screens/WorkspaceRun.vue'
import WorkspaceEdit from './screens/WorkspaceEdit.vue'
import TextScreen from './screens/TextScreen.vue'
import FilesScreen from './screens/FilesScreen.vue'
import AudioScreen from './screens/AudioScreen.vue'
import ClipboardScreen from './screens/ClipboardScreen.vue'
import SettingsScreen from './screens/SettingsScreen.vue'

/* 屏幕清单（左侧导航） */
const SCREENS = [
  { id: 'spec', name: '设计规范', icon: 'grid', orient: 'portrait', group: '设计' },
  { id: 'drawer', name: '全局抽屉', icon: 'menu', orient: 'portrait', group: '设计' },
  { id: 'workspace-components', name: '画布组件', icon: 'tune', orient: 'portrait', group: '设计' },
  { id: 'connection', name: '连接', icon: 'link', orient: 'portrait', group: '功能页' },
  { id: 'workspace-run', name: '工作台 · 运行态', icon: 'touch', orient: 'landscape', group: '功能页' },
  { id: 'workspace-edit', name: '工作台 · 编辑态', icon: 'edit', orient: 'landscape', group: '功能页' },
  { id: 'text', name: '文本', icon: 'text', orient: 'portrait', group: '功能页' },
  { id: 'files', name: '文件互传', icon: 'folder', orient: 'portrait', group: '功能页' },
  { id: 'audio', name: '音频输出', icon: 'audio', orient: 'portrait', group: '功能页' },
  { id: 'clipboard', name: '剪贴板', icon: 'clipboard', orient: 'portrait', group: '功能页' },
  { id: 'settings', name: '设置', icon: 'settings', orient: 'portrait', group: '功能页' },
]

const MAP = {
  spec: SpecScreen,
  drawer: ConnectionScreen,
  'workspace-components': ComponentGallery,
  connection: ConnectionScreen,
  'workspace-run': WorkspaceRun,
  'workspace-edit': WorkspaceEdit,
  text: TextScreen,
  files: FilesScreen,
  audio: AudioScreen,
  clipboard: ClipboardScreen,
  settings: SettingsScreen,
}

const current = ref('spec')
const active = computed(() => SCREENS.find((s) => s.id === current.value))
const comp = computed(() => MAP[current.value])

const dark = ref(false)
const groups = [...new Set(SCREENS.map((s) => s.group))]

/* 深色画布页状态栏翻白 */
const darkStatus = computed(() => current.value.startsWith('workspace'))
</script>

<template>
  <div class="shell" :class="{ dark }">
    <!-- 侧栏 -->
    <aside class="side">
      <div class="side-head">
        <div class="logo"><MiIcon name="touch" :size="20" /></div>
        <div>
          <div class="st">SimpleTouch UI 参考稿</div>
          <div class="ss">安卓端 MIUI 风格改版 · v0.1</div>
        </div>
      </div>

      <div class="theme-row">
        <button class="seg" :class="{ on: !dark }" @click="dark = false"><MiIcon name="sun" :size="15" />浅色</button>
        <button class="seg" :class="{ on: dark }" @click="dark = true"><MiIcon name="moon" :size="15" />深色</button>
      </div>

      <nav class="list">
        <template v-for="g in groups" :key="g">
          <div class="g-title">{{ g }}</div>
          <button
            v-for="s in SCREENS.filter((x) => x.group === g)"
            :key="s.id"
            class="nav-item"
            :class="{ on: s.id === current }"
            @click="current = s.id"
          >
            <MiIcon :name="s.icon" :size="18" />
            <span>{{ s.name }}</span>
            <span v-if="s.orient === 'landscape'" class="orient">横屏</span>
          </button>
        </template>
      </nav>

      <footer class="side-foot">
        改样式先改 <code>src/tokens.css</code>；
        <code>npm run dev</code> 启动热更新预览。
      </footer>
    </aside>

    <!-- 展示台 -->
    <main class="stage">
      <PhoneFrame :orient="active.orient" :dark="darkStatus">
        <component :is="comp" :key="current" />
        <NavDrawer v-if="current === 'drawer'" active="connection" />
      </PhoneFrame>
    </main>
  </div>
</template>

<style scoped>
.shell {
  display: flex;
  height: 100vh;
  background: var(--bg-deep);
  color: var(--text-1);
}

/* 侧栏 */
.side {
  width: 244px;
  flex: none;
  display: flex;
  flex-direction: column;
  padding: 18px 14px;
  border-right: 1px solid var(--divider);
  background: var(--bg);
}
.side-head { display: flex; align-items: center; gap: 11px; padding: 4px 6px 16px; }
.logo {
  width: 38px; height: 38px;
  border-radius: 13px;
  background: linear-gradient(135deg, var(--accent), #6fa4ff);
  color: #fff;
  display: flex; align-items: center; justify-content: center;
  flex: none;
}
.st { font-size: 14px; font-weight: 700; }
.ss { font-size: 11px; color: var(--text-2); margin-top: 2px; }

.theme-row { display: flex; background: var(--card-2); border-radius: var(--r-pill); padding: 3px; margin: 0 2px 14px; }
.seg {
  flex: 1;
  display: inline-flex; align-items: center; justify-content: center; gap: 6px;
  border: none;
  background: transparent;
  font-family: inherit;
  font-size: 13px;
  font-weight: 600;
  color: var(--text-2);
  padding: 7px 0;
  border-radius: var(--r-pill);
  cursor: pointer;
}
.seg.on { background: var(--card); color: var(--accent); box-shadow: 0 1px 4px rgba(0, 0, 0, 0.12); }

.list { flex: 1; overflow-y: auto; }
.g-title { font-size: 11px; font-weight: 600; color: var(--text-3); padding: 12px 10px 6px; letter-spacing: 1px; }
.nav-item {
  display: flex;
  align-items: center;
  gap: 10px;
  width: 100%;
  border: none;
  background: transparent;
  font-family: inherit;
  font-size: 13.5px;
  font-weight: 500;
  color: var(--text-1);
  padding: 9px 10px;
  border-radius: 12px;
  cursor: pointer;
  text-align: left;
}
.nav-item:hover { background: var(--card-2); }
.nav-item.on { background: var(--accent-tint); color: var(--accent); font-weight: 600; }
.orient {
  margin-left: auto;
  font-size: 10px;
  color: var(--text-3);
  background: var(--card-2);
  border-radius: var(--r-pill);
  padding: 2px 7px;
}

.side-foot {
  padding: 12px 8px 2px;
  font-size: 11px;
  color: var(--text-3);
  line-height: 1.6;
  border-top: 1px solid var(--divider);
}
.side-foot code { background: var(--card-2); border-radius: 5px; padding: 1px 5px; }

/* 展示台 */
.stage {
  flex: 1;
  display: flex;
  align-items: center;
  justify-content: center;
  overflow: auto;
  padding: 28px;
  background:
    radial-gradient(var(--track) 1px, transparent 1px) 0 0 / 22px 22px,
    var(--bg-deep);
}
</style>
