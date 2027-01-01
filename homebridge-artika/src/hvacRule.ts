import { BoardRefusedError } from './board.js';
import { errorText, type FanTarget, type Logger, type RoomState } from './types.js';

const SLOW = 1;

export interface RuleState {
  enabled: boolean;
  /** The heating or cooling run that is being handled right now. */
  running: boolean;
  /** Fans still to be started in this run. */
  pending: number[];
  /** Fans the rule started and will stop. */
  owned: number[];
  /** When to stop the owned fans, in ms since 1970. */
  stopAt?: number;
}

export interface Fans {
  getState(device: number): Promise<RoomState>;
  setFan(device: number, target: FanTarget): Promise<void>;
}

/**
 * Heating or cooling starts: run every fan on slow. It stops: wait, then stop them.
 *
 * A fan that was already running is left alone, and so is one that someone changes or stops while the
 * rule has it running.
 */
export class HvacRule {
  private state: RuleState;
  private readonly troubled = new Set<number>();

  constructor(
    private readonly fans: Fans,
    private readonly rooms: readonly { device: number; name: string }[],
    private readonly stopDelayMs: number,
    private readonly log: Logger,
    saved: Partial<RuleState> | undefined,
    private readonly save: (state: RuleState) => void,
  ) {
    this.state = { enabled: true, running: false, pending: [], owned: [], ...saved };
  }

  get enabled(): boolean {
    return this.state.enabled;
  }

  /** Turning the rule off leaves the fans as they are. */
  setEnabled(enabled: boolean): void {
    if (enabled === this.state.enabled) return;
    this.state = { enabled, running: false, pending: [], owned: [] };
    this.save(this.state);
  }

  /** Call every few seconds, one call at a time. */
  async tick(hvacRunning: boolean, now: number): Promise<void> {
    const state = this.state;
    if (!state.enabled) return;
    const before = JSON.stringify(state);

    if (hvacRunning && !state.running) {
      state.running = true;
      state.stopAt = undefined;
      state.pending = this.rooms.map((room) => room.device);
      this.log.info('Heating or cooling started');
    } else if (!hvacRunning && state.running) {
      state.running = false;
      state.pending = [];
      state.stopAt = state.owned.length > 0 ? now + this.stopDelayMs : undefined;
      this.log.info('Heating or cooling stopped');
    }
    const stopping = state.stopAt !== undefined && now >= state.stopAt;
    // Save first: after a crash halfway, the rule must still know which fans are its own
    if (JSON.stringify(state) !== before) this.save(state);

    for (const { device, name } of this.rooms) {
      if (this.state !== state) return; // Switched off meanwhile
      try {
        if (state.pending.includes(device)) {
          await this.start(state, device, name);
        } else if (state.owned.includes(device)) {
          await this.follow(state, device, name, stopping);
        }
        this.troubled.delete(device);
      } catch (error) {
        if (error instanceof BoardRefusedError) {
          this.log.error(`${name} fan: ${error.message}`);
          this.drop(state, device);
        } else if (!this.troubled.has(device)) {
          this.troubled.add(device);
          this.log.warn(`${name} fan: ${errorText(error)}. Trying again until it works.`);
        }
      }
    }
    if (state.owned.length === 0) state.stopAt = undefined;
    if (this.state === state && JSON.stringify(state) !== before) this.save(state);
  }

  private async start(state: RuleState, device: number, name: string): Promise<void> {
    const fan = await this.fans.getState(device);
    if (!state.owned.includes(device)) {
      if (fan.fanOn) {
        this.log.info(`${name} fan is already running, leaving it alone`);
        this.drop(state, device);
        return;
      }
      state.owned.push(device);
      this.save(state);
    }
    if (!fan.fanOn || fan.speed !== SLOW) {
      await this.fans.setFan(device, { on: true, speed: SLOW });
      this.log.info(`${name} fan started on slow`);
    }
    state.pending = state.pending.filter((d) => d !== device);
  }

  private async follow(state: RuleState, device: number, name: string, stopping: boolean): Promise<void> {
    const fan = await this.fans.getState(device);
    if (!fan.fanOn || fan.speed !== SLOW) {
      this.log.info(`${name} fan was changed by someone, leaving it alone`);
      this.drop(state, device);
    } else if (stopping) {
      await this.fans.setFan(device, { on: false });
      this.log.info(`${name} fan stopped`);
      this.drop(state, device);
    }
  }

  private drop(state: RuleState, device: number): void {
    state.pending = state.pending.filter((d) => d !== device);
    state.owned = state.owned.filter((d) => d !== device);
  }
}
