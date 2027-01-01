import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import type { API, DynamicPlatformPlugin, Logging, PlatformAccessory, PlatformConfig } from 'homebridge';
import { Board } from './board.js';
import { addHomeKitRoom, addHomeKitRuleSwitch } from './homekit.js';
import { HvacRule, type RuleState } from './hvacRule.js';
import { GOOGLE_URLS, loadCredentials, NestThermostat } from './nest.js';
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
/** Without news from the thermostat for this long, treat the HVAC as stopped, so fans don't run forever. */
const NEST_STALE_MS = 30 * MINUTE;

export class ArtikaPlatform implements DynamicPlatformPlugin {
  private readonly accessories = new Map<string, PlatformAccessory>();
  private readonly added: PlatformAccessory[] = [];
  private readonly timers: NodeJS.Timeout[] = [];

  constructor(private readonly log: Logging, private readonly config: PlatformConfig, private readonly api: API) {
    api.on('didFinishLaunching', () => {
      this.start().catch((error) => log.error(`Could not start: ${errorText(error)}`));
    });
    api.on('shutdown', () => this.timers.forEach(clearInterval));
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

  private startRule(board: Board): void {
    const storageDir = this.api.user.storagePath();
    const credentials = loadCredentials(storageDir);
    if (!credentials) {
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

    const nest = new NestThermostat(credentials, this.config.nestUrls ?? GOOGLE_URLS);
    let running: boolean | undefined;
    let lastNews = Date.now();
    let failing = false;
    const poll = async () => {
      try {
        running = await nest.isHvacRunning();
        lastNews = Date.now();
        if (failing) this.log.info('The Nest thermostat is back');
        failing = false;
      } catch (error) {
        if (!failing) this.log.warn(`Nest: ${errorText(error)}`);
        failing = true;
      }
    };
    void poll();
    this.every(NEST_POLL_MS, poll);
    this.every(RULE_TICK_MS, async () => {
      if (Date.now() - lastNews > NEST_STALE_MS) running = false;
      if (running !== undefined) await rule.tick(running, Date.now());
    });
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
