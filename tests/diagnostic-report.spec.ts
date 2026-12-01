import {test,expect} from "@playwright/test";
import {collectDiagnostics} from "../app/src/lib/diagnostic-report";
import type {NativeInput} from "../app/src/lib/management";
const input:NativeInput={bus:5,vendor:1356,product:616,version:1,name:"PRIVATE-NAME",
  unique:"02:11:22:33:44:55",physical:"PRIVATE-PHYS",sysfs:"/devices/private/input/input1",event:"event123",joystick:"js123"};
const storage={getItem:()=>null,setItem:()=>{throw new Error("unexpected write");}};
function fixture(){
  const calls:string[]=[];
  return {calls,io:{
    brokerStatus:async()=>({mode:"recovery" as const,protocolVersion:2 as const,remainingMs:120000}),
    listAdapters:async()=>[{address:"AA:BB:CC:DD:EE:FF",powered:true}],
    listNativeInputs:async()=>Array.from({length:6},(_,i)=>({...input,event:`event${123+i}`,sysfs:`/devices/private/input/input${i+1}`})),
    sampleInput:async()=>{calls.push("sample");return {buttons:[{code:304,pressed:true}],
      axes:[{code:0,value:123456,minimum:0,maximum:255,flat:4}]};},
    readCapabilities:async()=>{calls.push("capabilities");return {batteryPresent:true,capacity:67,charge:"charging" as const,
      ledCount:4,rumble:"advertised" as const,effectSlots:16,writeEnabled:false as const};}
  }};
}
test("diagnostic report allowlists model and capability data and limits collection to four interfaces",async()=>{
  const f=fixture();
  const report=await collectDiagnostics(f.io,storage,()=>true,true);
  expect(report).toMatchObject({source:"simulation",broker:{status:"ok",data:{mode:"recovery",protocolVersion:2}},adapters:{status:"ok",data:{count:1,powered:1}},
    inventory:{status:"ok",count:6,sampled:4},settings:{status:"ok",data:[0,0,0,0]}});
  expect(f.calls).toEqual(["sample","capabilities","sample","capabilities","sample","capabilities","sample","capabilities"]);
  const serialized=JSON.stringify(report);
  for(const secret of ["PRIVATE","02:11:22:33:44:55","AA:BB:CC:DD:EE:FF","event123","js123","/devices/private","123456",'"pressed"','"capacity"','"value"'])
    expect(serialized).not.toContain(secret);
});
test("diagnostic report omits raw errors and stops further reads after cancellation",async()=>{
  const f=fixture();
  const report=await collectDiagnostics({...f.io,listAdapters:async()=>{throw new Error("PRIVATE-ERROR");},
    sampleInput:async()=>{throw new Error("PRIVATE-ERROR");}},storage,()=>true,false);
  expect(JSON.stringify(report)).not.toContain("PRIVATE");
  expect(report?.adapters).toEqual({status:"unavailable"});
  let active=true;
  const cancelled=await collectDiagnostics({...f.io,sampleInput:async()=>{active=false;return {buttons:[],axes:[]};}},
    storage,()=>active,false);
  expect(cancelled).toBeUndefined();
  expect(f.calls.filter(c=>c==="capabilities")).toHaveLength(4);
});
test("diagnostics discard stale samples and skip ambiguous interfaces without leaking identity",async()=>{
  const f=fixture();let reads=0;
  const other={...input,event:"event124",sysfs:"/devices/private/input/input2"};
  const report=await collectDiagnostics({...f.io,listNativeInputs:async()=>++reads===1?[input,other,{...other}]:[{...input,physical:"changed"},other]},storage,()=>true,false);
  expect(f.calls).toEqual(["sample","capabilities"]);
  expect(report?.inventory).toMatchObject({status:"ok",count:3,sampled:3,controllers:[
    {identity:"changed",sample:{status:"unavailable"},capabilities:{status:"unavailable"}},
    {identity:"ambiguous",sample:{status:"unavailable"},capabilities:{status:"unavailable"}},
    {identity:"ambiguous",sample:{status:"unavailable"},capabilities:{status:"unavailable"}}]});
  expect(JSON.stringify(report)).not.toContain("/devices/");
  const unavailable=await collectDiagnostics({...f.io,listNativeInputs:async()=>{if(++reads>3)throw Error("PRIVATE");return [input];}},storage,()=>true,false);
  expect(unavailable?.inventory).toMatchObject({controllers:[{identity:"unavailable",sample:{status:"unavailable"},capabilities:{status:"unavailable"}}]});
});
