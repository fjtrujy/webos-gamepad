import { canonicalAddress, controllerAddress, reconcileControllers } from "./controller-identity";
import type { NativeInput } from "./management";

export type Ds3Observation =
  | { state: "usb-present" | "waiting" | "conflict" }
  | { state: "present"; inputs: NativeInput[] };

// Only report an observed native candidate. A matching reported address is
// not authentication, pairing success, activation or proof of button input.
export function observeDs3(address: string, selected: NativeInput, devices: NativeInput[]): Ds3Observation {
  const expected = canonicalAddress(address);
  if (!expected) return { state: "conflict" };
  const sameAddress = devices.filter(input => controllerAddress(input) === expected);
  if (sameAddress.some(input => input.vendor !== 0x054c || input.product !== 0x0268))
    return { state: "conflict" };
  const bluetooth = sameAddress.filter(input => input.bus === 5);
  if (bluetooth.length && !reconcileControllers([], sameAddress).some(controller =>
    controller.address === expected && controller.native.some(input => input.bus === 5)))
    return { state: "conflict" };
  if (devices.some(input => input.bus === 3 && (
    (input.sysfs === selected.sysfs && input.event === selected.event) ||
    controllerAddress(input) === expected)))
    return { state: "usb-present" };
  if (!bluetooth.length) return { state: "waiting" };
  return { state: "present", inputs: bluetooth };
}
