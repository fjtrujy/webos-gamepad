import {actions,buttonSignature,assignButton,type Binding} from "./button-mapping";
import {axisCapabilitySignature} from "./axis-profiles";
import {sameInput} from "./controller-identity";
import type {NativeInput} from "./management";
import type {InputSnapshot} from "./input-state";

export interface GuidedMapping {
  input:NativeInput;schema:string;losses:number;index:number;bindings:Binding[];
  phase:"release"|"press"|"candidate"|"complete"|"invalid";
  candidate?:number;problem?:"multiple"|"used"|"changed";
}
function schema(state:InputSnapshot):string {
  const keys=buttonSignature(state);
  if(!keys)throw Error("Invalid control capabilities");
  return keys+"/"+axisCapabilitySignature(state);
}
function invalid(w:GuidedMapping):GuidedMapping {
  return {...w,phase:"invalid",candidate:undefined,bindings:[],problem:"changed"};
}
export function startGuidedMapping(input:NativeInput,state:InputSnapshot,losses:number):GuidedMapping {
  const wizard:GuidedMapping={input:{...input},schema:schema(state),losses,index:0,bindings:[],phase:"release"};
  return observeGuidedMapping(wizard,input,state,losses);
}

// Only sampled state, not a reconstruction of short presses. A quiet
// baseline is required before accepting a new single-button candidate.
// Confirmation and replacement of the actual preview are separate actions.
export function observeGuidedMapping(w:GuidedMapping,input:NativeInput,state:InputSnapshot,losses:number):GuidedMapping {
  if(w.phase==="invalid")return w;
  try{if(!sameInput(w.input,input)||w.schema!==schema(state)||w.losses!==losses)return invalid(w);}catch(_){return invalid(w);}
  if(w.phase==="complete")return w;
  const held=state.buttons.filter(b=>b.pressed);
  if(w.phase==="release")return held.length?w:{...w,phase:"press",problem:undefined};
  if(w.phase==="candidate"){
    if(!held.length||held.length===1&&held[0].code===w.candidate)return w;
    return {...w,phase:"release",candidate:undefined,problem:"multiple"};
  }
  if(!held.length)return w;
  if(held.length!==1)return {...w,phase:"release",problem:"multiple"};
  const code=held[0].code;
  if(w.bindings.some(b=>b.code===code))return {...w,phase:"release",problem:"used"};
  return {...w,phase:"candidate",candidate:code,problem:undefined};
}

export function advanceGuidedMapping(w:GuidedMapping,input:NativeInput,state:InputSnapshot,losses:number,confirm:boolean):GuidedMapping {
  const checked=observeGuidedMapping(w,input,state,losses);
  if(checked.phase==="invalid"||checked.phase==="complete")return checked;
  // Never turn a press observed only inside the confirmation click into
  // an accepted binding. It must already be displayed as a candidate.
  if(confirm&&(w.phase!=="candidate"||checked.phase!=="candidate"||checked.candidate!==w.candidate))return checked;
  const bindings=confirm?assignButton(checked.bindings,actions[checked.index],checked.candidate,state.buttons.map(b=>b.code)):checked.bindings;
  const index=checked.index+1;
  return observeGuidedMapping({...checked,index,bindings,phase:index===actions.length?"complete":"release",candidate:undefined,problem:undefined},input,state,losses);
}
