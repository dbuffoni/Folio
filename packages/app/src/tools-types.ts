import type { DateFormat, Msg } from '@folio/core';
import type {
  Annotation,
  Color,
  ImageSpec,
  PageIndex,
  PageObject,
  Point,
  Rect,
  Size,
  StampAnnotation,
  StandardFontFamily,
  TextLayer,
} from '@folio/ports';
import {
  HIGHLIGHT_COLORS,
  type DetectedArea,
  type EditableLine,
  type LineEditResult,
  type SnapResult,
} from '@folio/services';
import type { Mode } from './session.ts';

export type ToolId =
  | 'select'
  | 'highlight'
  | 'underline'
  | 'strikeout'
  | 'squiggly'
  | 'note'
  | 'textbox'
  | 'rect'
  | 'ellipse'
  | 'line'
  | 'arrow'
  | 'polyline'
  | 'place'
  | 'edit-text'
  | 'add-text'
  | 'whiteout'
  | 'cover-type'
  | 'check'
  | 'cross'
  | 'snapshot'
  | 'table';

/** Tools offered in each mode's contextual toolbar (SPEC §7.2). `select` is always available. */
export const MODE_TOOLS: Record<Mode, ToolId[]> = {
  view: ['select', 'snapshot', 'table'],
  organise: ['select'],
  annotate: [
    'select',
    'highlight',
    'underline',
    'strikeout',
    'squiggly',
    'note',
    'textbox',
    'rect',
    'ellipse',
    'line',
    'arrow',
    'polyline',
  ],
  fill: ['select', 'cover-type', 'check', 'cross'],
  edit: ['select', 'edit-text', 'add-text', 'whiteout'],
};
export const MARKUP: ToolId[] = ['highlight', 'underline', 'strikeout', 'squiggly'];
export const SHAPES: ToolId[] = ['rect', 'ellipse', 'line', 'arrow'];

export interface Modifiers {
  shift?: boolean;
  alt?: boolean;
  mod?: boolean;
}
export type Handle = 'tl' | 'tr' | 'bl' | 'br';

export interface ToolOptions {
  color: Color;
  highlightColor: Color;
  fillColor?: Color;
  opacity: number;
  strokeWidth: number;
  strokeStyle: 'solid' | 'dashed';
  fontFamily: StandardFontFamily;
  fontSize: number;
  textColor: Color;
  align: 'left' | 'center' | 'right';
  /** FR-EDT-06: write added text into the page content instead of a FreeText annotation. */
  addAsPageContent: boolean;
  /** FR-EDT-05: also remove the objects fully covered by a whiteout. */
  removeUnderWhiteout: boolean;
}
export const DEFAULT_TOOL_OPTIONS: ToolOptions = {
  color: { r: 211, g: 47, b: 47 },
  highlightColor: HIGHLIGHT_COLORS.yellow!,
  opacity: 1,
  strokeWidth: 2,
  strokeStyle: 'solid',
  fontFamily: 'sans',
  fontSize: 12,
  textColor: { r: 29, g: 78, b: 216 },
  align: 'left',
  addAsPageContent: false,
  removeUnderWhiteout: false,
};

/** Something following the pointer until it is dropped (signature, stamp, date, image). */
export interface Ghost {
  kind: 'signature' | 'stamp' | 'image';
  size: Size;
  /** Factor applied to `size` on a given page (size relative to that page's text); 1 until it is known. */
  scaleFor?: (page: PageIndex) => Promise<number>;
  page: PageIndex | null;
  rect: Rect | null;
  /** Builds what is placed once the position is known. */
  make: (rect: Rect, page: PageIndex) => { annotation: StampAnnotation } | { image: ImageSpec };
  /** Preview shown inside the ghost (PNG bytes), when available. */
  preview?: Uint8Array;
  /** What is being placed, so the side panel can show its details (signature, date format, stamp). */
  source?: GhostSource;
}
export type GhostSource =
  | { kind: 'signature'; id: string }
  | { kind: 'date'; format: DateFormat }
  | { kind: 'stamp'; id: string };
export interface Draft {
  tool: ToolId;
  page: PageIndex;
  start: Point;
  current: Point;
  /** Polyline vertices so far. */
  points?: Point[];
}
export interface Drag {
  page: PageIndex;
  kind: 'move' | 'resize';
  handle?: Handle;
  start: Point;
  /** Annotations being changed, as they were. */
  items: Annotation[];
  /** Live geometry for the overlay. */
  preview: Annotation[];
  object?: PageObject;
  objectPreview?: Rect;
  snap: SnapResult;
}
export interface InlineEdit {
  page: PageIndex;
  line: EditableLine;
  layer: TextLayer;
  text: string;
  caret: number;
  badge: { text: string; substituted: boolean };
}
export interface Typing {
  page: PageIndex;
  rect: Rect;
  fontSize: number;
  kind: 'textbox' | 'cover' | 'page-content';
  area?: DetectedArea;
  /** Existing free-text annotation being re-edited. */
  editing?: Annotation;
}
export interface EditNotice {
  kind: 'substituted' | 'overflow' | 'missingGlyphs';
  message: Msg;
  result: LineEditResult;
  /** Where the edited line is (PDF user space): the notice is drawn next to it. */
  rect?: Rect;
}

/**
 * Tool state machine for one document (SPEC §8.6, §7.4). The UI converts pointer events to page
 * coordinates (PDF user space) and forwards them; everything else — what a click means in the
 * current tool, live previews, the command that results — is decided here, without a DOM.
 */
