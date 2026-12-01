export interface Capabilities {
  batteryPresent: boolean;
  capacity: number | null;
  charge: "unknown" | "charging" | "discharging" | "full" | "not-charging";
  ledCount: number;
  playerLedMask?: number;
  lightbar?: {red:number;green:number;blue:number;enabled:boolean};
  rumble: "unknown" | "not-reported" | "advertised";
  effectSlots: number | null;
  writeEnabled: false;
}

export function validCapabilities(value: Capabilities): boolean {
  return !!value && typeof value.batteryPresent === "boolean" &&
    (value.capacity === null || (Number.isInteger(value.capacity) && value.capacity >= 0 && value.capacity <= 100)) &&
    ["unknown", "charging", "discharging", "full", "not-charging"].includes(value.charge) &&
    (value.batteryPresent || (value.capacity === null && value.charge === "unknown")) &&
    Number.isInteger(value.ledCount) && value.ledCount >= 0 && value.ledCount <= 256 &&
    (value.playerLedMask===undefined||(Number.isInteger(value.playerLedMask)&&value.playerLedMask>=0&&value.playerLedMask<=15&&value.ledCount>=4)) &&
    (value.lightbar===undefined||(!!value.lightbar&&typeof value.lightbar==="object"&&!Array.isArray(value.lightbar)&&Object.keys(value.lightbar).length===4&&[value.lightbar.red,value.lightbar.green,value.lightbar.blue].every(n=>Number.isInteger(n)&&n>=0&&n<=255)&&typeof value.lightbar.enabled==="boolean"&&value.ledCount>=4&&value.playerLedMask===undefined)) &&
    ["unknown", "not-reported", "advertised"].includes(value.rumble) &&
    (value.effectSlots === null || (Number.isInteger(value.effectSlots) && value.effectSlots >= 0 && value.effectSlots <= 2147483647)) &&
    (value.rumble !== "unknown" || value.effectSlots === null) &&
    value.writeEnabled === false;
}
