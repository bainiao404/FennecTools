<script setup>
/* 页点指示器（0.27.0 语义）：底部悬浮磨砂 pill + 编辑态加页 */
defineProps({
  pages: { type: Number, default: 3 },
  current: { type: Number, default: 1 },
  editing: { type: Boolean, default: false },
})
</script>

<template>
  <div class="pill">
    <i
      v-for="p in pages"
      :key="p"
      class="dot"
      :class="{ on: p === current }"
    />
    <button v-if="editing" class="add" type="button" aria-label="添加页">＋</button>
  </div>
</template>

<style scoped>
.pill {
  display: inline-flex;
  align-items: center;
  gap: 9px;
  padding: 8px 14px;
  border-radius: var(--r-pill);
  background: rgba(28, 29, 34, 0.6);
  backdrop-filter: blur(12px);
  -webkit-backdrop-filter: blur(12px);
  box-shadow: 0 2px 10px rgba(0, 0, 0, 0.3);
}
.dot {
  width: 6px;
  height: 6px;
  border-radius: 50%;
  background: rgba(255, 255, 255, 0.55);
  transition: all 0.2s;
}
.dot.on {
  width: 8px;
  height: 8px;
  background: var(--accent);
  box-shadow: 0 0 6px var(--accent-tint-strong);
}
.add {
  border: none;
  background: transparent;
  color: rgba(255, 255, 255, 0.75);
  font-size: 13px;
  padding: 0 1px;
  cursor: pointer;
  line-height: 1;
}
</style>
