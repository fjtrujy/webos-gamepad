import {controllerFamily} from "./controller-family";
import {validSnapshot} from "./input-state";
import {validCapabilities} from "./capabilities";
import {exportConfiguration,parseConfiguration,backupCounts} from "./configuration-backup";
import type {ProfileStorage} from "./profiles";
import type {NativeInput,GamepadManager} from "./management";

type DiagnosticIO=Pick<GamepadManager,"listAdapters"|"listNativeInputs"|"sampleInput"|"readCapabilities"|"brokerStatus">;
type Result<T>={status:"ok";data:T}|{status:"unavailable"};
async function attempt<T>(operation:()=>Promise<T>):Promise<Result<T>>{
  try{return {status:"ok",data:await operation()};}
  catch(_){return {status:"unavailable"};}
}
function metadata(input:NativeInput){
  return {family:controllerFamily(input).id,bus:input.bus,vendor:input.vendor,product:input.product,version:input.version,
    joystickReported:!!input.joystick};
}

// Explicit allowlist. Do not copy entire LS2 results, arbitrary errors,
// names, addresses, paths, input values, or any raw saved configuration.
export async function collectDiagnostics(io:DiagnosticIO,storage:ProfileStorage,active:()=>boolean,mock:boolean){
  let settings:Result<number[]>={status:"unavailable"};
  try{settings={status:"ok",data:backupCounts(parseConfiguration(exportConfiguration(storage)))};}catch(_){}
  if(!active())return undefined;
  const adapters=await attempt(async()=>{
    const list=await io.listAdapters();
    return {count:list.length,powered:list.filter(a=>a.powered===true).length};
  });
  if(!active())return undefined;
  const broker=await attempt(async()=>{
    const status=await io.brokerStatus();
    return status.mode==="absent"?{mode:"absent"}:{mode:status.mode,protocolVersion:status.protocolVersion};
  });
  if(!active())return undefined;
  const inventory=await attempt(()=>io.listNativeInputs());
  if(!active())return undefined;
  const controllers=[];
  if(inventory.status==="ok"){
    const inputs=inventory.data;
    for(let i=0;i<Math.min(inputs.length,4);i++){
      if(!active())return undefined;
      const input=inputs[i];
      const sample=await attempt(async()=>{
        const s=await io.sampleInput(input);
        if(!validSnapshot(s))throw new Error("invalid snapshot");
        return {buttonCodes:s.buttons.map(b=>b.code).sort((a,b)=>a-b),
          axes:s.axes.map(a=>({code:a.code,minimum:a.minimum,maximum:a.maximum,flat:a.flat})).sort((a,b)=>a.code-b.code)};
      });
      if(!active())return undefined;
      const capabilities=await attempt(async()=>{
        const c=await io.readCapabilities(input);
        if(!validCapabilities(c))throw new Error("invalid capabilities");
        return {batteryPresent:c.batteryPresent,ledCount:c.ledCount,rumble:c.rumble,effectSlots:c.effectSlots,...(c.auxiliary?{auxiliary:c.auxiliary}:{})};
      });
      if(!active())return undefined;
      controllers.push({...metadata(input),sample,capabilities});
    }
  }
  return {format:"webos-gamepad-diagnostics",version:1,source:mock?"simulation":"device",
    adapters,broker,inventory:inventory.status==="ok"?{status:"ok",count:inventory.data.length,
      sampled:controllers.length,controllers}:{status:"unavailable"},settings};
}
