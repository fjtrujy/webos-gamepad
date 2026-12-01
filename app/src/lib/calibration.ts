import { canonicalAddress } from "./controller-identity";
import type { NativeInput } from "./management";
import type { InputAxis } from "./input-state";
import type { ProfileStorage } from "./profiles";

export const CALIBRATION_KEY = "webos-gamepad.calibration.v1";
const LIMIT = 128;
export interface AxisCalibration {
  minimum: number;
  maximum: number;
  center: number;
  deadzone: number;
  inverted: boolean;
}
interface CalibrationEntry { key: string; settings: AxisCalibration; }
export interface Calibrations { version: 1; entries: CalibrationEntry[]; }

const integer = (n: unknown, min: number, max: number): n is number =>
  typeof n === "number" && Number.isInteger(n) && n >= min && n <= max;

export function validCalibration(c: AxisCalibration): boolean {
  return !!c && integer(c.minimum, -2147483648, 2147483647) &&
    integer(c.maximum, -2147483648, 2147483647) &&
    integer(c.center, -2147483648, 2147483647) &&
    c.minimum < c.center && c.center < c.maximum &&
    integer(c.deadzone, 0, 50) && typeof c.inverted === "boolean";
}

export function defaultCalibration(axis: InputAxis): AxisCalibration | undefined {
  const c = { minimum: axis.minimum, maximum: axis.maximum,
    center: Math.round(axis.minimum + (axis.maximum - axis.minimum) / 2),
    deadzone: 0, inverted: false };
  return validCalibration(c) ? c : undefined;
}

export function compatibleCalibration(axis: InputAxis, c: AxisCalibration): boolean {
  return validCalibration(c) && c.minimum === axis.minimum && c.maximum === axis.maximum;
}

export const REST_SAMPLE_COUNT=12;
export interface RestCalibration {settings:AxisCalibration;low:number;high:number;count:number;}
/* Explicit centered-axis rest measurement. The driver range is retained;
 * only center and deadzone are proposed. A moving or near-endpoint axis
 * cannot be mistaken for a reliable resting stick. */
export function estimateRestCalibration(samples:InputAxis[],inverted=false):RestCalibration {
  if(!Array.isArray(samples)||samples.length!==REST_SAMPLE_COUNT||typeof inverted!=="boolean")throw Error("Incomplete rest measurement");
  const first=samples[0];
  if(!first||!defaultCalibration(first)||samples.some(a=>!a||a.code!==first.code||a.minimum!==first.minimum||a.maximum!==first.maximum||a.flat!==first.flat||
    !integer(a.value,first.minimum,first.maximum)))throw Error("Axis changed during rest measurement");
  const values=samples.map(a=>a.value).sort((a,b)=>a-b),low=values[0],high=values[values.length-1];
  const center=Math.round((values[5]+values[6])/2)||0,span=first.maximum-first.minimum;
  if(high-low>span/10||center-first.minimum<span/10||first.maximum-center<span/10)throw Error("Axis did not remain near a stable resting position");
  const peak=Math.max((center-low)/(center-first.minimum),(high-center)/(first.maximum-center));
  const settings={minimum:first.minimum,maximum:first.maximum,center,deadzone:Math.ceil(peak*100)+2,inverted};
  if(!validCalibration(settings))throw Error("Axis did not remain near a stable resting position");
  return {settings,low,high,count:samples.length};
}

// Separate positive and negative spans keep an asymmetric centered stick
// symmetric in normalized space. Deadzone is rescaled, not merely clipped.
export function calibratedValue(axis: InputAxis, c: AxisCalibration): number {
  if (!compatibleCalibration(axis, c)) throw new Error("Calibration range no longer matches");
  const v = Math.max(c.minimum, Math.min(c.maximum, axis.value));
  const raw = v < c.center ? (v - c.center) / (c.center - c.minimum) :
    (v - c.center) / (c.maximum - c.center);
  const deadzone = c.deadzone / 100;
  const magnitude = Math.max(0, (Math.abs(raw) - deadzone) / (1 - deadzone));
  return magnitude === 0 ? 0 : magnitude * (raw < 0 ? -1 : 1) * (c.inverted ? -1 : 1);
}

// Persist only reported, non-conflicting addresses, scoped to native model,
// transport and control. Never apply a USB axis profile to Bluetooth by guess.
export function calibrationKey(input: NativeInput, address: string | undefined, code: number): string | undefined {
  const id = address && canonicalAddress(address);
  if (!id || canonicalAddress(input.unique) !== id || !integer(code, 0, 63) ||
      (input.bus !== 3 && input.bus !== 5) || !integer(input.vendor, 0, 65535) ||
      !integer(input.product, 0, 65535) || !integer(input.version, 0, 65535)) return undefined;
  return [id, input.bus, input.vendor, input.product, input.version, code].join("/");
}

function validKey(key: unknown): key is string {
  if (typeof key !== "string") return false;
  const parts = key.split("/");
  return parts.length === 6 && canonicalAddress(parts[0]) === parts[0] &&
    (parts[1] === "3" || parts[1] === "5") &&
    parts.slice(2).every((part, i) => /^(0|[1-9][0-9]{0,4})$/.test(part) &&
      integer(Number(part), 0, i === 3 ? 63 : 65535));
}

export function loadCalibrations(storage: ProfileStorage): Calibrations {
  const raw = storage.getItem(CALIBRATION_KEY);
  if (raw === null) return { version: 1, entries: [] };
  if (raw.length > 65536) throw new Error("Calibration storage too large");
  const value = JSON.parse(raw);
  if (!value || value.version !== 1 || !Array.isArray(value.entries) || value.entries.length > LIMIT)
    throw new Error("Invalid calibration storage");
  const seen = new Set<string>();
  const entries = value.entries.map((entry: CalibrationEntry) => {
    if (!entry || !validKey(entry.key) || seen.has(entry.key) || !validCalibration(entry.settings))
      throw new Error("Invalid calibration entry");
    seen.add(entry.key);
    const { minimum, maximum, center, deadzone, inverted } = entry.settings;
    return { key: entry.key, settings: { minimum, maximum, center, deadzone, inverted } };
  });
  return { version: 1, entries };
}

export function saveCalibration(storage: ProfileStorage, key: string, settings?: AxisCalibration): void {
  if (!validKey(key) || (settings && !validCalibration(settings))) throw new Error("Invalid calibration");
  const data = loadCalibrations(storage); // Fail closed on corrupt existing data.
  const entries = data.entries.filter(entry => entry.key !== key);
  if (settings) entries.push({ key, settings });
  if (entries.length > LIMIT) throw new Error("Calibration storage limit reached");
  storage.setItem(CALIBRATION_KEY, JSON.stringify({ version: 1, entries }));
}
