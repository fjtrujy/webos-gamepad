import type {NativeInput} from "./management";
import {sameInput} from "./controller-identity";
import {validObservation,type InputObservation} from "./input-state";
import {axisCapabilitySignature} from "./axis-profiles";
import {buttonSignature} from "./button-mapping";

export type XInputInitResult = "cancelled" | "baseline-required" | "already-active" |
  "changed" | "already-attempted" | "command-uncertain" | "input-unverified" | "input-observed";
export interface XInputInitIO {
  list():Promise<NativeInput[]>;
  // Must independently validate the complete native fingerprint and exact instance.
  inspect(input:NativeInput):Promise<boolean>;
  observe(input:NativeInput):Promise<InputObservation>;
  // Fixed native operation only. No raw USB fields cross this boundary.
  initializeOnce(input:NativeInput):Promise<void>;
  delay():Promise<void>;
}
function eligible(input:NativeInput,items:NativeInput[]):boolean {
  return input.bus===3 && input.vendor===0x045e && input.product===0x028e && input.version===0x0110 &&
    !!input.sysfs && items.filter(x=>x.event===input.event).length===1 &&
    items.filter(x=>x.sysfs===input.sysfs).length===1 && items.some(x=>sameInput(x,input));
}
function signature(o:InputObservation):string {
  return buttonSignature(o.state)+"/"+axisCapabilitySignature(o.state);
}
// Capabilities have already been checked. A reordered response is not
// physical activity; compare values by the matching kernel control code.
function activity(a:InputObservation,b:InputObservation):boolean {
  return b.changedFrames>0||b.buttonTransitions>0||
    a.state.buttons.some(x=>b.state.buttons.find(y=>y.code===x.code)?.pressed!==x.pressed)||
    a.state.axes.some(x=>b.state.axes.find(y=>y.code===x.code)?.value!==x.value);
}

// Diagnostic workflow, transport not exposed by the production service.
// Keep this attempt object for the selected instance; never auto-retry.
export class XInputInitialization {
  private attempted=false;
  private running=false;
  async run(input:NativeInput,io:XInputInitIO,active:()=>boolean,
    confirmed:boolean,actuationConfirmed:boolean,baseline:InputObservation):Promise<XInputInitResult> {
    if(!confirmed||!active())return "cancelled";
    if(this.running||this.attempted)return "already-attempted";
    if(!actuationConfirmed||!validObservation(baseline)||baseline.lost)return "baseline-required";
    if(baseline.changedFrames||baseline.buttonTransitions)return "already-active";
    this.running=true;
    try {
      const selected={...input}, expected=signature(baseline);
      try {
        if(!eligible(selected,await io.list()))return "changed";
        if(!active())return "cancelled";
        if(!await io.inspect(selected))return "changed";
        if(!active())return "cancelled";
        const fresh=await io.observe(selected);
        if(!active())return "cancelled";
        if(!validObservation(fresh)||fresh.lost||signature(fresh)!==expected||!eligible(selected,await io.list()))return "changed";
        if(activity(baseline,fresh))return "already-active";
      }catch(_){return "changed";}
      if(!active())return "cancelled";
      this.attempted=true;
      try{await io.initializeOnce(selected);}catch(_){return active()?"command-uncertain":"cancelled";}
      for(let i=0;i<8;i++){
        if(!active())return "cancelled";
        try{
          await io.delay();
          if(!active())return "cancelled";
          if(!eligible(selected,await io.list()))return "changed";
          if(!active())return "cancelled";
          const observed=await io.observe(selected);
          if(!active())return "cancelled";
          if(!validObservation(observed)||observed.lost||signature(observed)!==expected)return "changed";
          if(activity(baseline,observed)){
            if(!eligible(selected,await io.list()))return "changed";
            return active()?"input-observed":"cancelled";
          }
        }catch(_){return "changed";}
      }
      return active()?"input-unverified":"cancelled";
    }finally{this.running=false;}
  }
}
