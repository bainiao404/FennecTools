<script setup>
import MiIcon from '../MiIcon.vue'

/* 编辑态底部浮动工具栏（0.19.0 单行语义，MIUI 磨砂胶囊化） */
defineEmits(['action'])
</script>

<template>
  <div class="toolbar">
    <button class="tb" @click="$emit('action', 'add')"><MiIcon name="plus" :size="17" />添加组件</button>
    <i class="sep" />
    <button class="tb" @click="$emit('action', 'prop')">属性</button>
    <button class="tb" @click="$emit('action', 'saveas')">另存为</button>
    <button class="tb" @click="$emit('action', 'cancel')">取消</button>
    <button class="tb save" @click="$emit('action', 'save')"><MiIcon name="check" :size="16" />保存</button>
  </div>
</template>

<style scoped>
.toolbar {
  display: flex;
  align-items: center;
  gap: 4px;
  padding: 7px 10px;
  border-radius: var(--r-pill);
  background: rgba(28, 29, 34, 0.78);
  border: 1px solid rgba(255, 255, 255, 0.08);
  backdrop-filter: blur(16px);
  -webkit-backdrop-filter: blur(16px);
  box-shadow: 0 8px 24px rgba(0, 0, 0, 0.4);
}
.tb {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  border: none;
  background: transparent;
  color: rgba(255, 255, 255, 0.82);
  font-family: inherit;
  font-size: 13px;
  font-weight: 600;
  padding: 9px 14px;
  border-radius: var(--r-pill);
  cursor: pointer;
}
.tb:active { background: rgba(255, 255, 255, 0.1); }
.tb.save {
  background: var(--accent);
  color: #fff;
  margin-left: 4px;
}
.sep { width: 1px; height: 18px; background: rgba(255, 255, 255, 0.12); margin: 0 4px; }
</style>
