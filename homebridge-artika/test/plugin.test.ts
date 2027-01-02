import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import type { AddressInfo } from 'node:net';
import { afterEach, beforeEach, test } from 'node:test';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { Board, BoardRefusedError } from '../src/board.js';
import { CompareLog } from '../src/compareLog.js';
import { HvacFeed } from '../src/hvacFeed.js';
import { guessHvac, type Climate, type HvacStatus } from '../src/hvacGuess.js';
import { HvacRule, type RuleState } from '../src/hvacRule.js';
import { NestThermostat } from '../src/nest.js';
import { Room, toPercent, toSpeed } from '../src/room.js';
import { ROOMS } from '../src/types.js';
import { FakeBoard } from './fakeBoard.js';

const MINUTE = 60_000;
const quiet = { info() {}, warn() {}, error() {}, debug() {} };

let fake: FakeBoard;
let board: Board;
let saved: RuleState | undefined;
const newRule = () => new HvacRule(board, ROOMS, 5 * MINUTE, quiet, saved,
  (state) => { saved = JSON.parse(JSON.stringify(state)); });

beforeEach(async () => {
  fake = new FakeBoard();
  board = new Board(await fake.start(), { requestTimeoutMs: 100, gapMs: 5, pollMs: 5, confirmTimeoutMs: 300 });
  saved = undefined;
});
afterEach(() => fake.stop());

test('commands sent together all go out, in order', async () => {
  await Promise.all([
    board.setFan(0, { on: true, speed: 3 }),
    board.setLight(0, true),
    board.setFan(1, { on: true }),
  ]);
  assert.deepEqual(fake.sent, ['0 fan', '0 speed 3', '0 light', '1 fan']);
});

test('on/off and speed from a home app become one change', async () => {
  const room = new Room(0, 'Bedroom', board, quiet);
  const changed = new Promise<void>((resolve) => room.onChange(() => resolve()));
  room.setFan({ on: true });
  room.setFan({ speed: 2 });
  await changed;
  assert.deepEqual(fake.sent, ['0 fan', '0 speed 2']);
  room.setFan({ on: false });
  room.setFan({ speed: 1 });
  await new Promise<void>((resolve) => room.onChange(() => resolve()));
  assert.equal(fake.rooms[0]!.fanOn, false);
});

test('a lost request is sent again, without pressing a toggle twice', async () => {
  fake.lose = 1;
  assert.equal((await board.getState(0)).fanOn, false);
  fake.lose = 1; // Never arrives
  await board.setLight(0, true);
  fake.lose = 1; // Arrives, but the reply is lost
  fake.lateRuns = true;
  await board.setFan(0, { on: true });
  assert.deepEqual(fake.sent, ['0 light', '0 fan']);
});

test('a room keeps its state through short gaps and warns once in a long one', async () => {
  const warnings: string[] = [];
  const room = new Room(0, 'Bedroom', board, { ...quiet, warn: (message) => warnings.push(message) });
  await room.refresh();
  fake.lose = 4; // Two refreshes, each with its second try
  await room.refresh();
  await room.refresh();
  assert.ok(room.state);
  await room.refresh();
  assert.equal(warnings.length, 0);
  fake.lose = 8;
  for (let i = 0; i < 4; i++) await room.refresh();
  assert.equal(room.state, undefined);
  assert.equal(warnings.length, 1);
  await room.refresh();
  assert.ok(room.state);
});

test('percent and speed agree', () => {
  assert.deepEqual([0, 1, 33, 66, 100].map(toSpeed), [0, 1, 1, 2, 3]);
  assert.deepEqual([1, 2, 3].map((s) => toSpeed(toPercent(s))), [1, 2, 3]);
});

test('both fans run on slow and stop 5 minutes after the HVAC', async () => {
  const rule = newRule();
  await rule.tick(true, 0);
  assert.deepEqual(fake.sent, ['0 fan', '0 speed 1', '1 fan', '1 speed 1']);
  await rule.tick(true, 10 * MINUTE);
  await rule.tick(false, 20 * MINUTE);
  await rule.tick(false, 25 * MINUTE - 1);
  assert.equal(fake.sent.length, 4);
  await rule.tick(false, 25 * MINUTE);
  assert.deepEqual(fake.rooms.map((r) => r.fanOn), [false, false]);
  await rule.tick(false, 60 * MINUTE);
  assert.equal(fake.sent.length, 6);
});

