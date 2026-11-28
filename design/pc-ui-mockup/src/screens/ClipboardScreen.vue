<script setup>
import { reactive } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import MiSwitch from '../components/MiSwitch.vue'
import PageHeader from '../components/PageHeader.vue'

const s = reactive({
  textSync: true,
  imageSync: true,
  pushOnConnect: true,
  imageLimit: '2048',
})

const RECORDS = [
  { time: '14:32:10', type: '文本', tone: 'accent', icon: 'text', text: 'https://github.com/bainiao404/SimpleTouch', status: '已推送', ok: true },
  { time: '14:27:44', type: '图片', tone: 'warn', icon: 'image', text: '截图_2026-11-27.png · 1.8 MB', status: '已推送', ok: true },
  { time: '14:18:02', type: '文本', tone: 'accent', icon: 'text', text: 'ssh bainiao@192.168.98.12 -p 2222', status: '已推送', ok: true },
  { time: '14:05:31', type: '图片', tone: 'warn', icon: 'image', text: 'design-final-v3.png · 4.6 MB', status: '超出上限', ok: false },
  { time: '13:58:19', type: '文本', tone: 'accent', icon: 'text', text: '会议纪要：下周一 10:00 评审会…', status: '已推送', ok: true },
]
</script>

<template>
  <div class="page-body">
    <PageHeader
      title="剪贴板"
      subtitle="PC ↔ 手机文本/图片同步；手机历史条目可点按直接粘贴到 PC 光标处。"
    >
      <template #actions>
        <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button"><MiIcon name="trash" :size="15" />清空记录</button>
        <button class="mi-btn mi-btn-primary" type="button"><MiIcon name="send" :size="16" />立即推送</button>
      </template>
    </PageHeader>

    <div class="grid-2">
      <div class="stack">
        <!-- 当前剪贴板 -->
        <section class="mi-card">
          <div class="card-head">
            <div class="title">当前剪贴板</div>
            <span class="mi-tag accent"><MiIcon name="text" :size="11" />文本</span>
          </div>
          <div class="preview">
            <div class="quote">“</div>
            <div class="preview-text t-mono">https://github.com/bainiao404/SimpleTouch<br />本地分支 main · 协议 v1.12 · PC 0.39.0</div>
          </div>
          <div class="preview-foot">
            <span class="t-cap">2 行 · 148 字符 · 14:32:10 捕获</span>
            <div class="foot-acts">
              <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button"><MiIcon name="copy" :size="14" />复制</button>
              <button class="mi-btn mi-btn-outline mi-btn-sm" type="button">推送到手机</button>
            </div>
          </div>
        </section>

        <!-- 同步设置 -->
        <section class="mi-card">
          <div class="card-head"><div class="title">同步设置</div></div>
          <div class="mi-row">
            <div class="mi-row-icon" style="color: var(--accent)"><MiIcon name="text" :size="22" /></div>
            <div class="mi-row-main">
              <div class="mi-row-title">文本同步</div>
              <div class="mi-row-sub">PC 复制文本 → 手机剪贴板历史</div>
            </div>
            <MiSwitch v-model="s.textSync" />
          </div>
          <div class="mi-row">
            <div class="mi-row-icon" style="color: var(--warn)"><MiIcon name="image" :size="22" /></div>
            <div class="mi-row-main">
              <div class="mi-row-title">图片同步</div>
              <div class="mi-row-sub">PC 复制图片 → PNG → 手机历史</div>
            </div>
            <MiSwitch v-model="s.imageSync" />
          </div>
          <div class="mi-row">
            <div class="mi-row-icon" style="color: var(--ok)"><MiIcon name="download" :size="22" /></div>
            <div class="mi-row-main">
              <div class="mi-row-title">连接时补推当前剪贴板</div>
              <div class="mi-row-sub">一连上就能在手机端粘贴</div>
            </div>
            <MiSwitch v-model="s.pushOnConnect" />
          </div>
          <div class="mi-row">
            <div class="mi-row-icon" style="color: var(--text-3)"><MiIcon name="image" :size="22" /></div>
            <div class="mi-row-main">
              <div class="mi-row-title">图片上限</div>
              <div class="mi-row-sub">超出上限的图片跳过（协议硬上限 4 MB）</div>
            </div>
            <select v-model="s.imageLimit" class="mi-select inline">
              <option value="512">512 KB</option>
              <option value="1024">1 MB</option>
              <option value="2048">2 MB</option>
              <option value="4096">4 MB</option>
            </select>
          </div>
        </section>

        <!-- 状态 -->
        <section class="mi-card status-card">
          <div class="status-main">
            <span class="status-dot ok" />
            <div>
              <div class="status-title">剪贴板端口监听中</div>
              <div class="status-sub">WM_CLIPBOARDUPDATE 事件驱动 · 本会话已捕获 12 条</div>
            </div>
          </div>
          <div class="status-stats">
            <div><b>9</b><span>文本</span></div>
            <div><b>3</b><span>图片</span></div>
            <div><b>0</b><span>失败</span></div>
          </div>
        </section>
      </div>

      <!-- 记录 -->
      <section class="mi-card records">
        <div class="card-head">
          <div class="title">推送记录</div>
          <span class="t-cap">最近 50 条 · 不落盘</span>
        </div>
        <div class="rec-list">
          <div v-for="r in RECORDS" :key="r.time" class="rec">
            <div class="rec-ic" :class="r.tone"><MiIcon :name="r.icon" :size="16" /></div>
            <div class="rec-main">
              <div class="rec-text">{{ r.text }}</div>
              <div class="rec-meta">
                <span class="mi-tag" :class="r.tone">{{ r.type }}</span>
                <span>{{ r.time }}</span>
                <span class="rec-status" :class="{ bad: !r.ok }">{{ r.status }}</span>
              </div>
            </div>
            <button class="rec-more" type="button" title="更多"><MiIcon name="more" :size="15" /></button>
          </div>
        </div>
        <div class="records-foot">
          <span class="t-cap">点按记录可复制到 PC 剪贴板；手机端点按历史条目则直接粘贴到光标处。</span>
          <button class="mi-btn mi-btn-ghost mi-btn-sm" type="button">查看全部</button>
        </div>
      </section>
    </div>
  </div>
