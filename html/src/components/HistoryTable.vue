<script setup lang="ts" generic="ROW extends IHistoryRowFields">
import { computed } from 'vue';

import {
  IHistoryCellItem,
  IHistoryColumn,
  IHistoryRowFields,
} from 'src/models/common/IHistoryRow';
import {
  FormatIDateTimeRange,
  FormatIDateTimeRangeAsTimes,
} from 'src/models/network/Utils';

// A rollup's history: one line per snapshot rolled into it (rows come most recently seen first), its When column, then
// columns, then who saw it and in which run. A cell the same as the one above it shows a ditto mark (its title gives the
// value), so what changed from row to row stands out - except When, and an empty cell.
const props = defineProps<{
  rows: ROW[];
  columns: IHistoryColumn<ROW>[];
}>();

// a double prime, the typeset ditto mark
const kDitto_ = '″';

interface ICell_ {
  items: IHistoryCellItem[];
  ditto: boolean;
}

interface IRowView_ {
  row: ROW;
  cells: ICell_[];
  observerDitto: boolean;
  runDitto: boolean;
}

function sameItems_(a: IHistoryCellItem[], b: IHistoryCellItem[]): boolean {
  return (
    a.length === b.length &&
    a.every((x, i) => x.text === b[i].text && x.link === b[i].link)
  );
}

function cellText_(items: IHistoryCellItem[]): string {
  return items.map((x) => x.text).join(', ');
}

const rowViews_ = computed<IRowView_[]>(() => {
  let above: IRowView_ | undefined;
  return props.rows.map((row) => {
    const cells = props.columns.map((c, ci) => {
      const items = c.cell(row);
      return {
        items,
        ditto:
          above !== undefined &&
          items.length > 0 &&
          sameItems_(items, above.cells[ci].items),
      };
    });
    const result: IRowView_ = {
      row,
      cells,
      observerDitto: above?.row.observer === row.observer,
      runDitto: above?.row.run === row.run,
    };
    above = result;
    return result;
  });
});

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
      <tr v-for="v in rowViews_" :key="v.row.id">
        <td :title="FormatIDateTimeRange(v.row.when)">
          {{ FormatIDateTimeRangeAsTimes(v.row.when) ?? '?' }}
        </td>
        <template v-for="(cell, ci) in v.cells" :key="props.columns[ci].label">
          <td
            v-if="cell.ditto"
            class="text-center"
            :title="cellText_(cell.items)"
          >
            <span class="ditto">{{ kDitto_ }}</span>
          </td>
          <td v-else>
            <template v-for="(item, i) in cell.items" :key="i">
              <span v-if="i > 0">, </span>
              <a v-if="item.link" :href="item.link">{{ item.text }}</a>
              <span v-else>{{ item.text }}</span>
            </template>
          </td>
        </template>
        <td
          class="text-no-wrap"
          :title="'observer ' + v.row.observer + ', run ' + v.row.run"
        >
          <span v-if="v.observerDitto" class="idDitto">{{ kDitto_ }}</span>
          <span v-else>{{ shortID_(v.row.observer) }}</span>
          /
          <span v-if="v.runDitto" class="idDitto">{{ kDitto_ }}</span>
          <span v-else>{{ shortID_(v.row.run) }}</span>
        </td>
      </tr>
    </tbody>
  </q-markup-table>
</template>

<style scoped lang="scss">
// a ditto mark at the table's size is a speck: larger, no taller a line for it, and down from the line's top to its middle
$dittoScale: 1.6;

.ditto,
.idDitto {
  color: grey;
  font-size: #{$dittoScale}em;
  line-height: 1;
  position: relative;
  top: 0.25em;
}

// a ditto in place of a short ID: as wide as one (8 characters, in the cell's font), so the / stays put
.idDitto {
  display: inline-block;
  min-width: calc(8ch / #{$dittoScale});
  text-align: center;
}
</style>