test('a new run within the 5 minutes keeps the fans going', async () => {
  const rule = newRule();
  await rule.tick(true, 0);
  await rule.tick(false, 10 * MINUTE);
  await rule.tick(true, 12 * MINUTE);
  await rule.tick(true, 16 * MINUTE);
  assert.equal(fake.sent.length, 4);
  await rule.tick(false, 20 * MINUTE);
  await rule.tick(false, 25 * MINUTE);
  assert.deepEqual(fake.rooms.map((r) => r.fanOn), [false, false]);
});

test('a fan that was already running is left alone', async () => {
  Object.assign(fake.rooms[0]!, { fanOn: true, speed: 3 });
  const rule = newRule();
  await rule.tick(true, 0);
  await rule.tick(false, MINUTE);
  await rule.tick(false, 6 * MINUTE);
  assert.deepEqual(fake.sent, ['1 fan', '1 speed 1', '1 fan']);
  assert.deepEqual(fake.rooms[0], { fanOn: true, speed: 3, lightOn: false });
});

test('a fan that someone changes or stops is not touched again', async () => {
  const rule = newRule();
  await rule.tick(true, 0);
  fake.rooms[0]!.speed = 2;
  fake.rooms[1]!.fanOn = false;
  await rule.tick(true, MINUTE);
  await rule.tick(false, 2 * MINUTE);
  await rule.tick(false, 7 * MINUTE);
  assert.equal(fake.sent.length, 4);
  assert.equal(fake.rooms[0]!.fanOn, true);
});

test('the stop survives a restart', async () => {
  await newRule().tick(true, 0);
  await newRule().tick(false, 10 * MINUTE);
  await newRule().tick(false, 15 * MINUTE);
  assert.deepEqual(fake.rooms.map((r) => r.fanOn), [false, false]);
});

test('an unreachable board is tried again, a refusal is not', async () => {
  const getState = board.getState.bind(board);
  const rule = newRule();
  board.getState = async () => { throw new Error('offline'); };
  await rule.tick(true, 0);
  assert.deepEqual(saved!.pending, [0, 1]);
  board.getState = getState;
  await rule.tick(true, 10_000);
  assert.equal(fake.sent.length, 4);

  fake.refuse = true;
  await assert.rejects(board.setLight(0, true), BoardRefusedError);
  await rule.tick(false, MINUTE);
  await rule.tick(false, 6 * MINUTE);
  assert.deepEqual(saved!.owned, []);
});

test('a paused rule does nothing', async () => {
  const rule = newRule();
  rule.setEnabled(false);
  await rule.tick(true, 0);
  assert.deepEqual(fake.sent, []);
  assert.equal(newRule().enabled, false);
});

test('reads the thermostat and renews the sign-in', async () => {
  let traits: object = {};
  let tokens = 0;
  const google = createServer((request, response) => {
    const body = request.url === '/token'
      ? { access_token: `t${++tokens}`, expires_in: 3599 }
      : { traits };
    if (request.url !== '/token') {
      assert.equal(request.url, '/v1/enterprises/p/devices/d');
      assert.equal(request.headers.authorization, `Bearer t${tokens}`);
    }
    response.end(JSON.stringify(body));
  });
  await new Promise<void>((resolve) => google.listen(0, '127.0.0.1', resolve));
  const base = `http://127.0.0.1:${(google.address() as AddressInfo).port}`;
  const nest = new NestThermostat(
    { projectId: 'p', clientId: 'c', clientSecret: 's', refreshToken: 'r', thermostat: 'enterprises/p/devices/d' },
    { token: `${base}/token`, api: `${base}/v1` });
  try {
    for (const status of ['OFF', 'HEATING', 'COOLING']) {
      traits = { 'sdm.devices.traits.ThermostatHvac': { status } };
      assert.equal(await nest.getStatus(), status);
    }
    assert.equal(tokens, 1);
    traits = { 'sdm.devices.traits.Connectivity': { status: 'OFFLINE' }, 'sdm.devices.traits.ThermostatHvac': { status: 'HEATING' } };
    await assert.rejects(nest.getStatus(), /offline/);
  } finally {
    google.close();
    google.closeAllConnections();
  }
});

