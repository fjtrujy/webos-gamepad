import { calibrationKey } from "./calibration";
import { canonicalAddress } from "./controller-identity";
import type { NativeInput } from "./management";
import type { InputSnapshot } from "./input-state";
import type { ProfileStorage } from "./profiles";

export const MAPPING_KEY = "webos-gamepad.button-mappings.v1";
export const actions = ["South", "East", "West", "North", "L1", "R1", "L2", "R2",
  "L3", "R3", "Start", "Select", "Up", "Down", "Left", "Right"] as const;
export type Action = typeof actions[number];
export interface Binding { action: Action; code: number; }
interface Entry { key: string; bindings: Binding[]; }
const validCode = (code: unknown): code is number =>
  typeof code === "number" && Number.isInteger(code) &&
  ((code >= 0x120 && code <= 0x13f) || (code >= 0x220 && code <= 0x223));

export function buttonSignature(snapshot: InputSnapshot): string | undefined {
  const codes = snapshot.buttons.map(button => button.code).sort((a, b) => a - b);
  if (!codes.length || codes.length > 36 || !codes.every(validCode) || new Set(codes).size !== codes.length)
    return undefined;
  return codes.join(",");
}

export function mappingKey(input: NativeInput, address: string | undefined,
  snapshot: InputSnapshot, alternatives: NativeInput[]): string | undefined {
  const identity = calibrationKey(input, address, 0);
  const signature = buttonSignature(snapshot);
  // Two interfaces with identical model and transport may have different
  // semantics. Until we have a stable interface identifier, do not persist.
  if (!identity || !signature || alternatives.filter(candidate =>
      candidate.bus === input.bus && candidate.vendor === input.vendor &&
      candidate.product === input.product && candidate.version === input.version).length > 1)
    return undefined;
  return identity.slice(0, -2) + "/" + signature;
}

function keyCodes(key: unknown): number[] | undefined {
  if (typeof key !== "string" || key.length > 256) return undefined;
  const parts = key.split("/");
  if (parts.length !== 6 || canonicalAddress(parts[0]) !== parts[0] ||
      (parts[1] !== "3" && parts[1] !== "5") ||
      !parts.slice(2, 5).every(part => /^(0|[1-9][0-9]{0,4})$/.test(part) && Number(part) <= 65535))
    return undefined;
  const codes = parts[5].split(",").map(Number);
  return codes.length && codes.length <= 36 && codes.every(validCode) &&
    codes.every((code, i) => i === 0 || code > codes[i - 1]) &&
    codes.join(",") === parts[5] ? codes : undefined;
}

export function validBindings(bindings: Binding[], codes: number[]): boolean {
  if (!Array.isArray(bindings) || bindings.length > actions.length) return false;
  const usedActions = new Set<Action>(), usedCodes = new Set<number>();
  return bindings.every(binding => {
    if (!binding || !actions.includes(binding.action) || !validCode(binding.code) ||
        !codes.includes(binding.code) || usedActions.has(binding.action) || usedCodes.has(binding.code)) return false;
    usedActions.add(binding.action); usedCodes.add(binding.code); return true;
  });
}

export function assignButton(bindings: Binding[], action: Action, code: number | undefined, codes: number[]): Binding[] {
  if (!actions.includes(action) || !validBindings(bindings, codes)) throw new Error("Invalid mapping");
  const next = bindings.filter(binding => binding.action !== action);
  if (code !== undefined) {
    if (!validCode(code) || !codes.includes(code)) throw new Error("Button not available on this interface");
    if (next.some(binding => binding.code === code)) throw new Error("Button already assigned; release it first");
    next.push({ action, code });
  }
  return next.sort((a, b) => actions.indexOf(a.action) - actions.indexOf(b.action));
}

export function loadMappings(storage: ProfileStorage): Entry[] {
  const raw = storage.getItem(MAPPING_KEY);
  if (raw === null) return [];
  if (raw.length > 65536) throw new Error("Mapping storage too large");
  const parsed = JSON.parse(raw);
  if (!parsed || parsed.version !== 1 || !Array.isArray(parsed.entries) || parsed.entries.length > 64)
    throw new Error("Invalid mapping storage");
  const seen = new Set<string>();
  return parsed.entries.map((entry: Entry) => {
    const codes = entry && keyCodes(entry.key);
    if (!codes || seen.has(entry.key) || !validBindings(entry.bindings, codes)) throw new Error("Invalid stored mapping");
    seen.add(entry.key);
    return { key: entry.key, bindings: entry.bindings.map(({action, code}) => ({action, code})) };
  });
}

export function saveMapping(storage: ProfileStorage, key: string, bindings: Binding[]): void {
  const codes = keyCodes(key);
  if (!codes || !validBindings(bindings, codes)) throw new Error("Invalid mapping");
  const entries = loadMappings(storage).filter(entry => entry.key !== key);
  if (bindings.length) entries.push({ key, bindings });
  if (entries.length > 64) throw new Error("Mapping storage limit reached");
  const serialized = JSON.stringify({ version: 1, entries });
  if (serialized.length > 65536) throw new Error("Mapping storage limit reached");
  storage.setItem(MAPPING_KEY, serialized);
}

export function mappedButtons(snapshot: InputSnapshot, bindings: Binding[]): { action: Action; pressed: boolean }[] {
  if (!validBindings(bindings, snapshot.buttons.map(button => button.code))) return [];
  return bindings.map(binding => ({
    action: binding.action, pressed: !!snapshot.buttons.find(button => button.code === binding.code)?.pressed
  }));
}

// Explicit export of the selected profile, not a filesystem write or
// automatic native game integration. The stable action order is shared
// with gamepad/mapping.h and the C parser fixture.
export function exportButtonProfile(key: string, bindings: Binding[]): string {
  const codes = keyCodes(key);
  if (!codes || !validBindings(bindings, codes)) throw new Error("Invalid mapping");
  return ["WGP-BUTTONS-1", key, ...bindings.slice().sort((a, b) => actions.indexOf(a.action) - actions.indexOf(b.action))
    .map(binding => actions.indexOf(binding.action) + " " + binding.code), "END", ""].join("\n");
}
