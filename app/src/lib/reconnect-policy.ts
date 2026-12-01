import { canonicalAddress } from "./controller-identity";
import type { AdapterStatus } from "./adapter-status";
import type { Device } from "./interfaces/bluetooth-device.interface";
import { isGamepad } from "./management";
import {firstValueFrom,filter,map,takeUntil,timeout,type Observable} from "rxjs";
import type {HidStatus} from "./management";

export interface ReconnectPolicy {
  enabled: boolean;
  attempts: number;
  delayMs: number;
}
export interface ReconnectIdentity {adapterAddress:string;deviceClass:number;deviceType:Device["typeOfDevice"];}
export type ReconnectResult = "disabled" | "cancelled" | "ineligible" |
  "status-unavailable" | "connected" | "exhausted";
export interface ReconnectIO {
  adapters(): Promise<AdapterStatus[]>;
  devices(): Promise<Device[]>;
  status(address: string): Promise<{connected:boolean;connecting:boolean}>;
  connect(address: string): Promise<void>;
  delay(ms: number): Promise<void>;
}
export const defaultReconnectPolicy: ReconnectPolicy = {enabled:false,attempts:3,delayMs:1000};

export function waitForDisconnect(status:Observable<HidStatus>,cancelled:Observable<void>):Promise<HidStatus>{
  return firstValueFrom(status.pipe(
    map(s=>{if(!s||typeof s.connected!=="boolean"||typeof s.connecting!=="boolean")throw Error("Invalid HID status");return s;}),
    filter(s=>!s.connected&&!s.connecting),timeout({first:120000}),takeUntil(cancelled)));
}

// One explicitly enabled foreground run. No pairing, discovery, adapter
// reset, trust changes or persistent background work. The caller cancels
// the connection transport as well as invalidating active() on exit,
// manual disconnect or forget. Never interpret a connect reply as proof.
export async function reconnectController(address: string, policy: ReconnectPolicy, io: ReconnectIO,
  active: () => boolean, report: (attempt: number) => void = () => {}, expected?:ReconnectIdentity): Promise<ReconnectResult> {
  if (!policy.enabled) return "disabled";
  const id = canonicalAddress(address);
  if (!id || !Number.isInteger(policy.attempts) || policy.attempts < 1 || policy.attempts > 3 ||
      !Number.isInteger(policy.delayMs) || policy.delayMs < 250 || policy.delayMs > 5000) return "ineligible";
  let adapterAddress: string | undefined=expected?canonicalAddress(expected.adapterAddress):undefined;
  if(expected&&!adapterAddress)return "ineligible";
  let deviceClass:number|undefined=expected?.deviceClass;
  let deviceType:Device["typeOfDevice"]|undefined=expected?.deviceType;
  async function inspect(): Promise<ReconnectResult | "ready"> {
    if (!active()) return "cancelled";
    try {
      const adapters=await io.adapters();
      if (!active()) return "cancelled";
      if (adapters.length!==1 || adapters[0].powered!==true ||
          !canonicalAddress(adapters[0].address) ||
          (adapterAddress && adapterAddress!==canonicalAddress(adapters[0].address))) return "ineligible";
      adapterAddress=canonicalAddress(adapters[0].address);
      const matches=(await io.devices()).filter(d=>canonicalAddress(d.address)===id);
      if (!active()) return "cancelled";
      if (matches.length!==1) return "ineligible";
      const d=matches[0];
      if (!isGamepad(d) || d.paired!==true || d.trusted!==true || d.blocked!==false || d.pairing!==false ||
          canonicalAddress(d.adapterAddress)!==adapterAddress) return "ineligible";
      if(deviceClass!==undefined&&(deviceClass!==d.classOfDevice||deviceType!==d.typeOfDevice))return "ineligible";
      deviceClass=d.classOfDevice;deviceType=d.typeOfDevice;
      const status=await io.status(id);
      if (!active()) return "cancelled";
      if (!status || typeof status.connected!=="boolean" || typeof status.connecting!=="boolean") return "status-unavailable";
      if (status.connecting) return "ineligible";
      return status.connected ? "connected" : "ready";
    } catch (_) { return active() ? "status-unavailable" : "cancelled"; }
  }
  for (let attempt=1;attempt<=policy.attempts;attempt++) {
    const before=await inspect();
    if (before!=="ready") return before;
    try { await io.delay(policy.delayMs*attempt); }
    catch (_) { return active() ? "status-unavailable" : "cancelled"; }
    const fresh=await inspect();
    if (fresh!=="ready") return fresh;
    if (!active()) return "cancelled";
    report(attempt);
    if (!active()) return "cancelled";
    try { await io.connect(id); } catch (_) { /* Reobserve, never assume failure or success. */ }
    const after=await inspect();
    if (after!=="ready") return after;
  }
  return "exhausted";
}
