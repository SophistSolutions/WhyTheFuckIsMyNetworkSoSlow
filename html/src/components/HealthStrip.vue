<script setup lang="ts">
/**
 *  How something was doing over a day, at a glance: a block for each quarter of an hour, green, yellow or red, and taller
 *  the worse it was, so the colors are not needed to read it; a thin gray line where it is not known. What was wrong is
 *  shown on hover, and a click says which block. Plain SVG, as Sparkline.
 */
import { computed } from 'vue';

import { IEvent } from 'src/models/IEvent';
import { IPastBlock, statusColor } from 'src/utils/Health';

import EventMarks from 'src/components/EventMarks.vue';
import TimeScale from 'src/components/TimeScale.vue';

const props = defineProps<{
  blocks: IPastBlock[]; // oldest first, one after the other
  // The times from its left end to its right, in ms since the epoch, to line up with a chart: blocks outside them are cut
  // off, and there is no scale of its own. By default, the blocks' own - and a scale under them.
  range?: { from: number; to: number };
  events?: IEvent[]; // marked on it
}>();
defineEmits<{ pick: [block: IPastBlock] }>();

const drawnRange = computed(
  () =>
    props.range ?? {
      from: props.blocks[0]?.start ?? 0,
      to: props.blocks[props.blocks.length - 1]?.end ?? 1,
    }
);

// The drawing's own units, seconds across: it is stretched to the width there is
const kHeight_ = 20;
const kGapPart_ = 0.2; // of a block's width
const width = computed(
  () => (drawnRange.value.to - drawnRange.value.from) / 1000
);

const drawn = computed(() =>
  props.blocks.map((b) => {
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
      x: (b.start - drawnRange.value.from) / 1000,
      width: (b.end - b.start) / 1000,
      y: kHeight_ - height,
      height,
      color:
        b.status === 'None' ? '#bdbdbd' : `var(--q-${statusColor(b.status)})`,
    };
  })
);
</script>

<template>
  <div class="strip">
    <svg
      :viewBox="`0 0 ${width} ${kHeight_}`"
      preserveAspectRatio="none"
      role="img"
      aria-label="How it was doing over the day"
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
          :width="d.width * (1 - kGapPart_)"
          :height="d.height"
          :style="{ fill: d.color }"
        />
        <!-- a bigger target for the mouse than the block -->
        <rect
          class="target"
          :x="d.x"
          y="0"
          :width="d.width"
          :height="kHeight_"
        />
      </g>
    </svg>
    <EventMarks
      v-if="events"
      class="stripMarks"
      :events="events"
      :range="drawnRange"
    />
    <TimeScale
      v-if="range === undefined"
      :from="drawnRange.from"
      :to="drawnRange.to"
      endsNow
    />
  </div>
</template>

<style scoped>
.strip {
  position: relative;
}
.stripMarks {
  height: var(--strip-height, 20px);
}
.strip svg {
  display: block;
  width: 100%;
  height: var(--strip-height, 20px);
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
</style>
