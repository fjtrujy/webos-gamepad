import {sameInput} from "./controller-identity";
import {validCapabilities,type Capabilities} from "./capabilities";
import type {NativeInput} from "./management";

export const CAPABILITY_POLL_MS=15000;
export const CAPABILITY_MAX_AGE_MS=30000;
export type CapabilityReading =
  {state:"reading"|"unavailable"|"changed"|"paused"|"stale"} |
  {state:"fresh";caps:Capabilities;sampledAt:number};
export interface CapabilityIO {
  listNativeInputs():Promise<NativeInput[]>;
  readCapabilities(input:NativeInput):Promise<Capabilities>;
}
function exact(input:NativeInput,devices:NativeInput[]):boolean {
  const matches=devices.filter(d=>d.event===input.event||d.sysfs===input.sysfs);
  return matches.length===1&&sameInput(matches[0],input);
}
// A new sample never silently adopts a replacement controller. Checking
// the list twice reduces, but cannot eliminate, same-identity reuse races.
export async function readFreshCapabilities(input:NativeInput,io:CapabilityIO,
    active:()=>boolean,clock:()=>number):Promise<CapabilityReading> {
  const start=clock();
  try{
    if(!active())return {state:"paused"};
    if(!exact(input,await io.listNativeInputs()))return {state:"changed"};
    if(!active())return {state:"paused"};
    const caps=await io.readCapabilities(input);
    if(!active())return {state:"paused"};
    if(!exact(input,await io.listNativeInputs()))return {state:"changed"};
    if(!active())return {state:"paused"};
    const now=clock();
    if(!Number.isFinite(start)||!Number.isFinite(now)||now<start||now-start>=CAPABILITY_MAX_AGE_MS)return {state:"stale"};
    if(!validCapabilities(caps))return {state:"unavailable"};
    // Timestamp at beginning, not end, of sampling to bound observed age.
    return {state:"fresh",caps,sampledAt:start};
  }catch(_){return {state:active()?"unavailable":"paused"};}
}
export function currentCapabilities(reading:CapabilityReading,now:number):CapabilityReading {
  if(reading.state==="fresh"&&(!Number.isFinite(now)||now<reading.sampledAt||now-reading.sampledAt>=CAPABILITY_MAX_AGE_MS))return {state:"stale"};
  return reading;
}
export function batteryBand(caps:Capabilities):"unknown"|"critical"|"low"|"normal" {
  if(!caps.batteryPresent||caps.capacity===null)return "unknown";
  return caps.capacity<=10?"critical":caps.capacity<=20?"low":"normal";
}
