import { controllerAddress, reconcileControllers, sameInput, type Controller } from "./controller-identity";
import { profileAddress, type Profiles } from "./profiles";
import type { NativeInput,CaptureReading,CaptureSelection } from "./management";
import type { InputSnapshot } from "./input-state";
import {buttonSignature,type Binding} from "./button-mapping";
import {axisCapabilitySignature} from "./axis-profiles";
import type {AxisBinding} from "./controller-profile";
import {exportSessionProfile,importSessionProfile} from "./profile-import";
import {suggestedMapping} from "./mapping-template";

export interface TestPosition { slot: number; input?: NativeInput; name?: string; }
export interface TestReading { slot: number; state?: InputSnapshot; error?: string; capture?:CaptureReading; }
export interface TestMapping {slot:number;input:NativeInput;buttons:Binding[];axes:AxisBinding[];schema:string;source:"imported"|"suggested";}

function schema(state:InputSnapshot):string {
  const buttons=buttonSignature(state);
  if(!buttons)throw Error("Invalid control capabilities");
  return buttons+"/"+axisCapabilitySignature(state);
}

/* A capture can already have resynchronized to ready while its cumulative
 * loss count is nonzero. A valid final snapshot is not a continuous input
 * history. Require a clean capture before accepting temporary mappings. */
function cleanReading(reading:TestReading):boolean {
  return !reading.error&&(!reading.capture||(reading.capture.status==="ready"&&reading.capture.lost===0&&!reading.capture.saturated));
}

export function testMapping(position:TestPosition,reading:TestReading,text?:string):TestMapping {
  if(!position.input||!reading.state||position.slot!==reading.slot||!cleanReading(reading))throw Error("Awaiting fresh input");
  const input=position.input,state=reading.state;
  const map=text===undefined?suggestedMapping(input,state):importSessionProfile(text,input,state);
  if(!map)throw Error("No supported mapping suggestion for this interface");
  const axes=map.axes||[];
  // Validate both suggestions and imports under the same schema rules.
  exportSessionProfile(input,state,map.buttons,axes);
  return {slot:position.slot,input:{...input},buttons:map.buttons,axes,schema:schema(state),source:text===undefined?"suggested":"imported"};
}

export function testMappingMatches(mapping:TestMapping,position:TestPosition,reading:TestReading):boolean {
  if(!position.input||!reading.state||!cleanReading(reading)||position.slot!==mapping.slot||reading.slot!==mapping.slot||!sameInput(mapping.input,position.input))return false;
  try{return schema(reading.state)===mapping.schema;}catch(_){return false;}
}

export {sameInput};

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
        (!!controllerAddress(p.input) && controllerAddress(p.input) === controllerAddress(controller.native[0]))))))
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

export async function capturePositions(positions:TestPosition[],inputs:NativeInput[],
  capture:(players:CaptureSelection[])=>Promise<CaptureReading[]>,active:()=>boolean,publish:(reading:TestReading)=>void):Promise<void>{
  const current=candidates(inputs),selected:CaptureSelection[]=[];
  for(const p of positions){
    if(!active())return;
    if(!p.input)continue;
    if(current.some(c=>sameInput(c.native[0],p.input)))selected.push({slot:p.slot,input:p.input});
    else publish({slot:p.slot,error:"Controller changed, disconnected or ambiguous"});
  }
  if(!selected.length)return;
  try{
    const readings=await capture(selected);
    if(active())for(const r of readings)publish({slot:r.slot,state:r.state||undefined,capture:r,error:r.status==="ready"?undefined:r.status==="lost"?"Event loss detected; transition counts may be incomplete.":"Controller changed, disconnected or ambiguous"});
  }catch(_){if(active())for(const p of selected)publish({slot:p.slot,error:"Simultaneous capture unavailable"});}
}
