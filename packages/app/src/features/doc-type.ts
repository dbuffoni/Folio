// What a document most likely is, from facts the app already has (FR-FRM-15). Shown as a suggestion the user
// confirms or changes; it never blocks anything.

export type DocType = 'form' | 'xfa' | 'scan' | 'flat';

export interface DocTypeFacts {
  /** Fillable AcroForm fields of the document. */
  fieldCount: number;
  /** Only an XFA form: the fields live in XML that Folio cannot fill. */
  xfaOnly: boolean;
  /** The current page is a picture with no text layer and none of ours. */
  scanned: boolean;
}

/** Fields win, then XFA, then a text-less page; anything else is a flat document with text. */
export function guessDocType(f: DocTypeFacts): DocType {
  if (f.xfaOnly) return 'xfa';
  if (f.fieldCount > 0) return 'form';
  return f.scanned ? 'scan' : 'flat';
}

/** The types a user may pick instead of the guess (XFA cannot be chosen: it is a fact of the file). */
export const CHOOSABLE_DOC_TYPES: DocType[] = ['form', 'flat', 'scan'];
