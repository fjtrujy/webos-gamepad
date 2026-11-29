import { test, expect } from "@playwright/test";
import { calibratedValue, calibrationKey, compatibleCalibration, defaultCalibration, loadCalibrations, saveCalibration, validCalibration } from "../app/src/lib/calibration";
import type { NativeInput } from "../app/src/lib/management";
import type { InputAxis } from "../app/src/lib/input-state";
const axis: InputAxis = { code: 0, minimum: 0, maximum: 255, value: 128, flat: 0 };
const input: NativeInput = { bus: 5, vendor: 1356, product: 616, version: 1, name: "Fixture",
  unique: "02:00:00:00:00:01", physical: "", sysfs: "/devices/mock/input/input1", event: "event1", joystick: "js1" };

test("calibration normalizes asymmetric spans, clamps, rescales deadzone and inverts", () => {
  const c = { ...defaultCalibration(axis)!, center: 100, deadzone: 20 };
  expect(calibratedValue({ ...axis, value: -1 }, c)).toBe(-1);
  expect(calibratedValue({ ...axis, value: 256 }, c)).toBe(1);
  expect(calibratedValue({ ...axis, value: 80 }, c)).toBe(0);
  expect(calibratedValue({ ...axis, value: 150 }, c)).toBeCloseTo((50 / 155 - .2) / .8);
  expect(calibratedValue({ ...axis, value: 0 }, { ...c, inverted: true })).toBe(1);
  expect(calibratedValue({ ...axis, value: 100 }, { ...c, inverted: true })).toBe(0);
  expect(defaultCalibration({ ...axis, minimum: 0, maximum: 1 })).toBeUndefined();
  expect(validCalibration({ ...c, center: 0 })).toBe(false);
  expect(validCalibration({ ...c, deadzone: 51 })).toBe(false);
  expect(compatibleCalibration({ ...axis, maximum: 256 }, c)).toBe(false);
  expect(() => calibratedValue({ ...axis, maximum: 256 }, c)).toThrow();
});

test("persistent calibration is scoped to reported identity, transport, model and axis", () => {
  const key = calibrationKey(input, input.unique, 0)!;
  expect(key).toBe("02:00:00:00:00:01/5/1356/616/1/0");
  expect(calibrationKey(input, undefined, 0)).toBeUndefined();
  expect(calibrationKey(input, "02:00:00:00:00:02", 0)).toBeUndefined();
  expect(calibrationKey({ ...input, bus: 3 }, input.unique, 0)).not.toBe(key);
  expect(calibrationKey(input, input.unique, 1)).not.toBe(key);
  let raw: string | null = null;
  const store = { getItem: () => raw, setItem: (_key: string, value: string) => { raw = value; } };
  const settings = { ...defaultCalibration(axis)!, deadzone: 10, inverted: true };
  saveCalibration(store, key, settings);
  expect(loadCalibrations(store).entries).toEqual([{ key, settings }]);
  saveCalibration(store, key);
  expect(loadCalibrations(store).entries).toEqual([]);
  raw = "invalid";
  expect(() => saveCalibration(store, key, settings)).toThrow();
  expect(raw).toBe("invalid");
});
