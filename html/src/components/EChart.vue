<script setup lang="ts">
/**
 *  An ECharts chart, as big as its element: draws option, and again whenever it changes (series replaced, so a zoom is
 *  kept). Charts given the same group zoom and show their tooltips together (echarts.connect). A click in the plot emits
 *  pick, with the x axis' value there (a time, on a time axis). A click on the legend emits legend, with which series
 *  it shows: a name false is hidden. A zoom emits zoom, with the part of the x axis then shown, in % of it - and so does
 *  mounting, as a new chart shows all of it. events, on a time axis, are marked over the plot, as on the strips (EventMarks).
 */
import { computed, onBeforeUnmount, onMounted, ref, watch } from 'vue';
import { BarChart, LineChart, ScatterChart } from 'echarts/charts';
import {
  DataZoomComponent,
  GridComponent,
  LegendComponent,
  MarkLineComponent,
  MarkPointComponent,
  TooltipComponent,
} from 'echarts/components';
import * as echarts from 'echarts/core';
import { CanvasRenderer } from 'echarts/renderers';

import EventMarks from 'components/EventMarks.vue';
import { IEvent } from 'src/models/IEvent';
import { zoomedTo } from 'src/utils/Health';
import { IGrid } from 'src/utils/Measurements';

// only what is used goes into the build
echarts.use([
  BarChart,
  LineChart,
  ScatterChart,
  DataZoomComponent,
  GridComponent,
  LegendComponent,
  MarkLineComponent,
  MarkPointComponent,
  TooltipComponent,
  CanvasRenderer,
]);

const props = defineProps<{
  option: echarts.EChartsCoreOption;
  group?: string;
  events?: IEvent[]; // for them, option's grid is in px, and its x axis has its min and max
}>();
const emit = defineEmits<{
  pick: [x: number];
  legend: [shown: Record<string, boolean>];
  zoom: [start: number, end: number];
}>();

// the plot, for the events: where it is, and the times it shows
const shownPart = ref({ start: 0, end: 100 });
const plot = computed(() => {
  const { grid, xAxis } = props.option as {
    grid: IGrid;
    xAxis: { min: number; max: number };
  };
  return {
    style: {
      left: `${grid.left}px`,
      right: `${grid.right}px`,
      top: `${grid.top}px`,
      bottom: `${grid.bottom}px`,
    },
    range: zoomedTo({ from: xAxis.min, to: xAxis.max }, shownPart.value),
  };
});

const element = ref<HTMLDivElement>();
let chart: echarts.ECharts | undefined;
let resizeObserver: ResizeObserver | undefined;

onMounted(() => {
  if (element.value === undefined) {
    return;
  }
  chart = echarts.init(element.value);
  if (props.group !== undefined) {
    chart.group = props.group;
    echarts.connect(props.group);
  }
  chart.setOption(props.option);
  // the plot's background, not only its marks: a time is clicked anywhere along it
  chart.getZr().on('click', (e) => {
    const at = [e.offsetX, e.offsetY];
    if (chart?.containPixel('grid', at)) {
      const [x] = chart.convertFromPixel('grid', at) as number[];
      emit('pick', x);
    }
  });
  chart.on('legendselectchanged', (e) => {
    emit('legend', {
      ...(e as { selected: Record<string, boolean> }).selected,
    });
  });
  chart.on('datazoom', () => {
    const [zoom] = (chart?.getOption().dataZoom ?? []) as {
      start: number;
      end: number;
    }[];
    if (zoom !== undefined) {
      shownPart.value = zoom;
      emit('zoom', zoom.start, zoom.end);
    }
  });
  emit('zoom', 0, 100);
  resizeObserver = new ResizeObserver(() => chart?.resize());
  resizeObserver.observe(element.value);
});

watch(
  () => props.option,
  (option) => chart?.setOption(option, { replaceMerge: ['series'] })
);

onBeforeUnmount(() => {
  resizeObserver?.disconnect();
  chart?.dispose();
});
</script>

<template>
  <div class="echart">
    <div ref="element" class="echart" />
    <EventMarks
      v-if="events && events.length > 0"
      class="marks"
      :style="plot.style"
      :events="events"
      :range="plot.range"
    />
  </div>
</template>

<style scoped>
.echart {
  position: relative;
  width: 100%;
  height: 100%;
}
.marks {
  --line-width: 1px;
  position: absolute;
}
</style>
