<script setup>
import { ref } from 'vue'
import MiIcon from '../components/MiIcon.vue'
import AppTopBar from '../components/AppTopBar.vue'

const draft = ref('这是一段要在 PC 端输入的文字…')
</script>

<template>
  <div class="txt">
    <AppTopBar title="文本" state="connected" />
    <div class="mi-page body">
      <!-- 草稿卡 -->
      <div class="mi-card draft-card">
        <textarea v-model="draft" class="draft" rows="4" placeholder="输入要发送的文本"></textarea>
        <div class="draft-meta">
          <span class="t-cap">直注：逐字符键入焦点窗口 · 剪贴板：整段写入 PC</span>
          <span class="t-cap t-mono">{{ draft.length }} 字符</span>
        </div>
      </div>

      <!-- 操作：主操作实心蓝，次级操作描边 -->
      <div class="actions">
        <button class="mi-btn mi-btn-primary mi-btn-lg act">
          <MiIcon name="send" :size="18" />
          直注发送
        </button>
        <button class="mi-btn mi-btn-outline mi-btn-lg act">
          <MiIcon name="clipboard" :size="18" />
          发送到 PC 剪贴板
        </button>
      </div>

      <!-- 使用说明：彩色图标无底 -->
      <div class="mi-card tips">
        <div class="tip">
          <span class="tip-ic" style="color: var(--accent)"><MiIcon name="send" :size="24" /></span>
          <div>
            <div class="tip-t">实时直注</div>
            <div class="tip-s">文本输入组件内输入即同步，回删逐字镜像（TextSyncDiff）</div>
          </div>
        </div>
        <div class="tip">
          <span class="tip-ic" style="color: var(--ok)"><MiIcon name="clipboard" :size="24" /></span>
          <div>
            <div class="tip-t">整段剪贴板</div>
            <div class="tip-s">写入 PC 剪贴板后 Ctrl+V 粘贴，适合长文本</div>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
.txt { flex: 1; display: flex; flex-direction: column; background: var(--bg); }
.body { flex: 1; overflow-y: auto; padding-top: 16px; }

.draft-card { padding: 16px 16px 12px; margin-bottom: 14px; }
.draft {
  width: 100%;
  border: none;
  resize: none;
  outline: none;
  background: var(--card-2);
  border-radius: var(--r-row);
  font-family: inherit;
  font-size: 15px;
  color: var(--text-1);
  padding: 13px 14px;
  line-height: 1.6;
}
.draft-meta {
  display: flex;
  justify-content: space-between;
  align-items: center;
  margin-top: 10px;
}

.actions { display: flex; flex-direction: column; gap: 10px; margin-bottom: 16px; }
.act { width: 100%; }

.tips { padding: 6px 16px; }
.tip { display: flex; gap: 14px; padding: 13px 0; align-items: flex-start; position: relative; }
.tip + .tip::before { content: ""; position: absolute; top: 0; left: 38px; right: 0; height: 1px; background: var(--divider); }
.tip-ic {
  width: 24px;
  display: flex;
  justify-content: center;
  flex: none;
  padding-top: 1px;
}
.tip-t { font-size: 14px; font-weight: 600; }
.tip-s { font-size: 12px; color: var(--text-2); margin-top: 2px; line-height: 1.5; }
</style>