export type Unsubscribe = () => void;
export type FileKind = 'pdf' | 'image' | 'json' | 'zip' | 'csv' | 'pkcs12' | 'certificate' | 'any';

/** What a file-manager verb asks Folio to do with the files it opens. */
export type OpenIntent = 'autofill';

export interface FileRef {
  id: string;
  name: string;
  /** Absolute path; desktop only. */
  path?: string;
}

export interface WriteResult {
  /** True when a backup was asked for but could not be written (folder missing, not writable, not granted). */
  backupFailed?: boolean;
}

export interface FileService {
  readonly capabilities: { nativePaths: boolean; watch: boolean; writeInPlace: boolean; reveal: boolean };
  pickOpen(opts: { multiple?: boolean; accept: FileKind[] }): Promise<FileRef[]>;
  pickSave(opts: { suggestedName: string; kind: FileKind }): Promise<FileRef | null>;
  pickFolder(): Promise<FileRef | null>;
  read(ref: FileRef): Promise<Uint8Array>;
  /**
   * With `backup`, the previous content is kept as one `.bak` that each save overwrites: next to the file, or
   * in `backupFolder` (desktop). A backup that cannot be made never fails the write; it is reported instead.
   */
  write(ref: FileRef, data: Uint8Array, opts?: { atomic?: boolean; backup?: boolean; backupFolder?: string }): Promise<WriteResult | void>;
  /** Desktop only: makes the folder the user just picked the persistent backup folder; `null` clears it. */
  setBackupFolder?(folder: FileRef | null): Promise<void>;
  writeInFolder(folder: FileRef, name: string, data: Uint8Array): Promise<FileRef>;
  exists(folder: FileRef, name: string): Promise<boolean>;
  /** Folder containing the file, when the platform can know it. */
  parentOf(ref: FileRef): Promise<FileRef | null>;
  reveal?(ref: FileRef): Promise<void>;
  /** CLI args, file association, drag and drop. `intent` says what the OS verb asked for beyond opening ("Auto-fill with Folio"). */
  onExternalOpen(cb: (refs: FileRef[], intent?: OpenIntent) => void): Unsubscribe;
  watch?(ref: FileRef, cb: () => void): Unsubscribe;
  /** Desktop only: true when a path granted in an earlier session still exists (recent files). */
  pathExists?(path: string): Promise<boolean>;
  /** Web only: wraps bytes already in memory (sample file, drop of `File`s) as an openable reference. */
  adoptBytes?(name: string, bytes: Uint8Array): FileRef;
  /** Web only: wraps dropped `File`s as openable references. */
  adopt?(files: Iterable<File>): FileRef[];
}

/** Private per-app storage for recovery snapshots and history spill files. */
export interface AppStorage {
  write(key: string, data: Uint8Array): Promise<void>;
  read(key: string): Promise<Uint8Array | null>;
  remove(key: string): Promise<void>;
  list(prefix: string): Promise<string[]>;
}

export interface Database {
  execute(sql: string, params?: unknown[]): Promise<{ changes: number; lastId?: number }>;
  select<T>(sql: string, params?: unknown[]): Promise<T[]>;
  transaction<T>(fn: (tx: Database) => Promise<T>): Promise<T>;
}

export interface SecretStore {
  get(key: string): Promise<string | null>;
  set(key: string, value: string): Promise<void>;
  remove(key: string): Promise<void>;
  readonly kind: 'os-keychain' | 'passphrase-encrypted' | 'memory-only';
  /** Web only: true while an encrypted store is locked. */
  readonly locked?: boolean;
  /** Web only: opens the passphrase-encrypted store. */
  unlock?(passphrase: string): Promise<boolean>;
  /** Web only: deletes the device-bound encrypted store. */
  forgetDevice?(): void;
}

/** Reference to a secret that the HTTP adapter resolves itself, so the value never reaches feature code. */
export interface SecretRef {
  secret: string;
  /** Template for the header value; `{secret}` is replaced. Default `{secret}`. */
  format?: string;
}
export interface HttpRequest {
  url: string;
  method: string;
  headers?: Record<string, string>;
  body?: string;
  timeoutMs?: number;
  secretHeaders?: Record<string, SecretRef>;
  signal?: AbortSignal;
}
export interface HttpResponse {
  status: number;
  headers: Record<string, string>;
  body: string;
}
export interface HttpClient {
  request(req: HttpRequest): Promise<HttpResponse>;
  /** Desktop only: asks the user to approve a new host before the first request to it. */
  allowOrigin?(url: string): Promise<boolean>;
}

