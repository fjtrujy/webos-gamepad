import { canonicalAddress, reconcileControllers } from "./controller-identity";
import { validSnapshot, type InputSnapshot } from "./input-state";
import type { NativeInput } from "./management";

export type ActivationResult = "cancelled" | "changed" | "command-uncertain" |
  "input-unverified" | "input-changes-observed";
export interface ActivationIO {
  list(): Promise<NativeInput[]>;
  sample(input: NativeInput): Promise<InputSnapshot>;
  activate(input: NativeInput, report: readonly number[]): Promise<void>;
  delay(): Promise<void>;
}
const report = [0xf4, 0x42, 0x03, 0, 0] as const;

function sameInstance(a: NativeInput, b: NativeInput): boolean {
  return a.bus === b.bus && a.vendor === b.vendor && a.product === b.product &&
    a.version === b.version && a.name === b.name && a.unique === b.unique &&
    a.physical === b.physical && a.sysfs === b.sysfs && a.event === b.event;
}

function eligible(input: NativeInput, devices: NativeInput[]): boolean {
  const address = canonicalAddress(input.unique);
  if (!address || input.bus !== 5 || input.vendor !== 0x054c || input.product !== 0x0268 ||
      !input.sysfs || !devices.some(candidate => sameInstance(input, candidate))) return false;
  return reconcileControllers([], devices).some(controller =>
    controller.address === address && controller.native.some(candidate => sameInstance(input, candidate)));
}

// One confirmed activation attempt. The caller must provide a restricted
// transport and hardware authorization. Currently only mock I/O is wired.
// Never infer activation from command success; require a fresh state change.
export async function activateDs3(input: NativeInput, io: ActivationIO,
  active: () => boolean, confirmed: boolean): Promise<ActivationResult> {
  if (!confirmed || !active()) return "cancelled";
  let baseline: InputSnapshot;
  try {
    if (!eligible(input, await io.list())) return "changed";
    if (!active()) return "cancelled";
    baseline = await io.sample(input);
    if (!validSnapshot(baseline) || !eligible(input, await io.list())) return "changed";
  } catch (_) { return "changed"; }
  if (!active()) return "cancelled";
  try { await io.activate(input, report.slice()); }
  catch (_) { return active() ? "command-uncertain" : "cancelled"; }
  for (let attempt = 0; attempt < 8; ++attempt) {
    if (!active()) return "cancelled";
    try {
      await io.delay();
      if (!active()) return "cancelled";
      if (!eligible(input, await io.list())) return "changed";
      if (!active()) return "cancelled";
      const state = await io.sample(input);
      if (!active()) return "cancelled";
      if (!validSnapshot(state) || !eligible(input, await io.list())) return "changed";
      if (!active()) return "cancelled";
      // Capability changes are not evidence of controller input.
      if (state.buttons.length !== baseline.buttons.length || state.axes.length !== baseline.axes.length ||
          state.buttons.some((button, i) => button.code !== baseline.buttons[i].code) ||
          state.axes.some((axis, i) => axis.code !== baseline.axes[i].code ||
            axis.minimum !== baseline.axes[i].minimum || axis.maximum !== baseline.axes[i].maximum ||
            axis.flat !== baseline.axes[i].flat)) return "changed";
      // Neutral stick jitter, initial axis centering and sensor traffic
      // occurred on a physically unresponsive DS3 on the retail TV.
      // Require a new button press, not a held button or release.
      if (state.buttons.some((button, i) => button.pressed && !baseline.buttons[i].pressed))
        return "input-changes-observed";
      baseline = state;
    } catch (_) { return "changed"; }
  }
  return active() ? "input-unverified" : "cancelled";
}
