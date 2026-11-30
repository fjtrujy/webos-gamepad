import { canonicalAddress, reconcileControllers, type Controller } from "./controller-identity";
import { profileAddress, type Profiles } from "./profiles";
import type { NativeInput } from "./management";
import type { InputSnapshot } from "./input-state";

export interface TestPosition { slot: number; input?: NativeInput; name?: string; }
export interface TestReading { slot: number; state?: InputSnapshot; error?: string; }

export function sameInput(a: NativeInput,b: NativeInput): boolean {
  return a.bus === b.bus && a.vendor === b.vendor && a.product === b.product &&
    a.version === b.version && a.name === b.name && a.unique === b.unique &&
    a.physical === b.physical && a.sysfs === b.sysfs && a.event === b.event;
}

// Only unambiguous single-interface controllers. Multiple interfaces
// require the individual tester's explicit interface selection.
export function candidates(inputs: NativeInput[]): Controller[] {
  return reconcileControllers([],inputs).filter(c => c.native.length === 1 &&
    (!c.native[0].unique || !!profileAddress(c)) &&
    inputs.filter(i => i.event === c.native[0].event).length === 1 &&
    inputs.filter(i => i.sysfs.replace(/\/input\/input[0-9]+$/, "") ===
      c.native[0].sysfs.replace(/\/input\/input[0-9]+$/, "")).length === 1);
}

export function initialPositions(inputs: NativeInput[], profiles: Profiles): TestPosition[] {
  const available = candidates(inputs);
  return [1,2,3,4].map(slot => {
    const entry = profiles.entries.find(p => p.slot === slot);
    const c = entry && available.find(c => profileAddress(c) === entry.address);
    return {slot,input:c?.native[0],name:c?.name};
  });
}

export function assignPosition(positions: TestPosition[], slot: number, controller?: Controller): TestPosition[] {
  if (!positions.some(p => p.slot === slot)) throw new Error("Invalid test position");
  if (controller && (controller.native.length !== 1 || positions.some(p => p.slot !== slot &&
      p.input && (sameInput(p.input,controller.native[0]) || p.input.event === controller.native[0].event ||
        (!!canonicalAddress(p.input.unique) && canonicalAddress(p.input.unique) === canonicalAddress(controller.native[0].unique))))))
    throw new Error("Controller already assigned");
  return positions.map(p => p.slot === slot ? {slot,input:controller?.native[0],name:controller?.name} : p);
}

// The service allows exactly one native operation in flight. One sweep
// checks fresh inventory and samples sequentially, rotating the first
// position. It never silently reassigns a disconnected controller.
export async function readPositions(positions: TestPosition[], first: number,
  io: {listNativeInputs(): Promise<NativeInput[]>; sampleInput(input: NativeInput): Promise<InputSnapshot>},
  active: () => boolean, publish: (reading: TestReading) => void): Promise<void> {
  const current = candidates(await io.listNativeInputs());
  for (let offset=0;offset<positions.length;offset++) {
    if (!active()) return;
    const position = positions[(first+offset)%positions.length];
    if (!position.input) continue;
    if (!current.some(c => sameInput(c.native[0],position.input))) {
      publish({slot:position.slot,error:"Controller changed, disconnected or ambiguous"});
      continue;
    }
    try {
      const state = await io.sampleInput(position.input);
      if (active()) publish({slot:position.slot,state});
    } catch (_) {
      if (active()) publish({slot:position.slot,error:"Input unavailable"});
    }
  }
}
