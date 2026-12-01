import { canonicalAddress, type Controller } from "./controller-identity";

export const PROFILE_KEY = "webos-gamepad.profiles.v1";
export const MAX_PROFILES = 64;
export const PLAYER_COUNT = 4;
export interface Profile { address: string; slot: number; }
export interface Profiles { version: 1; entries: Profile[]; }
export interface ProfileStorage {
  getItem(key: string): string | null;
  setItem(key: string, value: string): void;
}

export function emptyProfiles(): Profiles { return { version: 1, entries: [] }; }

// Reject the entire malformed document instead of silently reassigning slots.
export function parseProfiles(raw: string | null): Profiles {
  if (raw === null) return emptyProfiles();
  if (raw.length > 16384) throw new Error("Stored controller profiles are too large");
  const parsed = JSON.parse(raw);
  if (!parsed || parsed.version !== 1 || !Array.isArray(parsed.entries) || parsed.entries.length > MAX_PROFILES)
    throw new Error("Unsupported controller profile format");
  const addresses = new Set<string>();
  const slots = new Set<number>();
  const entries = parsed.entries.map((entry: Profile) => {
    const address = entry && canonicalAddress(entry.address);
    if (!address || addresses.has(address) || !Number.isInteger(entry.slot) ||
        entry.slot < 1 || entry.slot > PLAYER_COUNT || slots.has(entry.slot))
      throw new Error("Invalid or conflicting controller profiles");
    addresses.add(address);
    slots.add(entry.slot);
    return { address, slot: entry.slot };
  });
  return { version: 1, entries };
}

export function loadProfiles(storage: ProfileStorage): Profiles {
  return parseProfiles(storage.getItem(PROFILE_KEY));
}

export function assignSlot(profiles: Profiles, address: string, slot: number): Profiles {
  const id = canonicalAddress(address);
  if (!id || !Number.isInteger(slot) || slot < 0 || slot > PLAYER_COUNT)
    throw new Error("Invalid controller or player slot");
  const entries = profiles.entries.filter(entry => entry.address !== id);
  if (slot !== 0) {
    if (entries.some(entry => entry.slot === slot))
      throw new Error("Player slot already reserved; release it first");
    entries.push({ address: id, slot });
  }
  return { version: 1, entries: entries.sort((a, b) => a.slot - b.slot) };
}

export function storeProfiles(storage: ProfileStorage, profiles: Profiles): Profiles {
  const validated = parseProfiles(JSON.stringify(profiles));
  storage.setItem(PROFILE_KEY, JSON.stringify(validated));
  return validated;
}

/* Swapping two existing reservations is a single document change. Never
 * evict an occupant or manufacture a new reservation implicitly. */
export function swapSlots(profiles:Profiles,first:number,second:number):Profiles {
  const checked=parseProfiles(JSON.stringify(profiles));
  if(first===second||!checked.entries.some(p=>p.slot===first)||!checked.entries.some(p=>p.slot===second))
    throw Error("Two different reserved players are required");
  return {version:1,entries:checked.entries.map(p=>({address:p.address,slot:p.slot===first?second:p.slot===second?first:p.slot})).sort((a,b)=>a.slot-b.slot)};
}

/* Optimistic stale-editor check, not a cross-window atomic CAS. One
 * synchronous storage write preserves the entire validated document. */
export function replaceProfiles(storage:ProfileStorage,expected:Profiles,next:Profiles):Profiles {
  const current=loadProfiles(storage),before=parseProfiles(JSON.stringify(expected));
  if(current.entries.length!==before.entries.length||current.entries.some(p=>!before.entries.some(q=>q.slot===p.slot&&q.address===p.address)))
    throw Error("Stored profiles changed; reload them first");
  return storeProfiles(storage,next);
}

export function resetInvalidProfiles(storage:ProfileStorage):Profiles {
  const raw=storage.getItem(PROFILE_KEY);
  try {parseProfiles(raw);}catch(_){return storeProfiles(storage,emptyProfiles());}
  throw Error("Stored profiles changed; reload them first");
}

export function profileAddress(controller: Controller): string | undefined {
  return controller.identity === "address" && !controller.conflicted ?
    canonicalAddress(controller.address) : undefined;
}

export function playerSlot(profiles: Profiles, controller: Controller): number | undefined {
  const address = profileAddress(controller);
  return address ? profiles.entries.find(entry => entry.address === address)?.slot : undefined;
}
