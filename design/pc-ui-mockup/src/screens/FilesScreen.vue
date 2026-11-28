<script setup>
import { reactive } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import MiSwitch from '../components/MiSwitch.vue'
import PageHeader from '../components/PageHeader.vue'

const state = reactive({
  allowExec: false,
  progress: 64,
  receiving: true,
})

const FOLDERS = [
  { name: '项目资料', path: 'D:\\Work\\SimpleTouch\\docs', size: '128 个文件', tone: 'accent' },
  { name: '设计稿', path: 'D:\\Design\\SimpleTouch', size: '36 个文件', tone: 'ok' },
  { name: '临时交换', path: 'D:\\Share\\Temp', size: '7 个文件', tone: 'warn' },
]

const HISTORY = [
  { time: '14:32', dir: '收', name: '会议录音.m4a', size: '8.2 MB', status: '成功', tone: 'ok' },
  { time: '14:29', dir: '发', name: '设计稿_v3.pdf', size: '12.4 MB', status: '传输中 64%', tone: 'accent' },
  { time: '14:18', dir: '发', name: 'SimpleTouch-0.39.0.zip', size: '12.6 MB', status: '成功', tone: 'ok' },
  { time: '13:55', dir: '收', name: '截图_2026-11-27.png', size: '1.8 MB', status: '成功', tone: 'ok' },
  { time: '13:40', dir: '发', name: 'report-final.docx', size: '640 KB', status: '已取消', tone: 'danger' },
]
</script>

