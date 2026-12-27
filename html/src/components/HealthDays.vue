<script setup lang="ts">
/**
 *  How one thing was doing on each of several days: a HealthStrip's blocks for each day, in thin rows, one day under the
 *  other, so the same time of each day is in one column - and many things' days fit on a page. What was wrong is shown on
 *  hover, with the day, and a click says at which time of which day. To be drawn quickly, however many there are, a day's
 *  blocks of one color are one shape.
 */
import { computed, ref } from 'vue';

import { IEvent } from 'src/models/IEvent';
import { HealthStatus } from 'src/models/IMeasurements';
import {
  IDayBlocks,
  IPastBlock,
  statusColor,
  zoomedTo,
} from 'src/utils/Health';

import EventMarks from 'src/components/EventMarks.vue';

const props = defineProps<{
  days: IDayBlocks[]; // the oldest first
  zoom: { start: number; end: number }; // the part of each shown, in % of it
  isNamed?: boolean; // the first day and the last, at its left: for one of several with the same days
  events: IEvent[]; // marked on their days
}>();
defineEmits<{ pick: [day: IDayBlocks, t: number] }>();

// in px down, and in seconds across: the drawing is stretched to the width there is
const kRowHeight_ = 7;
const kPadding_ = 4; // px, over the first row and under the last
const kHeights_: Record<HealthStatus, number> = {
  None: 1,
  Normal: 2,
  Slow: 4,
  Bad: 6,
  Down: 6,
};
const kGapPart_ = 0.2; // of a block's width
const height = computed(() => props.days.length * kRowHeight_);

const shapes = computed(() =>
  props.days.flatMap((d, i) =>
    (Object.keys(kHeights_) as HealthStatus[]).map((status) => {
      const h = kHeights_[status];
      return {
        key: `${i} ${status}`,
        color:
          status === 'None' ? '#bdbdbd' : `var(--q-${statusColor(status)})`,
        path: (d.blocks ?? [])
          .filter((b) => b.status === status)
          .map((b) => {
            const w = ((b.end - b.start) / 1000) * (1 - kGapPart_);
            const x = (b.start - d.from) / 1000;
            return `M${x} ${(i + 1) * kRowHeight_ - h}h${w}v${h}h${-w}z`;
          })
          .join(''),
      };
    })
  )
);
const viewBox = computed(() => {
  const [d] = props.days;
  if (d === undefined) {
    return '0 0 1 1';
  }
  const { from, to } = zoomedTo(d, props.zoom);
  return `${(from - d.from) / 1000} 0 ${(to - from) / 1000} ${height.value}`;
});

function blockAt_(
  e: MouseEvent
): { day: IDayBlocks; block: IPastBlock } | undefined {
  const box = (e.currentTarget as Element).getBoundingClientRect();
  const day =
    props.days[
      Math.floor(((e.clientY - box.top) / box.height) * props.days.length)
    ];
  if (day === undefined) {
    return undefined;
  }
  const { from, to } = zoomedTo(day, props.zoom);
  const t = from + ((e.clientX - box.left) / box.width) * (to - from);
  const block = day.blocks?.find((b) => t >= b.start && t < b.end);
  return block && { day, block };
}
const pointedAt = ref<{ day: IDayBlocks; block: IPastBlock }>();
</script>

<template>
  <div
    class="days"
    :title="pointedAt && `${pointedAt.day.name}, ${pointedAt.block.text}`"
  >
    <template v-if="isNamed">
      <div class="name first">{{ days[0]?.name }}</div>
      <div class="name last">{{ days[days.length - 1]?.name }}</div>
    </template>
    <svg
      :viewBox="viewBox"
      :height="height"
      preserveAspectRatio="none"
      role="img"
      aria-label="How it was doing over each day"
      :class="{ pointedAt }"
      @mousemove="(e) => (pointedAt = blockAt_(e))"
      @mouseleave="pointedAt = undefined"
      @click="
        (e) => {
          const at = blockAt_(e);
          at &&
            $emit(
              'pick',
              at.day,
              Math.min((at.block.start + at.block.end) / 2, Date.now())
            );
        }
      "
    >
      <path v-for="s in shapes" :key="s.key" :d="s.path" :fill="s.color" />
    </svg>
    <EventMarks
      v-for="(d, i) in days"
      :key="d.from"
      class="dayMarks"
      :style="{ top: `${kPadding_ + i * kRowHeight_}px` }"
      :events="events"
      :range="zoomedTo(d, zoom)"
    />
  </div>
</template>

<style scoped>
.days {
  position: relative;
  padding: v-bind('`${kPadding_}px`') 0;
}
.dayMarks {
  height: v-bind('`${kRowHeight_}px`');
  /* on its own day's row: those over it and under it are as low */
  --diamond-size: 7px;
  --diamond-at: 3px;
}
.days svg {
  display: block;
  width: 100%;
}
.pointedAt {
  cursor: pointer;
}
.name {
  position: absolute;
  right: 100%;
  padding-right: 6px;
  color: #757575;
  font-size: 10px;
  line-height: 10px;
  white-space: nowrap;
}
.first {
  top: 3px;
}
.last {
  bottom: 3px;
}
</style>
