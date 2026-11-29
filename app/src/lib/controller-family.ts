import type { NativeInput } from "./management";

export type ControllerFamily = "ds3" | "ds4" | "dualsense" | "xinput-usb" | "switch-pro" | "generic";
export interface FamilyInfo { id: ControllerFamily; label: string; guidance: string; }

const families: Record<ControllerFamily, FamilyInfo> = {
  ds3: { id: "ds3", label: "DualShock 3 family", guidance: "USB-assisted host assignment may be needed. Inspect a connected USB candidate; Bluetooth activation may still be required." },
  ds4: { id: "ds4", label: "DualShock 4 family", guidance: "Standard Bluetooth pairing or USB data cable. Native input, battery and feedback require validation on this TV." },
  dualsense: { id: "dualsense", label: "DualSense family", guidance: "Standard Bluetooth pairing or USB data cable. Native input and advanced feedback require validation on this TV." },
  "xinput-usb": { id: "xinput-usb", label: "Xbox-compatible USB family", guidance: "USB identification does not imply Bluetooth support. Test the native controls with the cable connected." },
  "switch-pro": { id: "switch-pro", label: "Switch Pro family", guidance: "Native candidate only; pairing, input and feedback compatibility need validation on this TV." },
  generic: { id: "generic", label: "Generic or unknown controller", guidance: "Use the native tester. No model-specific configuration is assumed." }
};

// Exact reported VID/PID, not device name or brand authentication.
// Reference: Linux hid-ids.h and xpad.c, docs/compatibility.md.
export function controllerFamily(input: NativeInput): FamilyInfo {
  if (input.bus !== 3 && input.bus !== 5) return families.generic;
  if (input.vendor === 0x054c) {
    if (input.product === 0x0268) return families.ds3;
    if (input.product === 0x05c4 || input.product === 0x09cc) return families.ds4;
    if (input.product === 0x0ce6 || input.product === 0x0df2) return families.dualsense;
  }
  if (input.vendor === 0x045e && input.bus === 3 &&
      [0x028e, 0x02d1, 0x02ea, 0x0b12].includes(input.product)) return families["xinput-usb"];
  if (input.vendor === 0x057e && input.product === 0x2009) return families["switch-pro"];
  return families.generic;
}
