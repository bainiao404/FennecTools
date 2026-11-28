<script setup>
defineProps({ modelValue: { type: Boolean, default: false } })
defineEmits(['update:modelValue'])
</script>

<template>
  <button
    class="mi-switch"
    :class="{ on: modelValue }"
    type="button"
    :aria-pressed="modelValue"
    @click="$emit('update:modelValue', !modelValue)"
  >
    <span class="knob" />
  </button>
</template>

<style scoped>
.mi-switch {
  position: relative;
  width: 46px;
  height: 28px;
  border: none;
  border-radius: var(--r-pill);
  background: var(--track);
  cursor: pointer;
  transition: background 0.2s;
  flex: none;
  padding: 0;
}
.mi-switch.on { background: var(--accent); }
.knob {
  position: absolute;
  top: 3px;
  left: 3px;
  width: 22px;
  height: 22px;
  border-radius: 50%;
  background: #fff;
  box-shadow: 0 1px 3px rgba(0, 0, 0, 0.25);
  transition: transform 0.2s cubic-bezier(0.34, 1.4, 0.64, 1);
}
.mi-switch.on .knob { transform: translateX(18px); }
</style>
