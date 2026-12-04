<script setup lang="ts" generic="ROW extends IHistoryRowFields">
import {
  IHistoryColumn,
  IHistoryRowFields,
} from 'src/models/common/IHistoryRow';
import {
  FormatIDateTimeRange,
  FormatIDateTimeRangeAsTimes,
} from 'src/models/network/Utils';

// A rollup's history: one line per snapshot rolled into it (rows come most recently seen first), its When column, then
// columns, then who saw it and in which run
const props = defineProps<{
  rows: ROW[];
  columns: IHistoryColumn<ROW>[];
}>();

function shortID_(id: string): string {
  return id.substring(0, 8);
}
</script>

<template>
  <q-markup-table dense flat bordered separator="cell" wrap-cells>
    <thead>
      <tr>
        <th class="text-left">When</th>
        <th v-for="c in props.columns" :key="c.label" class="text-left">
          {{ c.label }}
        </th>
        <th class="text-left">Observer / Run</th>
      </tr>
    </thead>
    <tbody>
      <tr v-for="r in props.rows" :key="r.id">
        <td :title="FormatIDateTimeRange(r.when)">
          {{ FormatIDateTimeRangeAsTimes(r.when) ?? '?' }}
        </td>
        <td v-for="c in props.columns" :key="c.label">
          <template v-for="(item, i) in c.cell(r)" :key="i">
            <span v-if="i > 0">, </span>
            <a v-if="item.link" :href="item.link">{{ item.text }}</a>
            <span v-else>{{ item.text }}</span>
          </template>
        </td>
        <td :title="'observer ' + r.observer + ', run ' + r.run">
          {{ shortID_(r.observer) }} / {{ shortID_(r.run) }}
        </td>
      </tr>
    </tbody>
  </q-markup-table>
</template>
