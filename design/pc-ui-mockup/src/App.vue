<script setup>
import { computed, nextTick, ref, watch } from 'vue'
import WindowTitleBar from './components/WindowTitleBar.vue'
import SideNav from './components/SideNav.vue'
import ConnectionScreen from './screens/ConnectionScreen.vue'
import SettingsScreen from './screens/SettingsScreen.vue'
import FilesScreen from './screens/FilesScreen.vue'
import ClipboardScreen from './screens/ClipboardScreen.vue'
import LogsScreen from './screens/LogsScreen.vue'
import RoadmapScreen from './screens/RoadmapScreen.vue'
import SpecScreen from './screens/SpecScreen.vue'

const dark = ref(false)
const connected = ref(true)
const transport = ref('局域网 TCP')
const latency = ref('4 ms')

const NAV = [
  { id: 'connection', label: '连接', icon: 'link', color: '#3482ff', group: '功能页' },
  { id: 'settings', label: '设置', icon: 'settings', color: '#8e8e93', group: '功能页' },
  { id: 'files', label: '文件', icon: 'folder', color: '#ff9500', group: '功能页' },
  { id: 'clipboard', label: '剪贴板', icon: 'clipboard', color: '#35c759', group: '功能页' },
  { id: 'logs', label: '日志', icon: 'terminal', color: '#a66bff', group: '功能页' },
  { id: 'roadmap', label: '后续功能', icon: 'bolt', color: '#00c2b2', group: '功能页' },
  { id: 'spec', label: '设计规范', icon: 'grid', color: '#3482ff', group: '设计' },
]

const PAGES = {
  connection: ConnectionScreen,
  settings: SettingsScreen,
  files: FilesScreen,
  clipboard: ClipboardScreen,
  logs: LogsScreen,
  roadmap: RoadmapScreen,
  spec: SpecScreen,
}

const active = ref('connection')
const page = computed(() => PAGES[active.value])
const workspace = ref(null)

function select(id) {
  active.value = id
}

watch(active, () => {
  nextTick(() => {
    if (workspace.value) workspace.value.scrollTop = 0
  })
})
</script>

<template>
  <div class="desktop" :class="{ dark }">
    <div class="window">
      <WindowTitleBar
        :connected="connected"
        :transport="transport"
        :dark="dark"
        @toggle-dark="dark = !dark"
      />
      <div class="shell">
        <SideNav
          :items="NAV"
          :active="active"
          :connected="connected"
          :transport="transport"
          :latency="latency"
          @select="select"
        />
        <main ref="workspace" class="workspace">
          <component
            :is="page"
            :connected="connected"
            :transport="transport"
            @update:connected="connected = $event"
            @update:transport="transport = $event"
            @update:latency="latency = $event"
          />
        </main>
      </div>
    </div>
  </div>
</template>

<style scoped>
.desktop {
  height: 100%;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 22px;
  background:
    radial-gradient(680px 420px at 12% 8%, rgba(52, 130, 255, 0.16), transparent 65%),
    radial-gradient(620px 460px at 88% 92%, rgba(166, 107, 255, 0.13), transparent 68%),
    linear-gradient(135deg, #dfe7f3 0%, #eff3f9 48%, #e6ecf5 100%);
  overflow: hidden;
}
.dark.desktop {
  background:
    radial-gradient(680px 420px at 12% 8%, rgba(52, 130, 255, 0.18), transparent 65%),
    radial-gradient(620px 460px at 88% 92%, rgba(166, 107, 255, 0.12), transparent 68%),
    linear-gradient(135deg, #0c1220 0%, #12151c 55%, #0b0d13 100%);
}

.window {
  width: min(1440px, 96vw);
  height: min(900px, 94vh);
  min-height: 620px;
  background: var(--bg);
  border-radius: var(--r-window);
  box-shadow: var(--shadow-window);
  overflow: hidden;
  display: flex;
  flex-direction: column;
  border: 1px solid rgba(255, 255, 255, 0.28);
}
.dark .window { border-color: rgba(255, 255, 255, 0.08); }

.shell { flex: 1; display: flex; min-height: 0; }
.workspace {
  flex: 1;
  min-width: 0;
  overflow-y: auto;
  background: var(--bg);
}

@media (max-width: 720px) {
  .desktop { padding: 0; }
  .window { width: 100vw; height: 100vh; border-radius: 0; border: none; min-height: 0; }
}
</style>