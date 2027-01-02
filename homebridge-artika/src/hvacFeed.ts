import type { HvacStatus } from './hvacGuess.js';
import { errorText, type Logger } from './types.js';

/** Without news from the thermostat for this long, treat the HVAC as stopped, so fans don't run forever. */
const STALE_MS = 30 * 60_000;

/** Keeps the last known heating or cooling status, and logs when the thermostat goes away and comes back. */
export class HvacFeed {
  private status?: HvacStatus;
  private lastNews?: number;
  private failures = 0;

  constructor(
    private readonly name: string,
    private readonly read: () => Promise<HvacStatus>,
    private readonly warnAfter: number,
    private readonly log: Logger,
  ) {}

  async poll(now: number): Promise<void> {
    this.lastNews ??= now;
    try {
      this.status = await this.read();
      this.lastNews = now;
      if (this.failures >= this.warnAfter) this.log.info(`${this.name} is back`);
      this.failures = 0;
    } catch (error) {
      if (++this.failures === this.warnAfter) this.log.warn(`${this.name}: ${errorText(error)}`);
    }
  }

  /** The status the fans go by, or undefined while nothing is known yet. */
  current(now: number): HvacStatus | undefined {
    return this.lastNews !== undefined && now - this.lastNews > STALE_MS ? 'OFF' : this.status;
  }

  /** The status from the last reading, or undefined if that one failed. */
  get fresh(): HvacStatus | undefined {
    return this.failures === 0 ? this.status : undefined;
  }
}
