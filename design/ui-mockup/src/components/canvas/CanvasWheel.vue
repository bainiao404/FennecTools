<script setup>
import { computed } from 'vue'

/* 画布滚轮组件（仿真刻度拨轮）
   - 机身：圆柱光照渐变 + 内凹凹槽
   - 刻度：沿长轴等距，靠中心更长更亮、向两端衰减并淡出
   - 读数线（0.13.1「中央指示线」语义）：正中一根刻度替身为强调色、加长加亮，
     而不是贯穿全高的竖线（避免切断刻度、抢占视线）
   - 朝向：vertical / horizontal 原生支持
   props.width/height 语义固定为「屏幕宽/高」，orient 只决定滚动轴 */

const props = defineProps({
  width: { type: Number, default: 44 },
  height: { type: Number, default: 150 },
  orient: { type: String, default: 'vertical' }, /* vertical | horizontal */
  selected: { type: Boolean, default: false },
})

const hz = computed(() => props.orient === 'horizontal')
const long = computed(() => (hz.value ? props.width : props.height))
const short = computed(() => (hz.value ? props.height : props.width))

const STEP = 8

const ticks = computed(() => {
  const L = long.value
  const S = short.value
  if (S < 12 || L < 24) return []
  const n = Math.max(2, Math.floor(L / STEP))

  /* 最靠近中心的刻度 = 读数线位置 */
  let centerIdx = 0
  let best = Infinity
  for (let i = 0; i < n; i++) {
    const dd = Math.abs((i + 0.5) * (L / n) - L / 2)
    if (dd < best) {
      best = dd
      centerIdx = i
    }
  }

  const out = []
  for (let i = 0; i < n; i++) {
    const p = (i + 0.5) * (L / n)
    const d = Math.abs(p - L / 2) / (L / 2) // 0 = 中心，1 = 端部
    const isCenter = i === centerIdx
    /* 近中心加长；读数线再长一些 */
    const inset = S * (isCenter ? 0.07 : 0.09 + 0.1 * d)
    /* 透明度随格距衰减，端部淡出；读数线恒亮 */
    let op = (0.2 + 0.66 * Math.pow(1 - d, 1.4)) * Math.min(1, (1 - d) * 2.8)
    if (Math.abs(i - centerIdx) === 1) op = Math.min(1, op * 1.18)
    const item = {
      x1: 0, x2: 0, y1: 0, y2: 0,
      active: isCenter,
      o: Math.min(1, op).toFixed(3),
    }
    if (hz.value) {
      item.x1 = p
      item.x2 = p
      item.y1 = inset
      item.y2 = S - inset
    } else {
      item.x1 = inset
      item.x2 = S - inset
      item.y1 = p
      item.y2 = p
    }
    out.push(item)
  }
  return out
})
</script>

<template>
  <div
    class="wheel"
    :class="[orient, { selected }]"
    :style="{ width: width + 'px', height: height + 'px' }"
  >
    <svg
      class="face"
      :width="width"
      :height="height"
      :viewBox="`0 0 ${width} ${height}`"
    >
      <line
        v-for="(t, i) in ticks"
        :key="i"
        :x1="t.x1"
        :y1="t.y1"
        :x2="t.x2"
        :y2="t.y2"
        :stroke="t.active ? 'var(--accent)' : '#fff'"
        :stroke-opacity="t.active ? 0.95 : t.o"
        :stroke-width="t.active ? 2.4 : 1"
        stroke-linecap="round"
        :class="{ ind: t.active }"
      />
    </svg>

    <i v-if="selected" class="handle" />
  </div>
</template>

<style scoped>
.wheel {
  position: relative;
  border: 1px solid rgba(255, 255, 255, 0.1);
  border-radius: var(--r-pill);
  box-shadow:
    inset 0 1px 0 rgba(255, 255, 255, 0.09),
    inset 0 -1px 0 rgba(0, 0, 0, 0.5),
    0 4px 12px rgba(0, 0, 0, 0.38);
  overflow: visible;
  flex: none;
}
/* 圆柱光照：竖向滚轮沿水平方向，横向滚轮沿垂直方向 */
.wheel.vertical {
  background: linear-gradient(90deg, #2d2f35 0%, #202226 52%, #26282d 100%);
}
.wheel.horizontal {
  background: linear-gradient(180deg, #2d2f35 0%, #202226 52%, #26282d 100%);
}

.face {
  position: absolute;
  inset: 0;
  overflow: visible;
  clip-path: inset(0 round 999px);
}

/* 中央读数线：轻微外发光，不做强光晕 */
.ind { filter: drop-shadow(0 0 2.5px rgba(52, 130, 255, 0.5)); }

.selected { border-color: var(--accent); }
.selected::before {
  content: "";
  position: absolute;
  inset: -6px;
  border: 1.6px dashed var(--accent);
  border-radius: var(--r-pill);
  pointer-events: none;
}
.handle {
  position: absolute;
  right: -10px;
  bottom: -10px;
  width: 15px;
  height: 15px;
  border-radius: 50%;
  background: #fff;
  border: 2.5px solid var(--accent);
  box-shadow: 0 2px 6px rgba(0, 0, 0, 0.4);
  z-index: 2;
}
</style>