export interface InputButton { code: number; pressed: boolean; }
export interface InputAxis { code: number; value: number; minimum: number; maximum: number; flat: number; }
export interface InputSnapshot { buttons: InputButton[]; axes: InputAxis[]; }
export interface InputObservation {
  frames: number;
  changedFrames: number;
  buttonTransitions: number;
  lost: number;
  state: InputSnapshot;
}

export function validObservation(value: InputObservation): boolean {
  return !!value && integer(value.frames, 0, 1024) &&
    integer(value.changedFrames, 0, value.frames) &&
    integer(value.lost, 0, 1024) && validSnapshot(value.state) &&
    integer(value.buttonTransitions, 0, value.changedFrames * value.state.buttons.length);
}

const integer = (value: unknown, min: number, max: number): value is number =>
  typeof value === "number" && Number.isInteger(value) && value >= min && value <= max;

export function validSnapshot(value: InputSnapshot): boolean {
  if (!value || !Array.isArray(value.buttons) || value.buttons.length > 36 ||
      !Array.isArray(value.axes) || value.axes.length > 64) return false;
  const buttons = new Set<number>();
  const axes = new Set<number>();
  return value.buttons.every(b => {
    if (!b || !(integer(b.code, 0x120, 0x13f) || integer(b.code, 0x220, 0x223)) ||
        typeof b.pressed !== "boolean" || buttons.has(b.code)) return false;
    buttons.add(b.code);
    return true;
  }) && value.axes.every(a => {
    if (!a || !integer(a.code, 0, 63) || axes.has(a.code) ||
        !integer(a.minimum, -2147483648, 2147483647) ||
        !integer(a.maximum, -2147483648, 2147483647) || a.minimum >= a.maximum ||
        !integer(a.value, -2147483648, 2147483647) ||
        !integer(a.flat, 0, 2147483647)) return false;
    axes.add(a.code);
    return true;
  });
}

export function axisPercent(axis: InputAxis): number {
  return Math.round(100 * Math.max(0, Math.min(1,
    (axis.value - axis.minimum) / (axis.maximum - axis.minimum))));
}

export function stateChanged(previous: InputSnapshot, next: InputSnapshot): boolean {
  return previous.buttons.length!==next.buttons.length || previous.axes.length!==next.axes.length ||
    previous.buttons.some((b,i)=>b.code!==next.buttons[i].code || b.pressed!==next.buttons[i].pressed) ||
    previous.axes.some((a,i)=>{
      const b=next.axes[i];
      return a.code!==b.code || a.value!==b.value || a.minimum!==b.minimum ||
        a.maximum!==b.maximum || a.flat!==b.flat;
    });
}

// Kernel axis names, not an assumption about a particular controller layout.
const axes: Record<number, string> = {
  0: "X", 1: "Y", 2: "Z", 3: "RX", 4: "RY", 5: "RZ",
  16: "Hat 0 X", 17: "Hat 0 Y", 18: "Hat 1 X", 19: "Hat 1 Y"
};
export const axisName = (code: number) => axes[code] || "ABS " + code;
