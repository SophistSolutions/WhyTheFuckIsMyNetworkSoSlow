/**
 *  In a window too narrow for all of a list's columns (a phone's), show those that fit, the most important first. All of
 *  them at once would each be cut to a letter or two.
 */
import { computed, ref } from 'vue';

export interface IColumnWidth {
  name: string;
  minWidth: number; // in pixels: what it needs to be of use
}

export function useFittingColumns(
  chosen: () => string[],
  mostImportantFirst: IColumnWidth[]
) {
  // The list's own width, from a q-resize-observer beside it; and a guess till that has measured it
  const listWidth = ref(window.innerWidth * 0.85);
  const fittingColumns = computed<string[]>(() => {
    const result: string[] = [];
    let room = listWidth.value;
    for (const c of mostImportantFirst) {
      if (chosen().includes(c.name)) {
        room -= c.minWidth;
        if (room < 0 && result.length > 0) {
          break;
        }
        result.push(c.name);
      }
    }
    return result;
  });
  // for the menu that chooses the columns: it says which of those chosen are left out
  function withRoomNoted<T extends { name: string; label: string }>(
    columns: T[]
  ): T[] {
    return columns.map((c) =>
      chosen().includes(c.name) && !fittingColumns.value.includes(c.name)
        ? { ...c, label: `${c.label} (no room in this window)` }
        : c
    );
  }
  // The list's columns: where some are left out, each gets the width it needs, and the most important one the rest
  function withWidths<T extends { name: string; headerStyle?: string }>(
    columns: T[]
  ): T[] {
    return chosen().every((c) => fittingColumns.value.includes(c))
      ? columns
      : columns.map((c) => {
          const i = mostImportantFirst.findIndex((w) => w.name === c.name);
          return i === -1
            ? c
            : {
                ...c,
                headerStyle:
                  i === 0 ? '' : `width: ${mostImportantFirst[i].minWidth}px`,
              };
        });
  }
  return { listWidth, fittingColumns, withRoomNoted, withWidths };
}
