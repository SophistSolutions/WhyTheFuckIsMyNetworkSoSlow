import { IDateTimeRange } from './IDateTimeRange';

/**
 *  What a row of a rollup's history (GET /api/v1/{devices,networks,network-interfaces}/{id}/history) adds to its object:
 *  the row is one of the snapshots rolled into the rollup - the object as one observer (a WTF instance) saw it in one run,
 *  while what identifies it stayed the same. The IDs it names are of rollups.
 */
export interface IHistoryRowFields {
  id: string; // the snapshot's
  observer: string;
  run: string;
  when?: IDateTimeRange;
}

/**
 *  One item in a cell of a history table: its text, and a link to follow, if any
 */
export interface IHistoryCellItem {
  text: string;
  link?: string;
}

/**
 *  A column of a history table (HistoryTable.vue), after its When column
 */
export interface IHistoryColumn<ROW extends IHistoryRowFields> {
  label: string;
  cell: (row: ROW) => IHistoryCellItem[];
}
