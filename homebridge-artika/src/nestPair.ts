#!/usr/bin/env node
// Pairs the Nest thermostat on the home network. Run it once on the Raspberry Pi:
//   artika-nest-pair <Homebridge storage folder> [remove]
import { createInterface } from 'node:readline/promises';
import { LocalNest } from './nestLocal.js';
import { errorText } from './types.js';

async function main(): Promise<void> {
  const [storageDir, action] = process.argv.slice(2);
  if (!storageDir || (action && action !== 'remove')) {
    throw new Error('Usage: artika-nest-pair <Homebridge storage folder> [remove]');
  }
  const nest = await LocalNest.open(storageDir);
  try {
    if (action === 'remove') {
      if (!nest.paired) throw new Error('There is no pairing to remove');
      await nest.unpair();
      console.log('Pairing removed.');
      return;
    }
    if (!nest.paired) {
      const input = createInterface({ input: process.stdin, output: process.stdout });
      const code = await input.question('Pairing code from the thermostat (Settings > Matter): ');
      input.close();
      console.log('Looking for the thermostat. This can take a minute or two...');
      await nest.pair(code);
    }
    const { room, heatTarget, coolTarget } = await nest.read();
    console.log(`Paired. Room ${room} °C, heat to ${heatTarget ?? '-'} °C, cool to ${coolTarget ?? '-'} °C.`);
  } finally {
    await nest.close();
  }
}

main().catch((error) => {
  console.error(errorText(error));
  process.exitCode = 1;
}).finally(() => process.exit());
