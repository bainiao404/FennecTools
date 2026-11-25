<script setup>
import MiIcon from '../MiIcon.vue'

/* 画布快捷键按钮（MIUI 化）：深色玻璃面 + 语义图标 + 胶囊/方角两形 */
defineProps({
  label: { type: String, required: true },
  icon: { type: String, default: '' },
  shape: { type: String, default: 'capsule' }, /* capsule | square */
  wide: { type: Boolean, default: false },
  selected: { type: Boolean, default: false },
})
</script>

<template>
  <button
    class="cbtn"
    :class="[shape, { wide, selected }]"
    type="button"
  >
    <span v-if="icon" class="ic"><MiIcon :name="icon" :size="17" /></span>
    <span class="lb">{{ label }}</span>
    <template v-if="selected">
      <i class="handle" />
    </template>
  </button>
</template>

<style scoped>
.cbtn {
  position: relative;
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 7px;
  border: 1px solid rgba(255, 255, 255, 0.09);
  background: linear-gradient(180deg, rgba(255, 255, 255, 0.075), rgba(255, 255, 255, 0.035));
  color: var(--canvas-text);
  font-family: inherit;
  font-size: 13px;
  font-weight: 600;
  height: 44px;
  padding: 0 18px;
  cursor: pointer;
  backdrop-filter: blur(6px);
  -webkit-backdrop-filter: blur(6px);
  box-shadow: 0 2px 8px rgba(0, 0, 0, 0.28);
}
.cbtn.capsule { border-radius: var(--r-pill); }
.cbtn.square { border-radius: 12px; }
.cbtn.wide { width: 100%; }
.cbtn:active { filter: brightness(1.2); }

.ic {
  display: flex;
  color: var(--accent);
}
.selected { border-color: var(--accent); }
.selected::before {
  content: "";
  position: absolute;
  inset: -7px;
  border: 1.6px dashed var(--accent);
  border-radius: inherit;
  pointer-events: none;
}
.handle {
  position: absolute;
  right: -11px;
  bottom: -11px;
  width: 16px;
  height: 16px;
  border-radius: 50%;
  background: #fff;
  border: 2.5px solid var(--accent);
  box-shadow: 0 2px 6px rgba(0, 0, 0, 0.4);
  z-index: 2;
}
</style>
