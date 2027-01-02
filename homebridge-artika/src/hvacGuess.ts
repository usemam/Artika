/** What the Nest shares on the home network. Temperatures are in °C. */
export interface Climate {
  /** The temperature the thermostat goes by. */
  room: number;
  /** Matter's SystemMode: 0 off, 1 heat and cool, 3 cool, 4 heat. */
  mode: number;
  heatTarget?: number;
  coolTarget?: number;
  /** Single sensors by their number in the Nest: 2 is built in, 101 and up are Nest Temperature Sensors. */
  sensors: Record<string, number>;
}

export type HvacStatus = 'OFF' | 'HEATING' | 'COOLING';

const AUTO = 1;
const COOL = 3;
const HEAT = 4;
/** How far past the target the room must be before heating or cooling counts as started or stopped. */
const MARGIN = 0.1;

/**
 * The Nest doesn't share whether it is heating or cooling, so this works it out from the temperatures: it starts
 * when the room is on the wrong side of the target, and goes on until the room is past it.
 */
export function guessHvac(climate: Climate, last: HvacStatus): HvacStatus {
  const { room, mode, heatTarget, coolTarget } = climate;
  // Hundredths, so that rounding in the computer doesn't matter
  const past = (degrees: number) => Math.round(degrees * 100) >= Math.round(MARGIN * 100);

  if ((mode === HEAT || mode === AUTO) && heatTarget !== undefined) {
    if (past(heatTarget - room) || (last === 'HEATING' && !past(room - heatTarget))) return 'HEATING';
  }
  if ((mode === COOL || mode === AUTO) && coolTarget !== undefined) {
    if (past(room - coolTarget) || (last === 'COOLING' && !past(coolTarget - room))) return 'COOLING';
  }
  return 'OFF';
}