</template>

<style scoped>
.preview {
  position: relative;
  margin: 0 18px;
  padding: 16px 18px 16px 34px;
  border-radius: 14px;
  background: var(--card-2);
  min-height: 96px;
}
.quote {
  position: absolute;
  left: 12px;
  top: 6px;
  font-size: 34px;
  font-weight: 700;
  color: var(--accent-tint-strong);
  line-height: 1;
}
.preview-text { font-size: 12px; line-height: 1.8; color: var(--text-1); word-break: break-all; }
.preview-foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  padding: 10px 18px 15px;
}
.foot-acts { display: flex; gap: 6px; }

.mi-select.inline {
  width: auto;
  min-width: 96px;
  padding: 7px 30px 7px 10px;
  font-size: 12px;
}

.status-card { display: flex; align-items: center; gap: 16px; padding: 15px 18px; }
.status-main { display: flex; align-items: center; gap: 12px; flex: 1; }
.status-title { font-size: 12.5px; font-weight: 600; }
.status-sub { font-size: 10.5px; color: var(--text-3); margin-top: 3px; }
.status-stats { display: flex; gap: 18px; }
.status-stats div { display: flex; flex-direction: column; align-items: center; gap: 2px; }
.status-stats b { font-size: 15px; }
.status-stats span { font-size: 10px; color: var(--text-3); }

.records { display: flex; flex-direction: column; min-height: 100%; }
.rec-list { flex: 1; padding: 0 8px; }
.rec {
  display: flex;
  align-items: center;
  gap: 11px;
  padding: 11px 10px;
  border-radius: 12px;
}
.rec:hover { background: var(--card-2); }
.rec + .rec { border-top: 1px solid var(--divider); }
.rec-ic {
  width: 34px;
  height: 34px;
  border-radius: 10px;
  display: flex;
  align-items: center;
  justify-content: center;
  flex: none;
}
.rec-ic.accent { color: var(--accent); }
.rec-ic.warn { color: var(--warn); }
.rec-main { flex: 1; min-width: 0; }
.rec-text { font-size: 12.5px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.rec-meta { display: flex; align-items: center; gap: 8px; font-size: 10.5px; color: var(--text-3); margin-top: 5px; }
.rec-status { color: var(--ok); font-weight: 600; }
.rec-status.bad { color: var(--danger); }
.rec-more {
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
.rec-more:hover { background: var(--card-2); color: var(--text-1); }
.records-foot {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  border-top: 1px solid var(--divider);
  padding: 10px 14px 12px;
}
</style>