<template>
  <div class="page-body">
    <PageHeader
      title="文件"
      subtitle="PC → 手机发送、共享文件夹映射与互传历史；所有传输均带 SHA-256 校验。"
    >
      <template #actions>
        <button class="mi-btn mi-btn-ghost-danger mi-btn-sm" type="button" :disabled="!state.receiving">取消传输</button>
        <button class="mi-btn mi-btn-primary" type="button"><MiIcon name="send" :size="16" />发送文件…</button>
      </template>
    </PageHeader>

    <div class="grid-2">
      <div class="stack">
        <!-- 发送区 -->
        <section class="mi-card drop-card">
          <div class="drop-zone">
            <div class="drop-ic"><MiIcon name="file-plus" :size="30" /></div>
            <div class="drop-title">拖放文件到此处</div>
            <div class="drop-sub">或点击选择文件 · 大文件分帧 · SHA-256 校验 · 中断自动清理 .stpart</div>
            <button class="mi-btn mi-btn-outline mi-btn-sm" type="button">选择文件…</button>
          </div>
        </section>

        <!-- 当前传输 -->
        <section class="mi-card transfer">
          <div class="card-head">
            <div class="title">正在传输</div>
            <span class="mi-tag accent">64%</span>
          </div>
          <div class="file-line">
            <div class="file-ic"><MiIcon name="doc" :size="22" /></div>
            <div class="file-main">
              <div class="file-name">设计稿_v3.pdf</div>
              <div class="file-meta">12.4 MB · 局域网 5.2 MiB/s · 剩余约 1 s</div>
            </div>
            <button class="mi-btn mi-btn-ghost-danger mi-btn-sm" type="button">取消</button>
          </div>
          <div class="progress">
            <div class="bar" :style="{ width: state.progress + '%' }" />
          </div>
          <div class="progress-foot">
            <span>已传输 7.9 MB / 12.4 MB</span>
            <span class="t-mono">SHA-256 预校验完成</span>
          </div>
        </section>

        <!-- 互传历史 -->
        <section class="mi-card">
          <div class="card-head">
            <div class="title">互传历史</div>
            <div class="history-actions">
              <button class="mi-chip" :class="{ on: true }" type="button">全部</button>
              <button class="mi-chip" type="button">发送</button>
              <button class="mi-chip" type="button">接收</button>
            </div>
          </div>
          <div class="table">
            <div class="tr th">
              <span>时间</span><span>方向</span><span>文件</span><span>大小</span><span>结果</span>
            </div>
            <div v-for="h in HISTORY" :key="h.time + h.name" class="tr">
              <span class="t-mono dim">{{ h.time }}</span>
              <span><span class="dir" :class="{ recv: h.dir === '收' }">{{ h.dir }}</span></span>
              <span class="file-cell">{{ h.name }}</span>
              <span class="t-mono dim">{{ h.size }}</span>
              <span><span class="mi-tag" :class="h.tone">{{ h.status }}</span></span>
            </div>
          </div>
        </section>
      </div>

      <div class="stack">
        <!-- 共享文件夹 -->
        <section class="mi-card">
          <div class="card-head">
            <div class="title">共享文件夹</div>
            <button class="mi-btn mi-btn-tint mi-btn-sm" type="button"><MiIcon name="plus" :size="14" />添加</button>
          </div>
          <div class="share-hint">
            <MiIcon name="info" :size="13" />
            只保存在 PC；手机端可浏览、在 PC 打开、下载与预览，最多 8 个。
          </div>
          <div class="folder-list">
            <div v-for="f in FOLDERS" :key="f.path" class="folder-row">
              <div class="folder-ic" :class="f.tone"><MiIcon name="folder" :size="19" /></div>
              <div class="folder-main">
                <div class="folder-name">{{ f.name }}</div>
                <div class="folder-path t-mono">{{ f.path }}</div>
              </div>
              <div class="folder-meta">
                <span class="mi-tag">只读</span>
                <span class="t-cap">{{ f.size }}</span>
              </div>
              <button class="mini-btn" type="button" title="更多"><MiIcon name="more" :size="16" /></button>
            </div>
          </div>
          <div class="folder-actions">
            <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button"><MiIcon name="folder-open" :size="14" />打开</button>
            <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button">重命名</button>
            <button class="mi-btn mi-btn-ghost-danger mi-btn-sm" type="button">移除</button>
            <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button" style="margin-left: auto">刷新</button>
          </div>
          <div class="exec-row">
            <div>
              <div class="exec-title">允许手机打开可执行/脚本文件</div>
              <div class="exec-sub">风险等同在 PC 上双击运行，默认关闭</div>
            </div>
            <MiSwitch v-model="state.allowExec" />
          </div>
        </section>

        <!-- 保存目录 -->
        <section class="mi-card save-card">
          <div class="save-ic"><MiIcon name="download" :size="20" /></div>
          <div class="save-main">
            <div class="save-title">接收保存目录</div>
            <div class="save-path t-mono">D:\Downloads\SimpleTouch</div>
          </div>
          <button class="mi-btn mi-btn-outline mi-btn-sm" type="button">更改…</button>
        </section>

        <!-- 会话统计 -->
        <section class="mi-card stats">
          <div class="stat"><span class="s-label">本次会话</span><b>3 个文件</b></div>
          <div class="stat"><span class="s-label">累计传输</span><b>18.6 MB</b></div>
          <div class="stat"><span class="s-label">平均速率</span><b>4.8 MiB/s</b></div>
        </section>
      </div>
    </div>
  </div>
</template>

<style scoped>
.drop-card { padding: 16px; }
.drop-zone {
  border: 1.5px dashed var(--track);
  border-radius: 15px;
  background: var(--card-2);
  padding: 26px 18px;
  text-align: center;
  transition: border-color 0.15s, background 0.15s;
}
.drop-zone:hover { border-color: var(--accent); background: var(--accent-tint); }
.drop-ic {
  width: 54px;
  height: 54px;
  margin: 0 auto 12px;
  color: var(--accent);
  display: flex;
  align-items: center;
  justify-content: center;
}
.drop-title { font-size: 15px; font-weight: 600; }
.drop-sub { font-size: 11.5px; color: var(--text-2); margin: 5px 0 13px; }

