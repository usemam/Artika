import type { API, PlatformAccessory, Service } from 'homebridge';
import { toPercent, toSpeed, type Room } from './room.js';

export type GetAccessory = (key: string, name: string) => PlatformAccessory;

/** Shows a room's fan and light in Apple Home. */
export function addHomeKitRoom(api: API, getAccessory: GetAccessory, room: Room): void {
  const { Service: S, Characteristic: C } = api.hap;
  const known = () => {
    if (!room.state) throw new api.hap.HapStatusError(api.hap.HAPStatus.SERVICE_COMMUNICATION_FAILURE);
    return room.state;
  };

  const fan = service(getAccessory(`fan-${room.device}`, `${room.name} Fan`), S.Fanv2, `${room.name} Fan`);
  fan.getCharacteristic(C.Active)
    .onGet(() => Number(known().fanOn))
    .onSet((value) => { known(); room.setFan({ on: value === C.Active.ACTIVE }); });
  fan.getCharacteristic(C.RotationSpeed)
    .onGet(() => toPercent(known().speed))
    .onSet((value) => {
      known();
      const speed = toSpeed(Number(value));
      room.setFan(speed === 0 ? { on: false } : { speed });
    });

  const light = service(getAccessory(`light-${room.device}`, `${room.name} Light`), S.Lightbulb, `${room.name} Light`);
  light.getCharacteristic(C.On)
    .onGet(() => known().lightOn)
    .onSet((value) => { known(); room.setLight(Boolean(value)); });

  room.onChange((state) => {
    fan.updateCharacteristic(C.Active, Number(state.fanOn));
    fan.updateCharacteristic(C.RotationSpeed, toPercent(state.speed));
    light.updateCharacteristic(C.On, state.lightOn);
  });
}

/** A switch that pauses the thermostat rule. */
export function addHomeKitRuleSwitch(
  api: API, getAccessory: GetAccessory, rule: { enabled: boolean; setEnabled(on: boolean): void },
): void {
  const { Service: S, Characteristic: C } = api.hap;
  service(getAccessory('rule', 'Fans Follow Nest'), S.Switch, 'Fans Follow Nest')
    .getCharacteristic(C.On)
    .onGet(() => rule.enabled)
    .onSet((value) => rule.setEnabled(Boolean(value)));
}

function service(accessory: PlatformAccessory, type: any, name: string): Service {
  return accessory.getService(type) ?? accessory.addService(type, name);
}
