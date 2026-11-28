<script setup>
import { computed } from 'vue'

const props = defineProps({
  modelValue: { type: Number, default: 0 },
  min: { type: Number, default: 0 },
  max: { type: Number, default: 100 },
  step: { type: Number, default: 1 },
})

defineEmits(['update:modelValue'])

const fill = computed(() => {
  const pct = ((props.modelValue - props.min) / (props.max - props.min)) * 100
  return `${Math.min(100, Math.max(0, pct))}%`
})
</script>

<template>
  <input
    class="mi-slider"
    type="range"
    :min="min"
    :max="max"
    :step="step"
    :value="modelValue"
    :style="{ '--fill': fill }"
    @input="$emit('update:modelValue', Number($event.target.value))"
  />
</template>

<style scoped>
.mi-slider {
  -webkit-appearance: none;
  appearance: none;
  width: 100%;
  height: 4px;
  border-radius: var(--r-pill);
  background: linear-gradient(to right, var(--accent) var(--fill), var(--track) var(--fill));
  outline: none;
  cursor: pointer;
}
.mi-slider::-webkit-slider-thumb {
  -webkit-appearance: none;
  width: 18px;
  height: 18px;
  border-radius: 50%;
  background: #fff;
  box-shadow: 0 0 0 1.5px var(--accent), 0 2px 6px rgba(0, 0, 0, 0.22);
  transition: transform 0.12s;
}
.mi-slider::-webkit-slider-thumb:hover { transform: scale(1.12); }
</style>
