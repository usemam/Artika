import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import type { API, DynamicPlatformPlugin, Logging, PlatformAccessory, PlatformConfig } from 'homebridge';
import { Board } from './board.js';
import { CompareLog } from './compareLog.js';
import { addHomeKitRoom, addHomeKitRuleSwitch } from './homekit.js';
import { HvacFeed } from './hvacFeed.js';
import { guessHvac, type Climate, type HvacStatus } from './hvacGuess.js';
import { HvacRule, type RuleState } from './hvacRule.js';
import { GOOGLE_URLS, loadCredentials, NestThermostat } from './nest.js';
import type { LocalNest } from './nestLocal.js';
import { Room } from './room.js';
import { errorText, ROOMS } from './types.js';

export const PLUGIN_NAME = 'homebridge-artika';
export const PLATFORM_NAME = 'ArtikaFans';

const SECOND = 1000;
const MINUTE = 60 * SECOND;
const ROOM_REFRESH_MS = 10 * SECOND;
const RULE_TICK_MS = 10 * SECOND;
/** Google allows 10 reads a minute. */
const NEST_POLL_MS = MINUTE;
const LOCAL_POLL_MS = 15 * SECOND;
/** Short Wi-Fi gaps are normal, so warn only after a minute of them. */
const LOCAL_WARN_AFTER = 4;

export class ArtikaPlatform implements DynamicPlatformPlugin {
  private readonly accessories = new Map<string, PlatformAccessory>();
  private readonly added: PlatformAccessory[] = [];
  private readonly timers: NodeJS.Timeout[] = [];
  private stopping = false;

  constructor(private readonly log: Logging, private readonly config: PlatformConfig, private readonly api: API) {
    api.on('didFinishLaunching', () => {
      this.start().catch((error) => log.error(`Could not start: ${errorText(error)}`));
    });
    api.on('shutdown', () => {
      this.stopping = true;
      this.timers.forEach(clearInterval);
    });
  }

  configureAccessory(accessory: PlatformAccessory): void {
    this.accessories.set(accessory.UUID, accessory);
  }

  private async start(): Promise<void> {
    const boardUrl = this.config.boardUrl;
    if (!boardUrl) {
      this.log.error('Set "boardUrl" to the address of the fan board, such as http://192.168.86.37:8080');
      return;
    }
    const board = new Board(boardUrl);
    const rooms = ROOMS.map(({ device, name }) => new Room(device, name, board, this.log));
    rooms.forEach((room) => addHomeKitRoom(this.api, this.getAccessory, room));
    this.startRule(board);
    this.api.registerPlatformAccessories(PLUGIN_NAME, PLATFORM_NAME, this.added);

    const refresh = async () => {
      for (const room of rooms) await room.refresh();
    };
    await refresh();
    this.every(ROOM_REFRESH_MS, refresh);
  }

  /**
   * `nestSource` says where the heating or cooling status comes from:
   * "google" asks Google. "compare" does too, and records what the local reading would have said.
   * "local" goes by the local reading, and records Google's answer if there is a sign-in.
   */
  private startRule(board: Board): void {
    const storageDir = this.api.user.storagePath();
    const source = this.config.nestSource ?? 'google';
    const google = this.startGoogle(storageDir);
    const local = source === 'google' ? undefined : this.startLocal(storageDir, google);
    const feed = source === 'local' ? local : google;
    if (!feed) {
      this.log.info('No Nest sign-in yet, so the fans do not follow the thermostat');
      return;
    }

    const stateFile = join(storageDir, 'artika-rule.json');
    let saved: RuleState | undefined;
    try {
      saved = JSON.parse(readFileSync(stateFile, 'utf8'));
    } catch {
      // First start
    }
    const stopDelayMs = (this.config.stopDelayMinutes ?? 5) * MINUTE;
    const rule = new HvacRule(board, ROOMS, stopDelayMs, this.log, saved,
      (state) => writeFileSync(stateFile, JSON.stringify(state)));
    addHomeKitRuleSwitch(this.api, this.getAccessory, rule);
    this.every(RULE_TICK_MS, async () => {
      const status = feed.current(Date.now());
      if (status !== undefined) await rule.tick(status !== 'OFF', Date.now());
    });
  }

  private startGoogle(storageDir: string): HvacFeed | undefined {
    const credentials = loadCredentials(storageDir);
    if (!credentials) return undefined;
    const nest = new NestThermostat(credentials, this.config.nestUrls ?? GOOGLE_URLS);
    const feed = new HvacFeed('Nest', () => nest.getStatus(), 1, this.log);
    const poll = () => feed.poll(Date.now());
    void poll();
    this.every(NEST_POLL_MS, poll);
    return feed;
  }

  private startLocal(storageDir: string, google: HvacFeed | undefined): HvacFeed {
    const opening = this.openLocal(storageDir);
    const compare = new CompareLog(storageDir);
    let climate: Climate | undefined;
    let guess: HvacStatus = 'OFF';
    const read = async (nest: LocalNest) => {
      climate = undefined;
      const reading = await nest.read();
      climate = reading;
      guess = guessHvac(reading, guess);
      return guess;
    };
    const feed = new HvacFeed('Local Nest', async () => read((await opening)!), LOCAL_WARN_AFTER, this.log);
    const poll = async () => {
      await feed.poll(Date.now());
      if (!this.stopping) compare.add(Date.now(), climate, feed.fresh, google?.fresh);
    };
    // In the background, so that the fans in Apple Home never wait for the thermostat
    void opening.then((nest) => {
      if (!nest || this.stopping) return;
      this.log.info('Reading the Nest on the home network');
      poll().catch((error) => this.log.error(errorText(error)));
      this.every(LOCAL_POLL_MS, poll);
    });
    return feed;
  }

  private async openLocal(storageDir: string): Promise<LocalNest | undefined> {
    try {
      // Loaded only when used, because the Matter library is large
      const { LocalNest } = await import('./nestLocal.js');
      LocalNest.clearLock(storageDir);
      const nest = await LocalNest.open(storageDir);
      if (nest.paired) {
        this.api.on('shutdown', () => void nest.close().catch(() => {}));
        return nest;
      }
      await nest.close();
      this.log.warn('Local Nest: not paired yet. Run the pairing command from the README, then restart Homebridge.');
    } catch (error) {
      this.log.error(`Local Nest: ${errorText(error)}`);
    }
    return undefined;
  }

  /** Runs work on an interval, and skips a turn while the last one is still going. */
  private every(ms: number, work: () => Promise<void>): void {
    let active = false;
    this.timers.push(setInterval(() => {
      if (active) return;
      active = true;
      work()
        .catch((error) => this.log.error(errorText(error)))
        .finally(() => { active = false; });
    }, ms));
  }

  private readonly getAccessory = (key: string, name: string): PlatformAccessory => {
    const uuid = this.api.hap.uuid.generate(`artika-${key}`);
    let accessory = this.accessories.get(uuid);
    if (!accessory) {
      accessory = new this.api.platformAccessory(name, uuid);
      this.accessories.set(uuid, accessory);
      this.added.push(accessory);
    }
    return accessory;
  };
}
