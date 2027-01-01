#!/usr/bin/env node
// Connects the Nest thermostat. Run it once on the Raspberry Pi:
//   artika-nest-auth <Homebridge storage folder>
import { createInterface } from 'node:readline/promises';
import { credentialsPath, listThermostats, requestToken, saveCredentials } from './nest.js';
import { errorText } from './types.js';

const REDIRECT = 'https://www.google.com';

async function main(): Promise<void> {
  const storageDir = process.argv[2];
  if (!storageDir) throw new Error('Usage: artika-nest-auth <Homebridge storage folder>');

  const input = createInterface({ input: process.stdin, output: process.stdout });
  const ask = async (question: string) => (await input.question(question)).trim();
  try {
    const projectId = await ask('Device Access project ID: ');
    const clientId = await ask('OAuth client ID: ');
    const clientSecret = await ask('OAuth client secret: ');

    const url = new URL(`https://nestservices.google.com/partnerconnections/${projectId}/auth`);
    url.search = new URLSearchParams({
      redirect_uri: REDIRECT,
      access_type: 'offline',
      prompt: 'consent',
      client_id: clientId,
      response_type: 'code',
      scope: 'https://www.googleapis.com/auth/sdm.service',
    }).toString();
    console.log(`\nOpen this link, allow access to the thermostat, and finish the sign-in:\n\n${url}\n`);
    console.log('You end up on google.com. Copy the whole address from the address bar.\n');

    const code = new URL(await ask('Address: ')).searchParams.get('code');
    if (!code) throw new Error('That address has no sign-in code in it');
    const token = await requestToken({
      client_id: clientId,
      client_secret: clientSecret,
      code,
      grant_type: 'authorization_code',
      redirect_uri: REDIRECT,
    });

    // Google completes the authorization only once the devices were listed
    const thermostats = await listThermostats(projectId, token.access_token);
    if (thermostats.length === 0) throw new Error('Google returned no thermostat. Was it ticked on the consent page?');
    thermostats.forEach((t, i) => console.log(`${i + 1}. ${t.label}`));
    const choice = thermostats.length === 1 ? 1 : Number(await ask('Which thermostat? Number: '));
    const thermostat = thermostats[choice - 1];
    if (!thermostat) throw new Error('There is no thermostat with that number');

    saveCredentials(storageDir, {
      projectId, clientId, clientSecret, refreshToken: token.refresh_token, thermostat: thermostat.id,
    });
    console.log(`\nConnected to ${thermostat.label}. Saved in ${credentialsPath(storageDir)}. Restart Homebridge now.`);
  } finally {
    input.close();
  }
}

main().catch((error) => {
  console.error(`\n${errorText(error)}`);
  process.exitCode = 1;
});
