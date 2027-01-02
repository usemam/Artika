import type { Board } from './board.js';
import { errorText, type FanTarget, type Logger, type RoomState } from './types.js';

/** Home apps send on/off and speed as separate writes, so wait this long for the rest. */
const COLLECT_MS = 100;

/** Failed refreshes in a row before the room shows as not responding. Short Wi-Fi gaps are normal. */
const MAX_FAILURES = 3;

/** One room's fan and light: what the home apps read, and where their commands go. */
export class Room {
  state: RoomState | undefined;
  private busy = 0;
  private failures = 0;
  private fanTarget: FanTarget | undefined;
  private readonly listeners: ((state: RoomState) => void)[] = [];

  constructor(
    readonly device: number,
    readonly name: string,
    private readonly board: Board,
    private readonly log: Logger,
  ) {}

  onChange(listener: (state: RoomState) => void): void {
    this.listeners.push(listener);
  }

  async refresh(): Promise<void> {
    if (this.busy > 0) return;
    try {
      const state = await this.board.getState(this.device);
      if (this.busy > 0) return; // A command started meanwhile, so this is out of date
      if (this.failures >= MAX_FAILURES) this.log.info(`${this.name}: the fan board is back`);
      this.failures = 0;
      this.state = state;
      this.listeners.forEach((listener) => listener(state));
    } catch (error) {
      this.failures++;
      this.log.debug(`${this.name}: refresh ${this.failures} failed: ${errorText(error)}`);
      if (this.failures !== MAX_FAILURES) return;
      this.log.warn(`${this.name}: ${errorText(error)}`);
      this.state = undefined;
    }
  }

  setLight(on: boolean): void {
    void this.run(() => this.board.setLight(this.device, on));
  }

  setFan(target: Partial<FanTarget>): void {
    const waiting = this.fanTarget;
    // A speed means "on", unless the same change also says "off"
    const on = target.on ?? waiting?.on ?? true;
    this.fanTarget = { on, speed: target.speed ?? waiting?.speed };
    if (waiting) return;
    void this.run(async () => {
      await new Promise((resolve) => setTimeout(resolve, COLLECT_MS));
      const collected = this.fanTarget!;
      this.fanTarget = undefined;
      await this.board.setFan(this.device, collected);
    });
  }

  private async run(command: () => Promise<void>): Promise<void> {
    this.busy++;
    try {
      await command();
    } catch (error) {
      this.log.error(`${this.name}: ${errorText(error)}`);
    } finally {
      this.busy--;
    }
    await this.refresh();
  }
}

/** Percent from a home app to one of the three speeds. 0 means off. */
export const toSpeed = (percent: number): 0 | 1 | 2 | 3 =>
  (percent <= 0 ? 0 : percent < 50 ? 1 : percent < 84 ? 2 : 3);

/** Low is also shown while the board doesn't know the speed yet. */
export const toPercent = (speed: number): number => [33, 33, 66, 100][speed] ?? 33;
