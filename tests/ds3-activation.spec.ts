import { test, expect } from "@playwright/test";
import { activateDs3, type ActivationIO } from "../app/src/lib/ds3-activation";
import { BluetoothGamepadManager } from "../app/src/lib/management";
import { MockLuna } from "../app/src/lib/mock-luna";

async function fixture(scenario: "ds3-inactive" | "ds3-activation-error" | "ds3-no-input" = "ds3-inactive") {
  const luna = new MockLuna(scenario);
  const manager = new BluetoothGamepadManager(luna);
  const [input] = await manager.listNativeInputs();
  const io: ActivationIO = {
    list: () => manager.listNativeInputs(),
    sample: selected => manager.sampleInput(selected),
    activate: (selected, report) => luna.simulateActivation(selected, report),
    delay: async () => {}
  };
  return { luna, input, io };
}

test("DS3 activation requires explicit confirmation and a fresh exact Bluetooth identity", async () => {
  const { luna, input, io } = await fixture();
  expect(await activateDs3(input, io, () => true, false)).toBe("cancelled");
  expect(await activateDs3({ ...input, bus: 3 }, io, () => true, true)).toBe("changed");
  expect(await activateDs3({ ...input, event: "event99" }, io, () => true, true)).toBe("changed");
  expect(await activateDs3(input, { ...io, list: async () => [input, { ...input, sysfs: "/devices/duplicate/input/input1", event: "event99" }] }, () => true, true)).toBe("changed");
  expect(luna.activationAttempts).toBe(0);
  expect(await activateDs3(input, io, () => true, true)).toBe("input-changes-observed");
  expect(luna.activationAttempts).toBe(1);
});

test("ambiguous command and absent input do not automatically retry activation", async () => {
  const failed = await fixture("ds3-activation-error");
  expect(await activateDs3(failed.input, failed.io, () => true, true)).toBe("command-uncertain");
  expect(failed.luna.activationAttempts).toBe(1);
  const silent = await fixture("ds3-no-input");
  let samples = 0;
  const io = { ...silent.io, sample: async (input: typeof silent.input) => { ++samples; return silent.io.sample(input); } };
  expect(await activateDs3(silent.input, io, () => true, true)).toBe("input-unverified");
  expect(samples).toBe(9);
  expect(silent.luna.activationAttempts).toBe(1);
});

test("activation stops on cancellation and rejects instance loss or changed capabilities", async () => {
  const cancelled = await fixture();
  let active = true;
  expect(await activateDs3(cancelled.input, { ...cancelled.io, delay: async () => { active = false; } }, () => active, true)).toBe("cancelled");
  expect(cancelled.luna.activationAttempts).toBe(1);
  const gone = await fixture();
  let reads = 0;
  expect(await activateDs3(gone.input, { ...gone.io, list: async () => ++reads <= 2 ? [gone.input] : [] }, () => true, true)).toBe("changed");
  expect(gone.luna.activationAttempts).toBe(1);
  const altered = await fixture();
  let samples = 0;
  expect(await activateDs3(altered.input, { ...altered.io, sample: async selected => {
    const sample = await altered.io.sample(selected);
    if (++samples > 1) sample.axes[0].maximum += 1;
    return sample;
  } }, () => true, true)).toBe("changed");
  expect(altered.luna.activationAttempts).toBe(1);
});

test("DS3 activation rejects neutral jitter, centering and held-button reports as physical proof", async () => {
  const { luna, input, io } = await fixture();
  let samples = 0;
  const neutral = await io.sample(input);
  expect(await activateDs3(input, { ...io, sample: async () => {
    const n = samples++;
    return { buttons: neutral.buttons.map((b, i) => ({...b, pressed: i === 0})),
      axes: neutral.axes.map(a => ({...a, value: n === 0 ? 0 : 127 + (n % 2)})) };
  } }, () => true, true)).toBe("input-unverified");
  expect(samples).toBe(9);
  expect(luna.activationAttempts).toBe(1);
});

test("DS3 activation requires a fresh press after release and revalidates identity after sampling", async () => {
  const { input, io } = await fixture();
  const neutral = await io.sample(input);
  let samples = 0;
  expect(await activateDs3(input, { ...io, sample: async () => {
    const n = samples++;
    return { ...neutral, buttons: neutral.buttons.map((b, i) => ({...b, pressed: i === 0 && n !== 1})) };
  } }, () => true, true)).toBe("input-changes-observed");
  expect(samples).toBe(3);
  const changed = await fixture();
  let reads = 0;
  expect(await activateDs3(changed.input, { ...changed.io,
    list: async () => ++reads <= 3 ? [changed.input] : []
  }, () => true, true)).toBe("changed");
  expect(changed.luna.activationAttempts).toBe(1);
});
