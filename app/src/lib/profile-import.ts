import {actions, exportButtonProfile, type Binding} from "./button-mapping";
import {exportControllerProfile,type AxisBinding} from "./controller-profile";
import type {InputSnapshot} from "./input-state";

export interface ImportedProfile {
  buttons:Binding[];
  axes?:AxisBinding[];
  player?:number;
}

function number(text:string,min:number,max:number):number {
  if(!/^(0|-?[1-9][0-9]*)$/.test(text))throw new Error("Invalid profile number");
  const n=Number(text);
  if(!Number.isSafeInteger(n)||n<min||n>max)throw new Error("Profile number out of range");
  return n;
}

// Match the native C parser's bounded ASCII/LF format. Validate against
// the selected live snapshot before exposing any imported controls.
export function importNativeProfile(text:string,key:string,state:InputSnapshot):ImportedProfile {
  if(typeof text!=="string"||text.length>1024||!text.endsWith("\n")||/[^\x20-\x7e\n]/.test(text))
    throw new Error("Invalid profile text; use the original LF format");
  const lines=text.split("\n");
  const version=lines.shift();
  const hats=version==="WGP-PAD-2";
  const full=version==="WGP-PAD-1"||hats;
  if(!full&&version!=="WGP-BUTTONS-1")throw new Error("Unsupported profile format");
  if(lines.shift()!==key)throw new Error("Profile does not match the selected controller");
  if(lines.pop()!==""||lines.pop()!=="END")throw new Error("Missing profile terminator");
  let player:number|undefined;
  const buttons:Binding[]=[];
  const axes:AxisBinding[]=[];
  if(full){
    const fields=(lines.shift()||"").split(" ");
    if(fields.length!==2||fields[0]!=="P")throw new Error("Missing player reservation");
    player=number(fields[1],0,4);
  }
  for(const line of lines){
    const fields=line.split(" ");
    if(full&&fields[0]==="A"){
      if(fields.length!==8||axes.length>=(hats?8:6))throw new Error("Invalid axis record");
      axes.push({role:number(fields[1],0,hats?7:5),code:number(fields[2],0,63),
        minimum:number(fields[3],-2147483648,2147483647),
        maximum:number(fields[4],-2147483648,2147483647),
        center:number(fields[5],-2147483648,2147483647),
        deadzone:number(fields[6],0,50),inverted:number(fields[7],0,1)===1});
    }else{
      if(full&&fields.shift()!=="B")throw new Error("Unknown profile record");
      if(fields.length!==2||buttons.length>=16)throw new Error("Invalid button record");
      buttons.push({action:actions[number(fields[0],0,15)],code:number(fields[1],0,65535)});
    }
  }
  // Reuse export validation to reject duplicate roles/codes, malformed
  // signatures and mismatched ranges. Button-only imports retain axes.
  exportControllerProfile(key,buttons,axes,player||0,state);
  if(hats&&!axes.some(a=>a.role>=6))throw Error("Invalid HAT profile version");
  if(!full)exportButtonProfile(key,buttons);
  return full?{buttons,axes,player}:{buttons};
}
