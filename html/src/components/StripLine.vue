<script setup lang="ts">
/**
 *  A HealthStrip in line with a chart's plot area, over or under the chart: before it, in the chart's left margin, what it
 *  is of (the default slot); after it, in the right one, a value (the value slot). The strip slot is for something else as
 *  wide as the plot, in the HealthStrip's place.
 */
import { computed } from 'vue';

import { IEvent } from 'src/models/IEvent';
import { IPastBlock, ITimes } from 'src/utils/Health';

import HealthStrip from 'src/components/HealthStrip.vue';

const props = defineProps<{
  blocks?: IPastBlock[]; // none: its place is left empty
  range: ITimes; // the times the chart shows
  plot: { left: number; right: number }; // px: the chart's margins
  isNarrow: boolean; // no room at its sides: its name and value go over it
  at?: number; // the time picked, marked with the line the chart marks it with
  events: IEvent[]; // marked on the HealthStrip
}>();
defineEmits<{ pick: [t: number] }>();

const mark = computed(() => {
  const { from, to } = props.range;
  return props.at === undefined || props.at < from || props.at > to
    ? undefined
    : (props.at - from) / (to - from);
});
</script>

<template>
  <div
    class="line"
    :class="{ isNarrow }"
    :style="{ '--left': `${plot.left}px`, '--right': `${plot.right}px` }"
  >
    <div class="label"><slot /></div>
    <div class="blocks">
      <slot name="strip">
        <HealthStrip
          v-if="blocks"
          :blocks="blocks"
          :range="range"
          :events="events"
          @pick="
            (b) => $emit('pick', Math.min((b.start + b.end) / 2, Date.now()))
          "
        />
      </slot>
      <div
        v-if="mark !== undefined"
        class="mark"
        :style="{ left: `${mark * 100}%` }"
      />
    </div>
    <div class="value"><slot name="value" /></div>
  </div>
</template>

<style scoped>
.line {
  display: grid;
  grid-template-columns: var(--left) minmax(0, 1fr) var(--right);
  align-items: center;
  min-height: 22px;
  font-size: 13px;
  line-height: 1.4;
  --strip-height: 16px;
}
.label {
  min-width: 0;
  padding-right: 8px;
}
.blocks {
  position: relative;
}
.mark {
  position: absolute;
  top: -3px;
  bottom: -3px;
  border-left: 1px dashed #616161;
  pointer-events: none;
}
.value {
  min-width: 0;
  padding-left: 8px;
  font-size: 12px;
  white-space: nowrap;
}

.isNarrow {
  grid-template-columns: minmax(0, 1fr) max-content;
  margin-bottom: 6px;
}
.isNarrow .blocks {
  grid-row: 2;
  grid-column: 1 / -1;
  margin: 0 var(--right) 0 var(--left);
}
</style>
