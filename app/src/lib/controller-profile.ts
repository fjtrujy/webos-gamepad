import { exportButtonProfile, type Binding } from "./button-mapping";
import { compatibleCalibration, defaultCalibration, type AxisCalibration } from "./calibration";
import { validSnapshot, type InputAxis, type InputSnapshot } from "./input-state";

export const axisRoles = ["Left stick X", "Left stick Y", "Right stick X", "Right stick Y", "Left trigger", "Right trigger"] as const;
export interface AxisBinding {
  role: number;
  code: number;
  minimum: number;
  maximum: number;
  center: number;
  deadzone: number;
  inverted: boolean;
}

export function assignNativeAxis(bindings: AxisBinding[], role: number, axis: InputAxis, saved?: AxisCalibration): AxisBinding[] {
  if (!Number.isInteger(role) || role < 0 || role >= axisRoles.length ||
      !validSnapshot({ buttons: [], axes: [axis] })) throw new Error("Invalid axis assignment");
  const others = bindings.filter(binding => binding.role !== role);
  if (others.some(binding => binding.code === axis.code)) throw new Error("Axis already assigned; release it first");
  let settings: AxisCalibration;
  if (role >= 4) {
    settings = { minimum: axis.minimum, maximum: axis.maximum, center: 0, deadzone: 0, inverted: false };
  } else {
    if (saved && !compatibleCalibration(axis, saved)) throw new Error("Saved calibration range differs");
    settings = saved || defaultCalibration(axis);
    if (!settings) throw new Error("Axis has no usable centered range");
  }
  return [...others, { role, code: axis.code, ...settings }].sort((a, b) => a.role - b.role);
}

export function exportControllerProfile(key: string, buttons: Binding[], axes: AxisBinding[],
  player: number, snapshot: InputSnapshot): string {
  if (!Number.isInteger(player) || player < 0 || player > 4 || !validSnapshot(snapshot) ||
      !Array.isArray(axes) || axes.length > axisRoles.length) throw new Error("Invalid controller profile");
  const buttonDocument = exportButtonProfile(key, buttons).split("\n");
  if (key.split("/").pop() !== snapshot.buttons.map(b => b.code).sort((a,b) => a-b).join(","))
    throw new Error("Button capabilities changed");
  const roles = new Set<number>(), codes = new Set<number>();
  const records = axes.slice().sort((a,b) => a.role-b.role).map(binding => {
    const axis = snapshot.axes.find(a => a.code === binding.code);
    if (!Number.isInteger(binding.role) || binding.role < 0 || binding.role >= axisRoles.length ||
        roles.has(binding.role) || codes.has(binding.code) || !axis ||
        binding.minimum !== axis.minimum || binding.maximum !== axis.maximum ||
        !Number.isInteger(binding.deadzone) || binding.deadzone < 0 || binding.deadzone > 50 ||
        typeof binding.inverted !== "boolean" ||
        (binding.role >= 4 ? binding.center !== 0 : !compatibleCalibration(axis, binding)))
      throw new Error("Invalid or changed axis mapping");
    roles.add(binding.role); codes.add(binding.code);
    return ["A", binding.role, binding.code, binding.minimum, binding.maximum,
      binding.center, binding.deadzone, binding.inverted ? 1 : 0].join(" ");
  });
  return ["WGP-PAD-1", key, "P " + player,
    ...buttonDocument.slice(2, -2).map(line => "B " + line), ...records, "END", ""].join("\n");
}
