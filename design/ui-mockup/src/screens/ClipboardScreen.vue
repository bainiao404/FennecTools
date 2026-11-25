<script setup>
import { computed, ref } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import AppTopBar from '../components/AppTopBar.vue'

/* 剪贴板页（0.30/0.31 语义）
   布局：活动进度条 → 分组标题+清空 → 筛选 chips → 单卡历史列表 → 一次性操作说明
   点按=快捷粘贴到 PC · 长按=复制/存相册/删除 */

const filter = ref('all')

const KIND = {
  text: { icon: 'text', color: '#a66bff', label: '文本' },
  link: { icon: 'link', color: '#3482ff', label: '链接' },
  image: { icon: 'image', color: '#ff9500', label: '图片' },
}

const ITEMS = [
  {
    kind: 'text',
    text: 'SimpleTouch 已更新至 0.31.0，本次新增手机快捷粘贴到 PC 功能，支持文本与图片…',
    meta: '128 字符 · 14:32',
    latest: true,
  },
  {
    kind: 'image',
    name: 'IMG_2031.png',
    tone: 'linear-gradient(135deg, #5b8def, #8fd0f5 55%, #f7d78a)',
    meta: '1920 × 1080 · 356 KB · 14:20',
  },
  {
    kind: 'link',
    text: '会议纪要_1124.md',
    meta: '链接 · 14:02',
  },
  {
    kind: 'text',
    text: '修复要点：托管 IStream.Write 直接崩进程 → 改 HGLOBAL 拷入 + CreateStreamOnHGlobal',
    meta: '86 字符 · 13:44',
  },
  {
    kind: 'image',
    name: '截图_2317.jpg',
    tone: 'linear-gradient(135deg, #a66bff, #ff9ec4 60%, #ffd166)',
    meta: '1080 × 2400 · 1.2 MB · 13:20',
  },
]

const COUNTS = { all: 12, text: 9, image: 3 }

const FILTERS = [
  { id: 'all', label: '全部' },
  { id: 'text', label: '文本' },
  { id: 'image', label: '图片' },
]

const shown = computed(() => {
  if (filter.value === 'all') return ITEMS
  if (filter.value === 'image') return ITEMS.filter((i) => i.kind === 'image')
  return ITEMS.filter((i) => i.kind !== 'image')
})

/* 接收进度（接收图片；快捷粘贴进度同形态） */
const RECEIVING = { name: '截图_2317.jpg', pct: 64 }
</script>

<template>
  <div class="clip">
    <AppTopBar title="剪贴板" state="connected" />
    <div class="mi-page body">
      <!-- 活动进度：紧凑单行 + 底部进度条 -->
      <div class="mi-card active">
        <div class="act-head">
          <span class="act-ic" style="color: var(--accent)"><MiIcon name="download" :size="22" /></span>
          <div class="act-main">
            <div class="act-title">正在接收 {{ RECEIVING.name }}</div>
            <div class="act-sub">来自 PC · 完成后自动入库</div>
          </div>
          <span class="act-pct t-mono">{{ RECEIVING.pct }}%</span>
          <button class="mi-btn mi-btn-ghost-danger mi-btn-sm">取消</button>
        </div>
        <div class="prog"><i :style="{ width: RECEIVING.pct + '%' }" /></div>
      </div>

      <!-- 分组标题 + 清空 -->
      <div class="list-head">
        <div class="head-main">
          <span class="head-title">剪贴板历史</span>
          <span class="t-cap">{{ COUNTS.all }} 条 · 最多保留 50 条</span>
        </div>
        <button class="mi-btn mi-btn-ghost-danger mi-btn-sm">
          <MiIcon name="trash" :size="15" />
          清空
        </button>
      </div>

      <!-- 类型筛选 -->
      <div class="filters">
        <button
          v-for="f in FILTERS"
          :key="f.id"
          class="mi-chip"
          :class="{ on: filter === f.id }"
          @click="filter = f.id"
        >
          {{ f.label }}
          <span class="fc">{{ COUNTS[f.id] }}</span>
        </button>
      </div>

      <!-- 历史列表：单卡 + 分隔线 -->
      <div class="mi-card list">
        <div v-for="(it, i) in shown" :key="i" class="row">
          <div class="thumb">
            <div
              v-if="it.kind === 'image'"
              class="thumb-img"
              :style="{ background: it.tone }"
            >
              <MiIcon name="image" :size="17" />
            </div>
            <MiIcon
              v-else
              :name="KIND[it.kind].icon"
              :size="25"
              :style="{ color: KIND[it.kind].color }"
            />
          </div>

          <div class="row-main">
            <div class="row-text" :class="{ link: it.kind === 'link' }">
              {{ it.text || it.name }}
            </div>
            <div class="row-meta">
              <span>{{ it.meta }}</span>
              <span v-if="it.latest" class="mi-tag new">最新</span>
            </div>
          </div>
        </div>

        <div v-if="!shown.length" class="empty">
          <div class="t-sub">该分类暂无记录</div>
          <div class="t-cap">PC 复制后会自动出现在这里</div>
        </div>
      </div>

      <!-- 一次性操作说明（不再逐条重复） -->
      <div class="hint-row">
        <span class="hint-ic"><MiIcon name="paste" :size="15" /></span>
        点按 = 粘贴到 PC 光标处 · 长按 = 更多操作
      </div>
    </div>
  </div>
