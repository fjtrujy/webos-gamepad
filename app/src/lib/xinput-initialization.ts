import {isXInputCandidate,type NativeInput,type XInputInspection,type XInputTransferStatus} from "./management";
import {sameInput} from "./controller-identity";
import {validObservation,type InputObservation} from "./input-state";
import {axisCapabilitySignature} from "./axis-profiles";
import {buttonSignature} from "./button-mapping";

export type XInputInitResult = "cancelled" | "baseline-required" | "already-active" |
  "changed" | "already-attempted" | "command-uncertain" | "input-unverified" | "input-observed";
export interface XInputInitIO {
  list():Promise<NativeInput[]>;
  // Must independently validate the complete native fingerprint and exact instance.
  inspect(input:NativeInput):Promise<XInputInspection>;
  observe(input:NativeInput):Promise<InputObservation>;
  // Fixed native operation only. No raw USB fields cross this boundary.
  initializeOnce(input:NativeInput,instance:string):Promise<XInputTransferStatus>;
  delay():Promise<void>;
}
function eligible(input:NativeInput,items:NativeInput[]):boolean {
  return isXInputCandidate(input) &&
    !!input.sysfs && items.filter(x=>x.event===input.event).length===1 &&
    items.filter(x=>x.sysfs===input.sysfs).length===1 && items.some(x=>sameInput(x,input));
}
export function xinputSignature(o:InputObservation):string {
  return buttonSignature(o.state)+"/"+axisCapabilitySignature(o.state);
}
// Capabilities have already been checked. A reordered response is not
// physical activity; compare values by the matching kernel control code.
export function xinputActivity(a:InputObservation,b:InputObservation):boolean {
  return b.changedFrames>0||b.buttonTransitions>0||
    a.state.buttons.some(x=>b.state.buttons.find(y=>y.code===x.code)?.pressed!==x.pressed)||
    a.state.axes.some(x=>b.state.axes.find(y=>y.code===x.code)?.value!==x.value);
}

// Explicit user-consented recovery; never infer physical input from a transfer.
// Keep this attempt object for the selected instance; never auto-retry.
export class XInputInitialization {
  private attempted=false;
  private running=false;
  async run(input:NativeInput,io:XInputInitIO,active:()=>boolean,
    confirmed:boolean,actuationConfirmed:boolean,baseline:InputObservation,expectedInstance:string):Promise<XInputInitResult> {
    if(!confirmed||!active())return "cancelled";
    if(this.running||this.attempted)return "already-attempted";
    if(!actuationConfirmed||!expectedInstance||!validObservation(baseline)||baseline.lost||!baseline.state.buttons.length)return "baseline-required";
    if(baseline.changedFrames||baseline.buttonTransitions)return "already-active";
    this.running=true;
    try {
      const selected={...input}, expected=xinputSignature(baseline);
      try {
        if(!eligible(selected,await io.list()))return "changed";
        if(!active())return "cancelled";
        const inspection=await io.inspect(selected);
        if(inspection.instance!==expectedInstance)return "changed";
        if(inspection.attempted)return "already-attempted";
        if(!active())return "cancelled";
        const fresh=await io.observe(selected);
        if(!active())return "cancelled";
        if(!validObservation(fresh)||fresh.lost||xinputSignature(fresh)!==expected||!eligible(selected,await io.list()))return "changed";
        if(xinputActivity(baseline,fresh))return "already-active";
      }catch(_){return "changed";}
      if(!active())return "cancelled";
      this.attempted=true;
      try{
        const status=await io.initializeOnce(selected,expectedInstance);
        if(!active())return "cancelled";
        if(status==="already-attempted")return "already-attempted";
        if(status!=="transferred")return "command-uncertain";
      }catch(_){return active()?"command-uncertain":"cancelled";}
      for(let i=0;i<20;i++){
        if(!active())return "cancelled";
        try{
          await io.delay();
          if(!active())return "cancelled";
          if(!eligible(selected,await io.list()))return "changed";
          if(!active())return "cancelled";
          const observed=await io.observe(selected);
          if(!active())return "cancelled";
          if(!validObservation(observed)||observed.lost||xinputSignature(observed)!==expected)return "changed";
          if(xinputActivity(baseline,observed)){
            if(!eligible(selected,await io.list()))return "changed";
            const verified=await io.inspect(selected);
            if(verified.instance!==expectedInstance||!verified.attempted)return "changed";
            return active()?"input-observed":"cancelled";
          }
        }catch(_){return "changed";}
      }
      return active()?"input-unverified":"cancelled";
    }finally{this.running=false;}
  }
}
