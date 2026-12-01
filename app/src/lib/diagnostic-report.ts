import {controllerFamily} from "./controller-family";
import {validSnapshot} from "./input-state";
import {validCapabilities} from "./capabilities";
import {sameInput} from "./controller-identity";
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
function uniqueMatch(input:NativeInput,inventory:NativeInput[]):boolean {
  const matches=inventory.filter(d=>d.event===input.event||d.sysfs===input.sysfs);
  return matches.length===1&&sameInput(matches[0],input);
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
      const unique=uniqueMatch(input,inputs);
      const sample=unique?await attempt(async()=>{
        const s=await io.sampleInput(input);
        if(!validSnapshot(s))throw new Error("invalid snapshot");
        return {buttonCodes:s.buttons.map(b=>b.code).sort((a,b)=>a-b),
          axes:s.axes.map(a=>({code:a.code,minimum:a.minimum,maximum:a.maximum,flat:a.flat})).sort((a,b)=>a.code-b.code)};
      }):{status:"unavailable" as const};
      if(!active())return undefined;
      const capabilities=unique?await attempt(async()=>{
        const c=await io.readCapabilities(input);
        if(!validCapabilities(c))throw new Error("invalid capabilities");
        return {batteryPresent:c.batteryPresent,ledCount:c.ledCount,rumble:c.rumble,effectSlots:c.effectSlots,
          playerLedReported:c.playerLedMask!==undefined||c.dualsenseLeds?.playerMask!==undefined,
          lightbarReported:c.lightbar!==undefined||c.dualsenseLeds?.lightbar!==undefined,
          ...(c.playstationVersions?{playstationVersions:c.playstationVersions}:{}),...(c.auxiliary?{auxiliary:c.auxiliary}:{})};
      }):{status:"unavailable" as const};
      if(!active())return undefined;
      controllers.push({input,unique,report:{...metadata(input),sample,capabilities}});
    }
  }
  // An earlier sample is not evidence that the same interface survived
  // until publication. Keep the opening model metadata, but never mix
  // stale capability/sample data with a changed or ambiguous instance.
  const finalInventory=inventory.status==="ok"?await attempt(()=>io.listNativeInputs()):{status:"unavailable" as const};
  if(!active())return undefined;
  const checked=controllers.map(c=>{
    const identity=!c.unique?"ambiguous":finalInventory.status!=="ok"?"unavailable":uniqueMatch(c.input,finalInventory.data)?"matched":"changed";
    return {...c.report,identity,...(identity!=="matched"?{sample:{status:"unavailable" as const},capabilities:{status:"unavailable" as const}}:{})};
  });
  return {format:"webos-gamepad-diagnostics",version:1,source:mock?"simulation":"device",
    adapters,broker,inventory:inventory.status==="ok"?{status:"ok",count:inventory.data.length,
      sampled:checked.length,controllers:checked}:{status:"unavailable"},settings};
}
