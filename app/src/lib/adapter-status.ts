import { canonicalAddress } from "./controller-identity";

export interface AdapterStatus { address: string; powered: boolean; }
export type HostComparison = "matches" | "different" | "unavailable" | "ambiguous";

// webOS OSE Bluetooth2 adapter/getStatus shape. Retail webOS still needs
// runtime validation; malformed/unsupported responses fail closed.
export function parseAdapterStatus(value: unknown): AdapterStatus[] {
  if (!Array.isArray(value) || value.length > 16) throw new Error("Invalid Bluetooth adapter status");
  const seen = new Set<string>();
  return value.map(adapter => {
    const address = adapter && canonicalAddress(adapter.adapterAddress);
    if (!address || typeof adapter.powered !== "boolean" || seen.has(address))
      throw new Error("Invalid or conflicting Bluetooth adapter status");
    seen.add(address);
    return { address, powered: adapter.powered };
  });
}

export function compareHost(previousHost: string, adapters: AdapterStatus[]): HostComparison {
  if (!adapters.length || !adapters.some(adapter => adapter.powered)) return "unavailable";
  if (adapters.length !== 1) return "ambiguous";
  return canonicalAddress(previousHost) === adapters[0].address ? "matches" : "different";
}
