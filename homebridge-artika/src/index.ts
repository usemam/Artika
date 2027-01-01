import type { API } from 'homebridge';
import { ArtikaPlatform, PLATFORM_NAME } from './platform.js';

export default (api: API): void => {
  api.registerPlatform(PLATFORM_NAME, ArtikaPlatform);
};
