export interface Capabilities {
  batteryPresent: boolean;
  capacity: number | null;
  charge: "unknown" | "charging" | "discharging" | "full" | "not-charging";
  ledCount: number;
  playerLedMask?: number;
  lightbar?: {red:number;green:number;blue:number;enabled:boolean};
  dualsenseLeds?: {lightbar?:{red:number;green:number;blue:number;brightness:number};playerMask?:number};
  playstationVersions?: {firmware?:string;hardware?:string};
  auxiliary?: {accelerometer?:true;gyroscope?:true;touchpad?:"integrated"|"separate"};
  rumble: "unknown" | "not-reported" | "advertised";
  effectSlots: number | null;
  writeEnabled: false;
}
function validDualsenseLeds(value:NonNullable<Capabilities["dualsenseLeds"]>,count:number):boolean {
  if(!value||typeof value!=="object"||Array.isArray(value)||Object.keys(value).some(k=>k!=="lightbar"&&k!=="playerMask"))return false;
  let required=0;
  if(value.lightbar!==undefined){
    const rgb=value.lightbar;
    if(!rgb||typeof rgb!=="object"||Array.isArray(rgb)||Object.keys(rgb).length!==4||![rgb.red,rgb.green,rgb.blue,rgb.brightness].every(n=>Number.isInteger(n)&&n>=0&&n<=255))return false;
    required++;
  }
  if(value.playerMask!==undefined){if(!Number.isInteger(value.playerMask)||value.playerMask<0||value.playerMask>31)return false;required+=5;}
  return required>0&&count>=required;
}

function validAuxiliary(value:unknown):boolean {
  if(!value||typeof value!=="object"||Array.isArray(value))return false;
  const c=value as Record<string,unknown>,keys=Object.keys(c);
  return keys.length>0&&keys.every(k=>k==="touchpad"?(c[k]==="integrated"||c[k]==="separate"):(k==="accelerometer"||k==="gyroscope")&&c[k]===true)&&
    (c.touchpad!=="integrated"||(!c.accelerometer&&!c.gyroscope));
}
function validVersions(value:unknown):boolean {
  if(!value||typeof value!=="object"||Array.isArray(value))return false;
  const c=value as Record<string,unknown>,keys=Object.keys(c);
  return keys.length>0&&keys.every(k=>(k==="firmware"||k==="hardware")&&typeof c[k]==="string"&&/^0x[0-9a-f]{8}$/.test(c[k] as string));
}
export function validCapabilities(value: Capabilities): boolean {
  return !!value && typeof value.batteryPresent === "boolean" &&
    (value.capacity === null || (Number.isInteger(value.capacity) && value.capacity >= 0 && value.capacity <= 100)) &&
    ["unknown", "charging", "discharging", "full", "not-charging"].includes(value.charge) &&
    (value.batteryPresent || (value.capacity === null && value.charge === "unknown")) &&
    Number.isInteger(value.ledCount) && value.ledCount >= 0 && value.ledCount <= 256 &&
    (value.playerLedMask===undefined||(Number.isInteger(value.playerLedMask)&&value.playerLedMask>=0&&value.playerLedMask<=15&&value.ledCount>=4)) &&
    (value.lightbar===undefined||(!!value.lightbar&&typeof value.lightbar==="object"&&!Array.isArray(value.lightbar)&&Object.keys(value.lightbar).length===4&&[value.lightbar.red,value.lightbar.green,value.lightbar.blue].every(n=>Number.isInteger(n)&&n>=0&&n<=255)&&typeof value.lightbar.enabled==="boolean"&&value.ledCount>=4&&value.playerLedMask===undefined)) &&
    (value.dualsenseLeds===undefined||(value.lightbar===undefined&&value.playerLedMask===undefined&&validDualsenseLeds(value.dualsenseLeds,value.ledCount))) &&
    (value.playstationVersions===undefined||validVersions(value.playstationVersions)) &&
    (value.auxiliary===undefined||validAuxiliary(value.auxiliary)) &&
    ["unknown", "not-reported", "advertised"].includes(value.rumble) &&
    (value.effectSlots === null || (Number.isInteger(value.effectSlots) && value.effectSlots >= 0 && value.effectSlots <= 2147483647)) &&
    (value.rumble !== "unknown" || value.effectSlots === null) &&
    value.writeEnabled === false;
}
