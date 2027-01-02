import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import type { HvacStatus } from './hvacGuess.js';

export interface NestCredentials {
  projectId: string;
  clientId: string;
  clientSecret: string;
  refreshToken: string;
  /** Full name of the thermostat: enterprises/<project>/devices/<id>. */
  thermostat: string;
}

export interface NestUrls {
  token: string;
  api: string;
}

export const GOOGLE_URLS: NestUrls = {
  token: 'https://oauth2.googleapis.com/token',
  api: 'https://smartdevicemanagement.googleapis.com/v1',
};

const FILE_NAME = 'artika-nest.json';
const THERMOSTAT_TYPE = 'sdm.devices.types.THERMOSTAT';
const TIMEOUT_MS = 15000;

export const credentialsPath = (storageDir: string) => join(storageDir, FILE_NAME);

export function loadCredentials(storageDir: string): NestCredentials | undefined {
  try {
    return JSON.parse(readFileSync(credentialsPath(storageDir), 'utf8'));
  } catch (error) {
    if ((error as NodeJS.ErrnoException).code === 'ENOENT') return undefined;
    throw error;
  }
}

export function saveCredentials(storageDir: string, credentials: NestCredentials): void {
  writeFileSync(credentialsPath(storageDir), JSON.stringify(credentials, null, 2), { mode: 0o600 });
}

async function readJson(response: Response, what: string): Promise<any> {
  const body = await response.json().catch(() => ({})) as any;
  if (response.ok) return body;
  const detail = body.error_description ?? body.error?.message ?? body.error ?? '';
  const hint = body.error === 'invalid_grant' ? ' Run the Nest sign-in again.' : '';
  throw new Error(`${what} failed (${response.status}). ${detail}${hint}`);
}

export async function requestToken(params: Record<string, string>, urls: NestUrls = GOOGLE_URLS): Promise<any> {
  const response = await fetch(urls.token, {
    method: 'POST',
    body: new URLSearchParams(params),
    signal: AbortSignal.timeout(TIMEOUT_MS),
  });
  return readJson(response, 'Google sign-in');
}

export async function listThermostats(
  projectId: string, accessToken: string, urls: NestUrls = GOOGLE_URLS,
): Promise<{ id: string; label: string }[]> {
  const response = await fetch(`${urls.api}/enterprises/${projectId}/devices`, {
    headers: { Authorization: `Bearer ${accessToken}` },
    signal: AbortSignal.timeout(TIMEOUT_MS),
  });
  const body = await readJson(response, 'Listing Nest devices');
  return (body.devices ?? [])
    .filter((device: any) => device.type === THERMOSTAT_TYPE)
    .map((device: any) => ({
      id: device.name,
      label: device.traits?.['sdm.devices.traits.Info']?.customName
        || device.parentRelations?.[0]?.displayName || 'Thermostat',
    }));
}

/** Reads from Google's Smart Device Management API whether the HVAC is heating or cooling right now. */
export class NestThermostat {
  private accessToken = '';
  private expiresAt = 0;

  constructor(private readonly credentials: NestCredentials, private readonly urls: NestUrls = GOOGLE_URLS) {}

  async getStatus(): Promise<HvacStatus> {
    const response = await fetch(`${this.urls.api}/${this.credentials.thermostat}`, {
      headers: { Authorization: `Bearer ${await this.getAccessToken()}` },
      signal: AbortSignal.timeout(TIMEOUT_MS),
    });
    if (response.status === 401) this.expiresAt = 0;
    const { traits } = await readJson(response, 'Reading the thermostat');
    if (traits?.['sdm.devices.traits.Connectivity']?.status === 'OFFLINE') {
      throw new Error('The thermostat is offline');
    }
    const status = traits?.['sdm.devices.traits.ThermostatHvac']?.status;
    if (status !== 'OFF' && status !== 'HEATING' && status !== 'COOLING') {
      throw new Error(`The thermostat reported an unknown HVAC status: ${status}`);
    }
    return status;
  }

  private async getAccessToken(): Promise<string> {
    if (Date.now() >= this.expiresAt) {
      const token = await requestToken({
        client_id: this.credentials.clientId,
        client_secret: this.credentials.clientSecret,
        refresh_token: this.credentials.refreshToken,
        grant_type: 'refresh_token',
      }, this.urls);
      this.accessToken = token.access_token;
      this.expiresAt = Date.now() + (token.expires_in - 60) * 1000;
    }
    return this.accessToken;
  }
}
