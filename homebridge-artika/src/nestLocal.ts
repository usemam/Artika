import { rmSync } from 'node:fs';
import { join } from 'node:path';
import { type Duration, Environment, Logger, ServerNode } from '@matter/main';
import { ControllerBehavior } from '@matter/main/node';
import { type ClientRead, Read } from '@matter/main/protocol';
import { AttributeId, ClusterId, ManualPairingCodeCodec } from '@matter/main/types';
import type { Climate } from './hvacGuess.js';

const ID = 'nest';
const READ_TIMEOUT_MS = 12_000;
const PAIRING_TIMEOUT_MS = 120_000;

const THERMOSTAT = ClusterId(0x201);
const TEMPERATURE = ClusterId(0x402);
const ROOM = AttributeId(0x0);
const COOL_TARGET = AttributeId(0x11);
const HEAT_TARGET = AttributeId(0x12);
const MODE = AttributeId(0x1c);
const MEASURED = AttributeId(0x0);

const WANTED: ClientRead = {
  ...Read({
    attributes: [
      ...[ROOM, COOL_TARGET, HEAT_TARGET, MODE].map((attributeId) => ({ clusterId: THERMOSTAT, attributeId })),
      { clusterId: TEMPERATURE, attributeId: MEASURED },
    ],
  }),
  // Without this, only values that changed since the last read come back
  includeKnownVersions: true,
};

const degrees = (value: unknown): number | undefined => (typeof value === 'number' ? value / 100 : undefined);

async function createNode() {
  return ServerNode.create(ServerNode.RootEndpoint.with(ControllerBehavior), {
    id: ID,
    network: { port: 0, ble: false },
    commissioning: { enabled: false },
    controller: { adminFabricLabel: 'Artika fans' },
    subscriptions: { persistenceEnabled: false },
  });
}

/** Reads the Nest over Matter, on the home network only. It never changes anything on the thermostat. */
export class LocalNest {
  private constructor(private readonly node: Awaited<ReturnType<typeof createNode>>) {}

  /** The pairing keys live in `artika-matter` in the Homebridge folder. Only one process can have them open. */
  static async open(storageDir: string): Promise<LocalNest> {
    const { vars } = Environment.default;
    vars.set('storage.path', join(storageDir, 'artika-matter'));
    // Homebridge handles these
    vars.set('runtime.signals', false);
    vars.set('runtime.exitcode', false);
    vars.set('runtime.unhandlederrors', false);
    Logger.level = 'fatal';
    const node = await createNode();
    try {
      await node.start();
    } catch (error) {
      await node.close().catch(() => {});
      throw error;
    }
    return new LocalNest(node);
  }

  /**
   * After a power cut the lock stays behind. The library compares process numbers to notice that, but in a
   * container the same number soon belongs to another process. Only Homebridge itself may call this.
   */
  static clearLock(storageDir: string): void {
    for (const file of ['matter.lock', 'matter.pid']) {
      rmSync(join(storageDir, 'artika-matter', ID, file), { force: true });
    }
  }

  get paired(): boolean {
    return this.node.peers.commissioned.length > 0;
  }

  async pair(code: string): Promise<void> {
    const { shortDiscriminator, passcode } = ManualPairingCodeCodec.decode(code.replace(/\D/g, ''));
    await this.node.peers.commission({
      shortDiscriminator,
      passcode,
      timeout: PAIRING_TIMEOUT_MS as Duration,
      autoSubscribe: false,
      discoveryCapabilities: { ble: false, onIpNetwork: true },
      // The certificate check needs the internet. The code from the thermostat's own screen is proof enough.
      onAttestationFailure: () => true,
    });
  }

  async unpair(): Promise<void> {
    await this.node.peers.commissioned[0]?.decommission();
  }

  async read(): Promise<Climate> {
    const [peer] = this.node.peers.commissioned;
    if (!peer) throw new Error('The thermostat is not paired');
    const thermostat = new Map<number, unknown>();
    const sensors: Record<string, number> = {};
    const request: ClientRead = { ...WANTED, abort: AbortSignal.timeout(READ_TIMEOUT_MS) };
    for await (const chunk of peer.interaction.read(request)) {
      for await (const report of chunk) {
        if (report.kind !== 'attr-value') continue;
        const { endpointId, clusterId, attributeId } = report.path;
        if (clusterId === THERMOSTAT) {
          thermostat.set(attributeId, report.value);
        } else {
          const value = degrees(report.value);
          if (value !== undefined) sensors[endpointId] = value;
        }
      }
    }
    const room = degrees(thermostat.get(ROOM));
    const mode = thermostat.get(MODE);
    if (room === undefined || typeof mode !== 'number') throw new Error('The thermostat sent no temperature or mode');
    return {
      room,
      mode,
      heatTarget: degrees(thermostat.get(HEAT_TARGET)),
      coolTarget: degrees(thermostat.get(COOL_TARGET)),
      sensors,
    };
  }

  close(): Promise<void> {
    return this.node.close();
  }
}