/**
 * Binary HTTP for the optional network steps of digital signatures (timestamps, revocation checks).
 * Absent where the shell cannot do it. Desktop asks the user to approve each new host first.
 */
export interface BinaryTransport {
  request(req: { url: string; method: 'GET' | 'POST'; body?: Uint8Array; contentType?: string; signal?: AbortSignal }): Promise<Uint8Array>;
}

export interface Shell {
  openExternal(url: string): Promise<void>;
}
export interface Clipboard {
  readImage(): Promise<Uint8Array | null>;
  /** The image may still be rendering: browsers only accept a clipboard write inside the user gesture. */
  writeImage(png: Uint8Array | Promise<Uint8Array>): Promise<void>;
  writeText(t: string): Promise<void>;
}
export interface WindowService {
  setTitle(t: string): void;
  setDirty(d: boolean): void;
  onCloseRequested(cb: () => Promise<boolean>): Unsubscribe;
  setFullscreen(b: boolean): Promise<void>;
}
export interface PrintOptions {
  pages?: number[];
  copies?: number;
  scale?: 'fit' | 'actual';
}
export interface Printing {
  print(pdf: Uint8Array, opts?: PrintOptions): Promise<void>;
}
export interface AppInfo {
  version: string;
  os: 'linux' | 'windows' | 'macos' | 'web';
  locale: string;
  userName?: string;
}
export interface Clock {
  now(): Date;
}
export interface Logger {
  debug(msg: string, data?: unknown): void;
  info(msg: string, data?: unknown): void;
  warn(msg: string, data?: unknown): void;
  error(msg: string, data?: unknown): void;
  /** Recent log lines for "Copy diagnostics". */
  dump(): string;
}

/** Symmetric crypto (WebCrypto in both shells); behind a port so core stays free of globals. */
export interface CryptoService {
  randomBytes(n: number): Uint8Array;
  sha256(data: Uint8Array): Promise<Uint8Array>;
  /** AES-256-GCM; returns iv || ciphertext || tag. */
  encrypt(key: Uint8Array, plain: Uint8Array): Promise<Uint8Array>;
  decrypt(key: Uint8Array, data: Uint8Array): Promise<Uint8Array>;
  /** PBKDF2-SHA256 → 32-byte key. */
  deriveKey(passphrase: string, salt: Uint8Array): Promise<Uint8Array>;
}

/** Raster codec (canvas in the browser, pure JS in Node). */
export type ImageFormat = 'png' | 'jpeg' | 'webp';
export interface ImageCodec {
  decode(bytes: Uint8Array): Promise<{ width: number; height: number; data: Uint8ClampedArray; format: ImageFormat | 'tiff' }>;
  encode(
    image: { width: number; height: number; data: Uint8ClampedArray },
    format: ImageFormat,
    opts?: { quality?: number },
  ): Promise<Uint8Array>;
  supports(format: ImageFormat): boolean;
}

/** Fetches the body of the latest-release answer of the project's GitHub repository; it can reach nothing else. */
export interface UpdateFeed {
  latestRelease(): Promise<string>;
}

export interface Platform {
  /** Verified downloads of OCR language data (FR-OCR-02); absent in builds that cannot download. */
  downloader?: import('./ocr.ts').Downloader;
  files: FileService;
  storage: AppStorage;
  db: Database;
  secrets: SecretStore;
  http: HttpClient;
  /** Desktop only: the single GET behind the update notice (FR-APP-16). Absent in the web build. */
  updates?: UpdateFeed;
  /** Timestamp and revocation traffic of digital signatures; absent when the shell has no network access for it. */
  network?: BinaryTransport;
  shell: Shell;
  clipboard: Clipboard;
  window: WindowService;
  printing: Printing;
  app: AppInfo;
  clock: Clock;
  log: Logger;
  crypto: CryptoService;
  images: ImageCodec;
}
