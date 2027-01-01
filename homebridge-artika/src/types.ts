/** Device numbers and names are fixed in the firmware (DEVICE_NAMES in artika_codes.h). */
export const ROOMS = [
  { device: 0, name: 'Bedroom' },
  { device: 1, name: 'Dining Room' },
] as const;

/** 1 = low, 2 = medium, 3 = high. */
export type Speed = 1 | 2 | 3;

export interface RoomState {
  fanOn: boolean;
  /** 0 until the board has seen a speed button. */
  speed: 0 | Speed;
  lightOn: boolean;
}

export interface FanTarget {
  on: boolean;
  speed?: Speed;
}

export interface Logger {
  info(message: string): void;
  warn(message: string): void;
  error(message: string): void;
  debug(message: string): void;
}

export const errorText = (error: unknown): string => (error instanceof Error ? error.message : String(error));
