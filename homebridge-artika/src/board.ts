import { errorText, type FanTarget, type RoomState } from './types.js';

/** The board answered and refused, for example because a button isn't learned. Trying again won't help. */
export class BoardRefusedError extends Error {}

export interface BoardTiming {
  requestTimeoutMs: number;
  /** Pause after each command, so the fan's receiver sees separate button presses. */
  gapMs: number;
  pollMs: number;
  confirmTimeoutMs: number;
}

const DEFAULT_TIMING: BoardTiming = { requestTimeoutMs: 5000, gapMs: 500, pollMs: 200, confirmTimeoutMs: 4000 };

const sleep = (ms: number) => new Promise<void>((resolve) => setTimeout(resolve, ms));

/**
 * Talks to the ESP32's REST API.
 *
 * The board has room for one waiting command, and a second one replaces it. So commands run one at a
 * time, and each waits until the board's own record shows that the command went out.
 */
export class Board {
  private readonly baseUrl: string;
  private readonly timing: BoardTiming;
  private queue: Promise<unknown> = Promise.resolve();

  constructor(baseUrl: string, timing: Partial<BoardTiming> = {}) {
    this.baseUrl = baseUrl.replace(/\/+$/, '');
    this.timing = { ...DEFAULT_TIMING, ...timing };
  }

  async getState(device: number): Promise<RoomState> {
    const path = `/api/status?device=${device}`;
    const body = await this.request(path).catch((error) => {
      if (error instanceof BoardRefusedError) throw error;
      return this.request(path); // Wi-Fi drops a request now and then, so try once more
    });
    return {
      fanOn: body.fan.power === 'on',
      speed: body.fan.speed,
      lightOn: body.light.power === 'on',
    };
  }

  setLight(device: number, on: boolean): Promise<void> {
    return this.enqueue(() =>
      this.command('/api/light', { device, action: on ? 'on' : 'off' }, device, (s) => s.lightOn === on));
  }

  /** "on" and "off" do nothing when the board already has the fan in that state. */
  setFan(device: number, target: FanTarget): Promise<void> {
    return this.enqueue(async () => {
      await this.command('/api/fan', { device, action: target.on ? 'on' : 'off' }, device, (s) => s.fanOn === target.on);
      if (target.on && target.speed) {
        const value = target.speed;
        await this.command('/api/fan', { device, action: 'speed', value }, device, (s) => s.fanOn && s.speed === value);
      }
    });
  }

  private enqueue<T>(work: () => Promise<T>): Promise<T> {
    const result = this.queue.then(work);
    this.queue = result.catch(() => undefined);
    return result;
  }

  private async command(
    path: string, payload: object, device: number, done: (state: RoomState) => boolean,
  ): Promise<void> {
    try {
      await this.request(path, payload);
    } catch (error) {
      if (error instanceof BoardRefusedError) throw error;
      // The reply got lost, and maybe the command too. Sending it again is safe once the board's
      // record shows that it didn't run: the board ignores "on" and "off" that change nothing.
      if (done(await this.getState(device))) return;
      await this.request(path, payload);
    }
    await sleep(this.timing.gapMs);
    const deadline = Date.now() + this.timing.confirmTimeoutMs;
    while (!done(await this.getState(device))) {
      if (Date.now() > deadline) throw new Error(`The board did not send ${JSON.stringify(payload)}`);
      await sleep(this.timing.pollMs);
    }
  }

  private async request(path: string, payload?: object): Promise<any> {
    let response: Response;
    try {
      response = await fetch(this.baseUrl + path, {
        method: payload ? 'POST' : 'GET',
        headers: payload ? { 'Content-Type': 'application/json' } : undefined,
        body: payload ? JSON.stringify(payload) : undefined,
        signal: AbortSignal.timeout(this.timing.requestTimeoutMs),
      });
    } catch (error) {
      throw new Error(`Can't reach the fan board at ${this.baseUrl}: ${errorText(error)}`);
    }
    const text = await response.text();
    if (!response.ok) throw new BoardRefusedError(`The fan board answered ${response.status}: ${text}`);
    return JSON.parse(text);
  }
}
