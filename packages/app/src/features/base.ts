import { Emitter } from '@folio/core';

export abstract class ViewModel {
  readonly changed = new Emitter<void>();
  protected emit(): void {
    this.changed.emit();
  }
}