.file-line { display: flex; align-items: center; gap: 12px; padding: 2px 18px 14px; }
.file-ic {
  width: 42px;
  height: 42px;
  border-radius: 12px;
  background: transparent;
  color: var(--warn);
  display: flex;
  align-items: center;
  justify-content: center;
}
.file-main { flex: 1; min-width: 0; }
.file-name { font-size: 14px; font-weight: 600; }
.file-meta { font-size: 11.5px; color: var(--text-2); margin-top: 3px; }
.progress { height: 7px; margin: 0 18px; border-radius: 999px; background: var(--card-2); overflow: hidden; }
.bar { height: 100%; border-radius: 999px; background: linear-gradient(90deg, var(--accent), #6aa6ff); transition: width 0.4s; }
.progress-foot {
  display: flex;
  justify-content: space-between;
  padding: 8px 18px 16px;
  font-size: 11px;
  color: var(--text-3);
}

.history-actions { display: flex; gap: 5px; }
.history-actions .mi-chip { padding: 5px 10px; font-size: 11px; }
.table { padding: 2px 8px 10px; }
.tr {
  display: grid;
  grid-template-columns: 58px 38px minmax(0, 1fr) 74px 92px;
  gap: 10px;
  align-items: center;
  padding: 9px 10px;
  font-size: 12px;
  border-radius: 10px;
}
.tr.th { font-size: 10.5px; color: var(--text-3); font-weight: 600; padding-top: 4px; padding-bottom: 6px; }
.tr:not(.th):hover { background: var(--card-2); }
.tr + .tr:not(.th) { border-top: 1px solid var(--divider); }
.dim { color: var(--text-3); }
.file-cell { overflow: hidden; white-space: nowrap; text-overflow: ellipsis; }
.dir {
  display: inline-flex;
  width: 20px;
  height: 20px;
  border-radius: 6px;
  color: var(--accent);
  font-size: 10px;
  font-weight: 700;
  align-items: center;
  justify-content: center;
}
.dir.recv { color: var(--ok); }

.share-hint {
  display: flex;
  gap: 7px;
  padding: 0 18px 12px;
  font-size: 11px;
  color: var(--text-3);
  line-height: 1.5;
}
.folder-list { padding: 0 8px; }
.folder-row {
  display: flex;
  align-items: center;
  gap: 11px;
  padding: 9px 10px;
  border-radius: 12px;
}
.folder-row:hover { background: var(--card-2); }
.folder-row + .folder-row { border-top: 1px solid var(--divider); }
.folder-ic {
  width: 36px;
  height: 36px;
  border-radius: 11px;
  display: flex;
  align-items: center;
  justify-content: center;
  flex: none;
}
.folder-ic.accent { color: var(--accent); }
.folder-ic.ok { color: var(--ok); }
.folder-ic.warn { color: var(--warn); }
.folder-main { flex: 1; min-width: 0; }
.folder-name { font-size: 12.5px; font-weight: 600; }
.folder-path { font-size: 10px; color: var(--text-3); margin-top: 2px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.folder-meta { display: flex; align-items: center; gap: 7px; flex: none; }
.mini-btn {
  width: 26px;
  height: 26px;
  border: none;
  border-radius: 8px;
  background: transparent;
  color: var(--text-3);
  display: flex;
  align-items: center;
  justify-content: center;
}
.mini-btn:hover { background: var(--card-2); color: var(--text-1); }
.folder-actions { display: flex; gap: 4px; padding: 8px 14px 10px; }
.exec-row {
  display: flex;
  align-items: center;
  gap: 14px;
  border-top: 1px solid var(--divider);
  padding: 12px 18px 15px;
}
.exec-title { font-size: 12px; font-weight: 500; }
.exec-sub { font-size: 10.5px; color: var(--text-3); margin-top: 2px; }
.exec-row > div:first-child { flex: 1; }

.save-card { display: flex; align-items: center; gap: 12px; padding: 14px 16px; }
.save-ic {
  width: 34px;
  height: 34px;
  color: var(--accent);
  display: flex;
  align-items: center;
  justify-content: center;
}
.save-main { flex: 1; min-width: 0; }
.save-title { font-size: 12.5px; font-weight: 600; }
.save-path { font-size: 10.5px; color: var(--text-3); margin-top: 3px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }

.stats { display: grid; grid-template-columns: repeat(3, 1fr); padding: 14px; gap: 8px; }
.stat { display: flex; flex-direction: column; gap: 4px; }
.stat + .stat { border-left: 1px solid var(--divider); padding-left: 14px; }
.s-label { font-size: 10.5px; color: var(--text-3); }
.stat b { font-size: 14px; font-weight: 700; }
</style>