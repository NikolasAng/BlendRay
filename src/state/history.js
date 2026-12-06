// Snapshot-based Undo / Redo history manager with drag coalescing

export class HistoryManager {
  constructor(store, maxEntries = 60) {
    this.store = store;
    this.maxEntries = maxEntries;
    this.undoStack = [];
    this.redoStack = [];
    this.lastSnap = store.snapshot();
    this.pendingDrag = false;
  }

  commit() {
    const cur = this.store.snapshot();
    if (cur === this.lastSnap) return;
    this.undoStack.push(this.lastSnap);
    if (this.undoStack.length > this.maxEntries) {
      this.undoStack.shift();
    }
    this.redoStack.length = 0;
    this.lastSnap = cur;
  }

  beginBatch() {
    if (!this.pendingDrag) {
      this.pendingDrag = true;
      this.batchStart = this.lastSnap;
    }
  }

  endBatch() {
    if (!this.pendingDrag) return;
    this.pendingDrag = false;
    const cur = this.store.snapshot();
    if (cur !== this.batchStart) {
      this.undoStack.push(this.batchStart);
      if (this.undoStack.length > this.maxEntries) this.undoStack.shift();
      this.redoStack.length = 0;
      this.lastSnap = cur;
    }
  }

  undo() {
    if (!this.undoStack.length) return false;
    const prev = this.undoStack.pop();
    this.redoStack.push(this.lastSnap);
    this.lastSnap = prev;
    this.store.restore(prev);
    return true;
  }

  redo() {
    if (!this.redoStack.length) return false;
    const next = this.redoStack.pop();
    this.undoStack.push(this.lastSnap);
    this.lastSnap = next;
    this.store.restore(next);
    return true;
  }

  canUndo() {
    return this.undoStack.length > 0;
  }

  canRedo() {
    return this.redoStack.length > 0;
  }

  reset() {
    this.undoStack.length = 0;
    this.redoStack.length = 0;
    this.lastSnap = this.store.snapshot();
  }
}
