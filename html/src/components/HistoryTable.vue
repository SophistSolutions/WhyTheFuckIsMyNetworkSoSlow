<script setup lang="ts" generic="ROW extends IHistoryRowFields">
import { computed } from 'vue';

import { IDateTimeRange } from 'src/models/common/IDateTimeRange';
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
// columns, then who saw it and in which run. Consecutive snapshots of one observer that differ only in their run (each
// start of WTF begins a run) share a line: When spans them all, and its title lists each run's. A cell the same as the
// one above it shows a ditto mark (its title gives the value), so what changed from line to line stands out - except
// When, and an empty cell.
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
  rows: ROW[]; // the snapshots on this line (at least one), most recently seen first
  when?: IDateTimeRange; // from the earliest's start to the latest's end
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

function spanOf_(rows: ROW[]): IDateTimeRange | undefined {
  const times = (f: (r: IDateTimeRange) => Date | undefined) =>
    rows.flatMap((r) => {
      const d = r.when ? f(r.when) : undefined;
      return d ? [d.getTime()] : [];
    });
  const lowers = times((r) => r.lowerBound);
  const uppers = times((r) => r.upperBound);
  if (lowers.length === 0 && uppers.length === 0) {
    return undefined;
  }
  return {
    lowerBound: lowers.length > 0 ? new Date(Math.min(...lowers)) : undefined,
    upperBound: uppers.length > 0 ? new Date(Math.max(...uppers)) : undefined,
  };
}

const rowViews_ = computed<IRowView_[]>(() => {
  // the lines: consecutive rows of one observer, with the same cells
  const lines: { rows: ROW[]; items: IHistoryCellItem[][] }[] = [];
  for (const row of props.rows) {
    const items = props.columns.map((c) => c.cell(row));
    const last = lines[lines.length - 1];
    if (
      last !== undefined &&
      last.rows[0].observer === row.observer &&
      items.every((x, ci) => sameItems_(x, last.items[ci]))
    ) {
      last.rows.push(row);
    } else {
      lines.push({ rows: [row], items });
    }
  }
  let above: IRowView_ | undefined;
  return lines.map((line) => {
    const result: IRowView_ = {
      rows: line.rows,
      when: line.rows.length > 1 ? spanOf_(line.rows) : line.rows[0].when,
      cells: line.items.map((items, ci) => ({
        items,
        ditto:
          above !== undefined &&
          items.length > 0 &&
          sameItems_(items, above.cells[ci].items),
      })),
      observerDitto: above?.rows[0].observer === line.rows[0].observer,
      runDitto:
        above !== undefined &&
        above.rows.length === 1 &&
        line.rows.length === 1 &&
        above.rows[0].run === line.rows[0].run,
    };
    above = result;
    return result;
  });
});

// the WTF agent / Run cell's title: the WTF agent (the row's observer), and each run with when it saw the object
function observerRunTitle_(v: IRowView_): string {
  const observer = 'WTF agent ' + v.rows[0].observer;
  if (v.rows.length === 1) {
    return observer + ', run ' + v.rows[0].run;
  }
  return [
    `${observer}, ${v.rows.length} runs:`,
    ...v.rows.map(
      (r) => `run ${r.run}: ${FormatIDateTimeRangeAsTimes(r.when) ?? '?'}`
    ),
  ].join('\n');
}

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
        <th class="text-left">WTF agent / Run</th>
      </tr>
    </thead>
    <tbody>
      <tr v-for="v in rowViews_" :key="v.rows[0].id">
        <td>
          <q-tooltip>{{ FormatIDateTimeRange(v.when) }}</q-tooltip>
          {{ FormatIDateTimeRangeAsTimes(v.when) ?? '?' }}
        </td>
        <template v-for="(cell, ci) in v.cells" :key="props.columns[ci].label">
          <td v-if="cell.ditto" class="text-center">
            <q-tooltip>{{ cellText_(cell.items) }}</q-tooltip>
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
        <td class="text-no-wrap">
          <q-tooltip>{{ observerRunTitle_(v) }}</q-tooltip>
          <span v-if="v.observerDitto" class="idDitto">{{ kDitto_ }}</span>
          <span v-else>{{ shortID_(v.rows[0].observer) }}</span>
          /
          <span v-if="v.rows.length > 1">{{ v.rows.length }} runs</span>
          <span v-else-if="v.runDitto" class="idDitto">{{ kDitto_ }}</span>
          <span v-else>{{ shortID_(v.rows[0].run) }}</span>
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
