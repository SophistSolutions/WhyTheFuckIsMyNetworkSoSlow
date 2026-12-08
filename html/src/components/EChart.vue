<script setup lang="ts">
/**
 *  An ECharts chart, as big as its element: draws option, and again whenever it changes (series replaced, so a zoom is
 *  kept). Charts given the same group zoom and show their tooltips together (echarts.connect).
 */
import { onBeforeUnmount, onMounted, ref, watch } from 'vue';
import { BarChart, LineChart } from 'echarts/charts';
import {
  DataZoomComponent,
  GridComponent,
  LegendComponent,
  TooltipComponent,
} from 'echarts/components';
import * as echarts from 'echarts/core';
import { CanvasRenderer } from 'echarts/renderers';

// only what is used goes into the build
echarts.use([
  BarChart,
  LineChart,
  DataZoomComponent,
  GridComponent,
  LegendComponent,
  TooltipComponent,
  CanvasRenderer,
]);

const props = defineProps<{
  option: echarts.EChartsCoreOption;
  group?: string;
}>();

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
  <div ref="element" class="echart" />
</template>

<style scoped>
.echart {
  width: 100%;
  height: 100%;
}
</style>
