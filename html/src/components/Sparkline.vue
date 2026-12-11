<script setup lang="ts">
/**
 *  A small line with no axes, for a glance: values in order, from zero (so a steady line looks flat), broken at a null;
 *  a red dot where a mark is given (something lost there), its text shown on hover. Plain SVG - no charting library,
 *  so a page with only these stays small.
 */
import { computed } from 'vue';

const props = withDefaults(
  defineProps<{
    values: (number | null)[];
    marks?: (string | null)[]; // by index, as values
    width?: number;
    height?: number;
    color?: string;
  }>(),
  { marks: () => [], width: 120, height: 28, color: '#257de0' }
);

const kPad_ = 3;
const drawn = computed(() => {
  const n = props.values.length;
  const max =
    Math.max(0, ...props.values.flatMap((v) => (v === null ? [] : [v]))) || 1;
  const x = (i: number) =>
    n <= 1
      ? props.width / 2
      : kPad_ + (i * (props.width - 2 * kPad_)) / (n - 1);
  const y = (v: number) =>
    props.height - kPad_ - (v * (props.height - 2 * kPad_)) / max;
  const lines: string[] = [];
  let run: string[] = [];
  props.values.forEach((v, i) => {
    if (v === null) {
      if (run.length > 0) {
        lines.push(run.join(' '));
      }
      run = [];
    } else {
      run.push(`${x(i).toFixed(1)},${y(v).toFixed(1)}`);
    }
  });
  if (run.length > 0) {
    lines.push(run.join(' '));
  }
  const marks = props.marks.flatMap((m, i) => {
    const v = props.values[i];
    return m === null || m === undefined
      ? []
      : [
          {
            cx: x(i),
            cy: v === null || v === undefined ? props.height - kPad_ : y(v),
            title: m,
          },
        ];
  });
  return { lines, marks };
});
</script>

<template>
  <svg
    :width="width"
    :height="height"
    :viewBox="`0 0 ${width} ${height}`"
    class="sparkline"
  >
    <polyline
      v-for="(l, i) in drawn.lines"
      :key="i"
      :points="l"
      fill="none"
      :stroke="color"
      stroke-width="1.5"
      stroke-linejoin="round"
    />
    <g v-for="(m, i) in drawn.marks" :key="`m${i}`">
      <title>{{ m.title }}</title>
      <circle :cx="m.cx" :cy="m.cy" r="2.5" fill="#d50000" />
      <!-- a bigger target for the mouse than the dot -->
      <circle :cx="m.cx" :cy="m.cy" r="7" fill="transparent" />
    </g>
  </svg>
</template>

<style scoped>
.sparkline {
  display: block;
}
</style>
