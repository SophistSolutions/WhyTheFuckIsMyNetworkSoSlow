<script setup lang="ts">
/**
 *  Marks the events on a strip, from one time to another: at each, a thin line through the strip, with a small diamond on
 *  top. What happened is shown on hover, and a click opens the box to change or remove it. Events too close together for a
 *  diamond each share one. It lies over the strip, and only the diamonds take the mouse, so the strip's blocks still do.
 *
 *  --diamond-size and --diamond-at (the px from the strip's top to a diamond's middle) are for strips too low for these, and
 *  --line-width for a chart, where the line crosses what is charted.
 */
import { useElementSize } from '@vueuse/core';
import { computed, ref } from 'vue';

import { IEvent } from 'src/models/IEvent';
import { eventTimeText, openEventBox } from 'src/utils/Events';
import { ITimes } from 'src/utils/Health';

const props = defineProps<{
  events: IEvent[]; // oldest first: those at other times are left out
  range: ITimes; // the times from its left end to its right
}>();

const kDiamondWidth_ = 14; // px
const marks_ = ref<HTMLElement>();
const { width } = useElementSize(marks_);

const marks = computed(() => {
  const { from, to } = props.range;
  const result: { left: number; events: IEvent[] }[] = [];
  for (const e of props.events) {
    const t = Date.parse(e.when);
    if (t < from || t > to) {
      continue;
    }
    const left = ((t - from) / (to - from)) * width.value;
    const last = result[result.length - 1];
    if (last && left - last.left < kDiamondWidth_) {
      last.events.push(e);
    } else {
      result.push({ left, events: [e] });
    }
  }
  return result;
});
</script>

<template>
  <div ref="marks_" class="marks">
    <div
      v-for="m in marks"
      :key="m.events[0].id"
      class="mark"
      :style="{ left: `${m.left}px` }"
    >
      <button
        type="button"
        class="diamond"
        :aria-label="m.events.map((e) => e.text).join(', ')"
        @click="m.events.length === 1 && openEventBox(m.events[0])"
      >
        <q-tooltip max-width="30em" class="text">
          <div v-for="e in m.events" :key="e.id" class="q-mb-xs">
            <b>{{ e.text }}</b>
            <div>{{ eventTimeText(e) }}</div>
          </div>
          Click to change or remove
        </q-tooltip>
        <q-menu v-if="m.events.length > 1">
          <q-list dense>
            <q-item
              v-for="e in m.events"
              :key="e.id"
              v-close-popup
              clickable
              @click="openEventBox(e)"
            >
              <q-item-section class="text">
                <q-item-label>{{ e.text }}</q-item-label>
                <q-item-label caption>{{ eventTimeText(e) }}</q-item-label>
              </q-item-section>
            </q-item>
          </q-list>
        </q-menu>
      </button>
    </div>
  </div>
</template>

<style scoped>
.marks {
  position: absolute;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  pointer-events: none;
}
.mark {
  position: absolute;
  z-index: 1;
  top: var(--diamond-at, -4px);
  bottom: 0;
  margin-left: calc(var(--line-width, 2px) / -2);
  border-left: var(--line-width, 2px) solid #37474f;
}
.diamond {
  --size: var(--diamond-size, 10px);
  position: absolute;
  top: calc(var(--size) / -2);
  left: calc((var(--size) + var(--line-width, 2px)) / -2);
  width: var(--size);
  height: var(--size);
  padding: 0;
  transform: rotate(45deg);
  background: #37474f;
  border: 1px solid white;
  pointer-events: auto;
  cursor: pointer;
}
.text {
  overflow-wrap: anywhere;
}
</style>