</template>

<style scoped>
.clip { flex: 1; display: flex; flex-direction: column; background: var(--bg); }
.body { flex: 1; overflow-y: auto; padding-top: 14px; }

/* ---------- 活动进度 ---------- */
.active { padding: 12px 16px; margin-bottom: 16px; }
.act-head { display: flex; align-items: center; gap: 12px; padding-bottom: 11px; }
.act-ic { display: flex; flex: none; }
.act-main { flex: 1; min-width: 0; }
.act-title {
  font-size: 13.5px;
  font-weight: 600;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}
.act-sub { font-size: 11.5px; color: var(--text-2); margin-top: 2px; }
.act-pct { font-size: 12.5px; font-weight: 600; color: var(--accent); flex: none; }
.prog { height: 4px; background: var(--track); border-radius: var(--r-pill); overflow: hidden; }
.prog i {
  display: block;
  height: 100%;
  background: var(--accent);
  border-radius: inherit;
  transition: width 0.3s;
}

/* ---------- 分组标题 ---------- */
.list-head {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  padding: 0 4px 10px;
}
.head-main { display: flex; flex-direction: column; gap: 3px; }
.head-title { font-size: 16px; font-weight: 600; }

/* ---------- 筛选 ---------- */
.filters { display: flex; gap: 8px; padding: 0 2px 12px; }
.fc { font-size: 11px; opacity: 0.65; font-variant-numeric: tabular-nums; }

/* ---------- 历史列表 ---------- */
.list { overflow: hidden; }
.row {
  display: flex;
  align-items: center;
  gap: 12px;
  padding: 11px 16px;
  min-height: 78px;
  position: relative;
  cursor: pointer;
  transition: background 0.12s;
}
.row:active { background: var(--card-2); }
.row + .row::before {
  content: "";
  position: absolute;
  top: 0;
  left: 84px;
  right: 16px;
  height: 1px;
  background: var(--divider);
}

.thumb {
  width: 56px;
  height: 56px;
  display: flex;
  align-items: center;
  justify-content: center;
  flex: none;
}
.thumb-img {
  width: 56px;
  height: 56px;
  border-radius: var(--r-inner);
  display: flex;
  align-items: center;
  justify-content: center;
  color: rgba(255, 255, 255, 0.85);
  box-shadow: inset 0 0 0 1px rgba(0, 0, 0, 0.06);
}

.row-main { flex: 1; min-width: 0; }
.row-text {
  font-size: 14px;
  line-height: 1.5;
  color: var(--text-1);
  display: -webkit-box;
  -webkit-line-clamp: 2;
  -webkit-box-orient: vertical;
  overflow: hidden;
}
.row-text.link { color: var(--accent); }
.row-meta {
  display: flex;
  align-items: center;
  gap: 7px;
  font-size: 11.5px;
  color: var(--text-3);
  margin-top: 4px;
}

.mi-tag.new { background: var(--accent-tint); color: var(--accent); }

.empty { padding: 34px 16px; text-align: center; display: flex; flex-direction: column; gap: 5px; }

/* ---------- 操作说明 ---------- */
.hint-row {
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  padding: 14px 4px 2px;
  font-size: 11.5px;
  color: var(--text-3);
}
.hint-ic { display: flex; }
</style>