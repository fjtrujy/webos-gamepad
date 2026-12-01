import {actions, exportButtonProfile, type Binding} from "./button-mapping";
import {exportControllerProfile,mappingRecords,type AxisBinding} from "./controller-profile";
import {buttonSignature} from "./button-mapping";
import {validSnapshot} from "./input-state";
import type {NativeInput} from "./management";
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
  if(full){
    const fields=(lines.shift()||"").split(" ");
    if(fields.length!==2||fields[0]!=="P")throw new Error("Missing player reservation");
    player=number(fields[1],0,4);
  }
  const {buttons,axes}=parseRecords(lines,full,hats);
  exportControllerProfile(key,buttons,axes,player||0,state);
  if(hats&&!axes.some(a=>a.role>=6))throw Error("Invalid HAT profile version");
  if(!full)exportButtonProfile(key,buttons);
  return full?{buttons,axes,player}:{buttons};
}

function parseRecords(lines:string[],full:boolean,hats:boolean):{buttons:Binding[];axes:AxisBinding[]} {
  const buttons:Binding[]=[];
  const axes:AxisBinding[]=[];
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
  return {buttons,axes};
}

export const SESSION_PROFILE_MAX=4096;
function sessionHeader(input:NativeInput,state:InputSnapshot):string[] {
  if(!validSnapshot(state)||![3,5].includes(input.bus)||![input.vendor,input.product,input.version].every(n=>Number.isInteger(n)&&n>=0&&n<=65535))throw Error("Invalid controller profile");
  const keys=buttonSignature(state);
  if(!keys)throw Error("Invalid controller profile");
  return ["WGP-SESSION-1",[input.bus,input.vendor,input.product,input.version].join("/"),"K "+keys,
    ...state.axes.slice().sort((a,b)=>a.code-b.code).map(a=>`S ${a.code} ${a.minimum} ${a.maximum} ${a.flat}`)];
}

// No address, interface name, live button/axis values or player assignment.
export function exportSessionProfile(input:NativeInput,state:InputSnapshot,buttons:Binding[],axes:AxisBinding[]):string {
  const result=[...sessionHeader(input,state),...mappingRecords(buttons,axes,state),"END", ""].join("\n");
  if(result.length>SESSION_PROFILE_MAX)throw Error("Invalid controller profile");
  return result;
}

export function importSessionProfile(text:string,input:NativeInput,state:InputSnapshot):ImportedProfile {
  if(typeof text!=="string"||text.length>SESSION_PROFILE_MAX||!text.endsWith("\n")||/[^\x20-\x7e\n]/.test(text))throw Error("Invalid profile text; use the original LF format");
  const lines=text.split("\n"),header=sessionHeader(input,state);
  if(!header.every((line,i)=>line===lines[i]))throw Error("Profile does not match the selected controller");
  if(lines.pop()!==""||lines.pop()!=="END")throw Error("Missing profile terminator");
  const {buttons,axes}=parseRecords(lines.slice(header.length),true,true);
  mappingRecords(buttons,axes,state);
  return {buttons,axes};
}
