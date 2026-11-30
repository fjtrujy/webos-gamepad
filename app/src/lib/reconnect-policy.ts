import { canonicalAddress } from "./controller-identity";
import type { AdapterStatus } from "./adapter-status";
import type { Device } from "./interfaces/bluetooth-device.interface";
import { isGamepad } from "./management";

export interface ReconnectPolicy {
  enabled: boolean;
  attempts: number;
  delayMs: number;
}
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

// One explicitly enabled foreground run. No pairing, discovery, adapter
// reset, trust changes or persistent background work. The caller cancels
// the connection transport as well as invalidating active() on exit,
// manual disconnect or forget. Never interpret a connect reply as proof.
export async function reconnectController(address: string, policy: ReconnectPolicy, io: ReconnectIO,
  active: () => boolean, report: (attempt: number) => void = () => {}): Promise<ReconnectResult> {
  if (!policy.enabled) return "disabled";
  const id = canonicalAddress(address);
  if (!id || !Number.isInteger(policy.attempts) || policy.attempts < 1 || policy.attempts > 3 ||
      !Number.isInteger(policy.delayMs) || policy.delayMs < 250 || policy.delayMs > 5000) return "ineligible";
  let adapterAddress: string | undefined;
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
