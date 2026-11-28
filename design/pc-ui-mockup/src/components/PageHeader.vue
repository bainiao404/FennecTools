<script setup>
defineProps({
  title: { type: String, required: true },
  subtitle: { type: String, default: '' },
})
</script>

<template>
  <div class="page-head">
    <div class="left">
      <h1 class="t-page">{{ title }}</h1>
      <p v-if="subtitle" class="sub">{{ subtitle }}</p>
    </div>
    <div class="right">
      <slot name="actions" />
    </div>
  </div>
</template>

<style scoped>
.page-head {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: 18px;
  padding: 4px 2px 18px;
}
.sub { font-size: 12.5px; color: var(--text-2); margin-top: 5px; line-height: 1.5; }
.right { display: flex; align-items: center; gap: 8px; flex: none; }
@media (max-width: 800px) {
  .page-head { align-items: flex-start; flex-direction: column; }
}
</style>