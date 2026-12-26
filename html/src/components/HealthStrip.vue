<script setup lang="ts">
/**
 *  How something was doing over the last 24 hours, at a glance: a block for each quarter of an hour, green, yellow or red,
 *  and taller the worse it was, so the colors are not needed to read it; a thin gray line where it is not known. What was
 *  wrong is shown on hover, and a click says which block. Plain SVG, as Sparkline.
 */
import { computed } from 'vue';

import { IPastBlock, statusColor } from 'src/utils/Health';

const props = defineProps<{
  blocks: IPastBlock[]; // oldest first, one after the other
}>();
defineEmits<{ pick: [block: IPastBlock] }>();

// The drawing's own units: it is stretched to the width there is
const kHeight_ = 20;
const kBlockWidth_ = 10;
const kGap_ = 2;

const drawn = computed(() =>
  props.blocks.map((b, i) => {
    const height =
      b.status === 'None'
        ? 2
        : b.status === 'Normal'
        ? 8
        : b.status === 'Slow'
        ? 14
        : kHeight_;
    return {
      block: b,
      x: i * kBlockWidth_,
      y: kHeight_ - height,
      height,
      color:
        b.status === 'None' ? '#bdbdbd' : `var(--q-${statusColor(b.status)})`,
    };
  })
);

// A few hours of the clock, where they are in the strip: %
const hours = computed(() => {
  const first = props.blocks[0];
  const last = props.blocks[props.blocks.length - 1];
  if (first === undefined) {
    return [];
  }
  const result: { left: number; text: string }[] = [];
  const at = new Date(first.start);
  at.setMinutes(0, 0, 0);
  for (; at.getTime() < last.end; at.setHours(at.getHours() + 1)) {
    const left =
      ((at.getTime() - first.start) * 100) / (last.end - first.start);
    // not where it would run over the strip's ends
    if (at.getHours() % 6 === 0 && left > 4 && left < 93) {
      result.push({
        left,
        text: at.toLocaleTimeString([], { hour: 'numeric' }),
      });
    }
  }
  return result;
});
</script>

<template>
  <div class="strip">
    <svg
      :viewBox="`0 0 ${blocks.length * kBlockWidth_} ${kHeight_}`"
      preserveAspectRatio="none"
      role="img"
      aria-label="How it was doing over the last 24 hours"
    >
      <g
        v-for="d in drawn"
        :key="d.block.start"
        class="block"
        @click="$emit('pick', d.block)"
      >
        <title>{{ d.block.text }}</title>
        <rect
          :x="d.x"
          :y="d.y"
          :width="kBlockWidth_ - kGap_"
          :height="d.height"
          :style="{ fill: d.color }"
        />
        <!-- a bigger target for the mouse than the block -->
        <rect
          class="target"
          :x="d.x"
          y="0"
          :width="kBlockWidth_"
          :height="kHeight_"
        />
      </g>
    </svg>
    <div class="hours">
      <span v-for="h in hours" :key="h.left" :style="{ left: `${h.left}%` }">{{
        h.text
      }}</span>
      <span class="now">now</span>
    </div>
  </div>
</template>

<style scoped>
.strip svg {
  display: block;
  width: 100%;
  height: 20px;
}
.block {
  cursor: pointer;
}
.target {
  fill: transparent;
}
.block:hover .target {
  fill: rgba(0, 0, 0, 0.12);
}
.hours {
  position: relative;
  height: 13px;
  font-size: 10px;
  line-height: 13px;
  color: #757575;
}
.hours span {
  position: absolute;
  transform: translateX(-50%);
  white-space: nowrap;
}
.hours .now {
  right: 0;
  transform: none;
}
</style>
