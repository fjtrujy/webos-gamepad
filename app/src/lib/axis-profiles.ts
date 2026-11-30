import { mappingKey, exportButtonProfile } from "./button-mapping";
import { exportControllerProfile, type AxisBinding } from "./controller-profile";
import { validSnapshot, type InputSnapshot } from "./input-state";
import type { NativeInput } from "./management";
import type { ProfileStorage } from "./profiles";

export const AXIS_PROFILE_KEY = "webos-gamepad.axis-mappings.v1";
interface Entry { key: string; bindings: AxisBinding[] }

export function axisCapabilitySignature(snapshot: InputSnapshot): string {
  if (!validSnapshot(snapshot)) throw new Error("Invalid control capabilities");
  return snapshot.axes.slice().sort((a,b) => a.code-b.code)
    .map(a => [a.code,a.minimum,a.maximum,a.flat].join(":")).join(",");
}

export function axisProfileKey(input: NativeInput, address: string | undefined,
  snapshot: InputSnapshot, alternatives: NativeInput[]): string | undefined {
  const key = mappingKey(input,address,snapshot,alternatives);
  return key && key + "/" + axisCapabilitySignature(snapshot);
}

function validate(key: string, bindings: AxisBinding[]): AxisBinding[] {
  if (typeof key !== "string" || key.length > 4096) throw new Error("Invalid axis profile key");
  const parts = key.split("/");
  if (parts.length !== 7) throw new Error("Invalid axis profile key");
  const buttonKey = parts.slice(0,6).join("/");
  exportButtonProfile(buttonKey, []);
  const snapshot: InputSnapshot = {
    buttons: parts[5].split(",").map(code => ({code:Number(code),pressed:false})),
    axes: parts[6] ? parts[6].split(",").map(record => {
      const fields = record.split(":");
      if (fields.length !== 4 || fields.some(f => !/^(0|-?[1-9][0-9]*)$/.test(f))) throw new Error("Invalid axis signature");
      const [code,minimum,maximum,flat] = fields.map(Number);
      return {code,minimum,maximum,flat,value:minimum};
    }) : []
  };
  if (axisCapabilitySignature(snapshot) !== parts[6]) throw new Error("Invalid axis signature");
  exportControllerProfile(buttonKey,[],bindings,0,snapshot);
  return bindings.map(({role,code,minimum,maximum,center,deadzone,inverted}) =>
    ({role,code,minimum,maximum,center,deadzone,inverted}));
}

export function loadAxisProfiles(storage: ProfileStorage): Entry[] {
  const raw = storage.getItem(AXIS_PROFILE_KEY);
  if (raw === null) return [];
  if (raw.length > 65536) throw new Error("Axis profile storage too large");
  const parsed = JSON.parse(raw);
  if (!parsed || parsed.version !== 1 || !Array.isArray(parsed.entries) || parsed.entries.length > 64)
    throw new Error("Invalid axis profile storage");
  const seen = new Set<string>();
  return parsed.entries.map((entry: Entry) => {
    if (!entry || seen.has(entry.key)) throw new Error("Duplicate axis profile");
    const bindings = validate(entry.key,entry.bindings);
    seen.add(entry.key);
    return {key:entry.key,bindings};
  });
}

export function saveAxisProfile(storage: ProfileStorage,key: string,bindings: AxisBinding[]): void {
  const checked = validate(key,bindings);
  const entries = loadAxisProfiles(storage).filter(entry => entry.key !== key);
  if (checked.length) entries.push({key,bindings:checked});
  const serialized = JSON.stringify({version:1,entries});
  if (entries.length > 64 || serialized.length > 65536) throw new Error("Axis profile storage limit reached");
  storage.setItem(AXIS_PROFILE_KEY,serialized);
}
