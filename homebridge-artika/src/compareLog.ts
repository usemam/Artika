import { appendFileSync, existsSync } from 'node:fs';
import { join } from 'node:path';
import type { Climate, HvacStatus } from './hvacGuess.js';

const FILE_NAME = 'artika-nest-compare.csv';
const HEADER = 'time,room,heatTarget,coolTarget,mode,sensors,guess,google\n';
/** Also write a line this often without changes, to show that the recording was running. */
const IDLE_MS = 10 * 60_000;

/** Records the local reading next to Google's answer. An empty field means that reading failed. */
export class CompareLog {
  private readonly path: string;
  private lastLine?: string;
  private lastTime = 0;

  constructor(storageDir: string) {
    this.path = join(storageDir, FILE_NAME);
  }

  add(now: number, climate: Climate | undefined, guess: HvacStatus | undefined, google: HvacStatus | undefined): void {
    const sensors = Object.entries(climate?.sensors ?? {}).map(([id, value]) => `${id}=${value}`).join(' ');
    const line = [climate?.room, climate?.heatTarget, climate?.coolTarget, climate?.mode, sensors, guess, google]
      .map((value) => value ?? '').join(',');
    if (line === this.lastLine && now - this.lastTime < IDLE_MS) return;
    if (!existsSync(this.path)) appendFileSync(this.path, HEADER, { mode: 0o600 });
    appendFileSync(this.path, `${new Date(now).toISOString()},${line}\n`);
    this.lastLine = line;
    this.lastTime = now;
  }
}
