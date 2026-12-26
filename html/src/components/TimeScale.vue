<script setup lang="ts">
/**
 *  A few times of the clock, each where it is between two times: a scale for strips drawn from one to the other.
 */
import { computed } from 'vue';

import { clockText } from 'src/utils/Linguistics';

const props = defineProps<{
  from: number; // ms since the epoch
  to: number;
  endsNow?: boolean; // its right end says so
}>();

const kStepsMinutes_ = [1, 2, 5, 10, 15, 30, 60, 120, 180, 360];
const kMostTimes_ = 5;

const times = computed(() => {
  const minutes = (props.to - props.from) / 60000;
  const step =
    kStepsMinutes_.find((s) => minutes / s <= kMostTimes_) ??
    kStepsMinutes_[kStepsMinutes_.length - 1];
  const result: { left: number; text: string }[] = [];
  // by the clock, from midnight: so an hour the clocks skip or repeat moves none of the others
  const at = new Date(props.from);
  at.setHours(0, 0, 0, 0);
  for (; at.getTime() < props.to; at.setMinutes(at.getMinutes() + step)) {
    const left = ((at.getTime() - props.from) * 100) / (props.to - props.from);
    // not where it would run over the ends
    if (left > 4 && left < (props.endsNow ? 93 : 97)) {
      result.push({
        left,
        text: clockText(at.getTime()),
      });
    }
  }
  return result;
});
</script>

<template>
  <div class="scale">
    <span v-for="t in times" :key="t.left" :style="{ left: `${t.left}%` }">{{
      t.text
    }}</span>
    <span v-if="endsNow" class="now">now</span>
  </div>
</template>

<style scoped>
.scale {
  position: relative;
  height: 13px;
  font-size: 10px;
  line-height: 13px;
  color: #757575;
}
.scale span {
  position: absolute;
  transform: translateX(-50%);
  white-space: nowrap;
}
.scale .now {
  right: 0;
  transform: none;
}
</style>
