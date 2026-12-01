import { actions, validBindings, exportButtonProfile, mappedButtons, type Action, type Binding } from "./button-mapping";
import { calibratedValue, compatibleCalibration, defaultCalibration, type AxisCalibration } from "./calibration";
import { validSnapshot, type InputAxis, type InputSnapshot } from "./input-state";

export const axisRoles = ["Left stick X", "Left stick Y", "Right stick X", "Right stick Y", "Left trigger", "Right trigger", "D-pad horizontal", "D-pad vertical"] as const;
export const DPAD_X=6,DPAD_Y=7;
export interface AxisBinding {
  role: number;
  code: number;
  minimum: number;
  maximum: number;
  center: number;
  deadzone: number;
  inverted: boolean;
}

const hatActions:Record<number,[Action,Action]>={ [DPAD_X]:["Left","Right"],[DPAD_Y]:["Up","Down"] };
export function isDigitalHat(axis:InputAxis):boolean {
  return axis.code>=16&&axis.code<=23&&axis.minimum===-1&&axis.maximum===1&&axis.flat===0;
}
function validHatBinding(binding:AxisBinding,axis:InputAxis):boolean {
  return isDigitalHat(axis)&&binding.minimum===-1&&binding.maximum===1&&binding.center===0&&binding.deadzone===0&&typeof binding.inverted==="boolean";
}
export function hatConflict(buttons:Binding[],axes:AxisBinding[]):boolean {
  return axes.some(a=>hatActions[a.role]&&buttons.some(b=>hatActions[a.role].includes(b.action)));
}
/* A conflicting persisted configuration must never present a guessed
 * direction. Omit both directions of the conflicting hat pair. */
export function mappedControlButtons(snapshot:InputSnapshot,buttons:Binding[],axes:AxisBinding[]):{action:Action;pressed:boolean}[]{
  let result=mappedButtons(snapshot,buttons);
  for(const role of [DPAD_X,DPAD_Y]){
    const matches=axes.filter(a=>a.role===role),pair=hatActions[role];
    if(!matches.length)continue;
    result=result.filter(b=>!pair.includes(b.action));
    if(matches.length!==1||buttons.some(b=>pair.includes(b.action)))continue;
    const binding=matches[0],found=snapshot.axes.filter(a=>a.code===binding.code);
    if(found.length!==1||axes.filter(a=>a.code===binding.code).length!==1||!validHatBinding(binding,found[0])||![-1,0,1].includes(found[0].value))continue;
    const value=binding.inverted?-found[0].value:found[0].value;
    result.push({action:pair[0],pressed:value<0},{action:pair[1],pressed:value>0});
  }
  return result;
}

// Logical preview uses explicit roles only. Undefined is unavailable,
// never a neutral value for an unmapped or changed control.
export function logicalAxisValue(snapshot: InputSnapshot, bindings: AxisBinding[], role: number): number | undefined {
  const matches = bindings.filter(b => b.role === role);
  if (matches.length !== 1 || role < 0 || role >= DPAD_X) return undefined;
  const binding = matches[0], axis = snapshot.axes.find(a => a.code === binding.code);
  if (!axis || bindings.filter(b => b.code === axis.code).length !== 1 ||
      !validSnapshot({ buttons: [], axes: [axis] }) ||
      binding.minimum !== axis.minimum || binding.maximum !== axis.maximum ||
      !Number.isInteger(binding.deadzone) || binding.deadzone < 0 || binding.deadzone > 50 ||
      typeof binding.inverted !== "boolean") return undefined;
  if (role < 4) return compatibleCalibration(axis, binding) ? calibratedValue(axis, binding) : undefined;
  if (binding.center !== 0) return undefined;
  const raw = Math.max(0, Math.min(1, (axis.value - axis.minimum) / (axis.maximum - axis.minimum)));
  const deadzone = binding.deadzone / 100;
  return Math.max(0, ((binding.inverted ? 1 - raw : raw) - deadzone) / (1 - deadzone));
}

export function assignNativeAxis(bindings: AxisBinding[], role: number, axis: InputAxis, saved?: AxisCalibration): AxisBinding[] {
  if (!Number.isInteger(role) || role < 0 || role >= axisRoles.length ||
      !validSnapshot({ buttons: [], axes: [axis] })) throw new Error("Invalid axis assignment");
  const others = bindings.filter(binding => binding.role !== role);
  if (others.some(binding => binding.code === axis.code)) throw new Error("Axis already assigned; release it first");
  let settings: AxisCalibration;
  if(role>=DPAD_X){
    if(!isDigitalHat(axis))throw Error("D-pad roles require a digital HAT axis");
    settings={minimum:-1,maximum:1,center:0,deadzone:0,inverted:false};
  }else if (role >= 4) {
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
  if (!Number.isInteger(player) || player < 0 || player > 4 || !validSnapshot(snapshot)) throw new Error("Invalid controller profile");
  exportButtonProfile(key, buttons);
  if (key.split("/").pop() !== snapshot.buttons.map(b => b.code).sort((a,b) => a-b).join(","))
    throw new Error("Button capabilities changed");
  const records = mappingRecords(buttons,axes,snapshot);
  return [axes.some(a=>a.role>=DPAD_X)?"WGP-PAD-2":"WGP-PAD-1", key, "P " + player,
    ...records, "END", ""].join("\n");
}

export function mappingRecords(buttons:Binding[],axes:AxisBinding[],snapshot:InputSnapshot):string[] {
  if(!validSnapshot(snapshot)||!validBindings(buttons,snapshot.buttons.map(b=>b.code))||
     !Array.isArray(axes)||axes.length>axisRoles.length||axes.some(a=>!a))throw Error("Invalid controller profile");
  if(hatConflict(buttons,axes))throw Error("D-pad button and HAT assignments conflict");
  const roles = new Set<number>(), codes = new Set<number>();
  const records = axes.slice().sort((a,b) => a.role-b.role).map(binding => {
    const axis = snapshot.axes.find(a => a.code === binding.code);
    if (!Number.isInteger(binding.role) || binding.role < 0 || binding.role >= axisRoles.length ||
        roles.has(binding.role) || codes.has(binding.code) || !axis ||
        binding.minimum !== axis.minimum || binding.maximum !== axis.maximum ||
        !Number.isInteger(binding.deadzone) || binding.deadzone < 0 || binding.deadzone > 50 ||
        typeof binding.inverted !== "boolean" ||
        (binding.role>=DPAD_X?!validHatBinding(binding,axis):binding.role >= 4 ? binding.center !== 0 : !compatibleCalibration(axis, binding)))
      throw new Error("Invalid or changed axis mapping");
    roles.add(binding.role); codes.add(binding.code);
    return ["A", binding.role, binding.code, binding.minimum, binding.maximum,
      binding.center, binding.deadzone, binding.inverted ? 1 : 0].join(" ");
  });
  return [...buttons.slice().sort((a,b)=>actions.indexOf(a.action)-actions.indexOf(b.action)).map(b=>`B ${actions.indexOf(b.action)} ${b.code}`),...records];
}