const climate = (room: number, heatTarget = 21, coolTarget = 25.5, mode = 4): Climate =>
  ({ room, heatTarget, coolTarget, mode, sensors: { 2: 20.85, 101: 21.7 } });

test('the guess follows a heating run from the real thermostat', () => {
  let status: HvacStatus = 'OFF';
  const seen = [[21.36, 21.11], [21.36, 21.49], [21.36, 21.33], [21.53, 21.27]].map(([room, target]) =>
    (status = guessHvac(climate(room!, target!), status)));
  assert.deepEqual(seen, ['OFF', 'HEATING', 'HEATING', 'OFF']);
});

test('the guess keeps going between the margins and respects the mode', () => {
  assert.equal(guessHvac(climate(20.95), 'OFF'), 'OFF');
  assert.equal(guessHvac(climate(20.95), 'HEATING'), 'HEATING');
  assert.equal(guessHvac(climate(21.1), 'HEATING'), 'OFF');
  assert.equal(guessHvac(climate(18, 21, 25.5, 0), 'HEATING'), 'OFF');
  assert.equal(guessHvac(climate(27, 21, 25.5, 4), 'OFF'), 'OFF');
  assert.equal(guessHvac(climate(18, 21, 25.5, 3), 'OFF'), 'OFF');
  assert.equal(guessHvac(climate(25.6, 21, 25.5, 3), 'OFF'), 'COOLING');
  assert.equal(guessHvac(climate(25.6, 21, 25.5, 1), 'HEATING'), 'COOLING');
  assert.equal(guessHvac(climate(20.9, 21, 25.5, 1), 'OFF'), 'HEATING');
});

test('a thermostat that stays away counts as off after 30 minutes', async () => {
  const messages: string[] = [];
  const log = { ...quiet, info: (m: string) => messages.push(m), warn: (m: string) => messages.push(m) };
  let fail = false;
  const feed = new HvacFeed('Nest', async () => {
    if (fail) throw new Error('offline');
    return 'HEATING';
  }, 2, log);
  assert.equal(feed.current(0), undefined);
  await feed.poll(0);
  fail = true;
  await feed.poll(MINUTE);
  assert.deepEqual(messages, []);
  assert.equal(feed.fresh, undefined);
  await feed.poll(2 * MINUTE);
  await feed.poll(3 * MINUTE);
  assert.equal(feed.current(30 * MINUTE), 'HEATING');
  assert.equal(feed.current(30 * MINUTE + 1), 'OFF');
  fail = false;
  await feed.poll(31 * MINUTE);
  assert.equal(feed.current(31 * MINUTE), 'HEATING');
  assert.deepEqual(messages, ['Nest: offline', 'Nest is back']);
});

test('the comparison has a line for each change and one every 10 minutes', () => {
  const folder = mkdtempSync(join(tmpdir(), 'artika-'));
  try {
    const compare = new CompareLog(folder);
    compare.add(0, climate(20.5), 'HEATING', 'OFF');
    compare.add(15_000, climate(20.5), 'HEATING', 'OFF');
    compare.add(30_000, climate(20.5), 'HEATING', 'HEATING');
    compare.add(45_000, undefined, undefined, undefined);
    compare.add(10 * MINUTE + 45_000, undefined, undefined, undefined);
    assert.deepEqual(readFileSync(join(folder, 'artika-nest-compare.csv'), 'utf8').trim().split('\n'), [
      'time,room,heatTarget,coolTarget,mode,sensors,guess,google',
      '1970-01-01T00:00:00.000Z,20.5,21,25.5,4,2=20.85 101=21.7,HEATING,OFF',
      '1970-01-01T00:00:30.000Z,20.5,21,25.5,4,2=20.85 101=21.7,HEATING,HEATING',
      '1970-01-01T00:00:45.000Z,,,,,,,',
      '1970-01-01T00:10:45.000Z,,,,,,,',
    ]);
  } finally {
    rmSync(folder, { recursive: true });
  }
});
