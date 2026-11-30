import {test,expect} from "@playwright/test";
import {XInputInitialization,type XInputInitIO} from "../app/src/lib/xinput-initialization";
import type {NativeInput} from "../app/src/lib/management";
import type {InputObservation} from "../app/src/lib/input-state";
const pad:NativeInput={bus:3,vendor:0x045e,product:0x028e,version:0x0110,name:"Controller",unique:"",physical:"usb-mock",sysfs:"/devices/usb/input/input8",event:"event6",joystick:"js3"};
function observation(changed=false):InputObservation{return {frames:changed?2:0,changedFrames:changed?2:0,buttonTransitions:changed?2:0,lost:0,state:{buttons:[{code:304,pressed:false}],axes:[]}};}
function fixture(){
  let queries=0,reads=0,inspections=0; const workflow=new XInputInitialization();
  const io:XInputInitIO={list:async()=>[pad],inspect:async()=>{++inspections;return true;},observe:async()=>{++reads;return observation(queries>0);},initializeOnce:async()=>{++queries;},delay:async()=>{}};
  return {io,workflow,queries:()=>queries,reads:()=>reads,inspections:()=>inspections};
}
test("XInput initialization requires actuation confirmation and inactive baseline",async()=>{
  const f=fixture();
  expect(await f.workflow.run(pad,f.io,()=>true,false,true,observation())).toBe("cancelled");
  expect(await f.workflow.run(pad,f.io,()=>true,true,false,observation())).toBe("baseline-required");
  expect(await f.workflow.run(pad,f.io,()=>true,true,true,observation(true))).toBe("already-active");
  expect(f.queries()).toBe(0);expect(f.inspections()).toBe(0);
  expect(await f.workflow.run(pad,f.io,()=>true,true,true,observation())).toBe("input-observed");
  expect(await f.workflow.run(pad,f.io,()=>true,true,true,observation())).toBe("already-attempted");
  expect(f.queries()).toBe(1);
});
test("XInput rejects duplicates, mismatching fingerprints and new activity before command",async()=>{
  const f=fixture();
  for(const io of [{...f.io,list:async()=>[pad,{...pad,sysfs:"/devices/other"}]},{...f.io,inspect:async()=>false}])
    expect(await f.workflow.run(pad,io,()=>true,true,true,observation())).toBe("changed");
  expect(await f.workflow.run(pad,{...f.io,observe:async()=>observation(true)},()=>true,true,true,observation())).toBe("already-active");
  expect(f.queries()).toBe(0);
});
test("XInput uncertain result and silent input consume the one attempt",async()=>{
  const f=fixture();
  expect(await f.workflow.run(pad,{...f.io,initializeOnce:async()=>{throw Error("timeout");}},()=>true,true,true,observation())).toBe("command-uncertain");
  expect(await f.workflow.run(pad,f.io,()=>true,true,true,observation())).toBe("already-attempted");
  const g=fixture();
  expect(await g.workflow.run(pad,{...g.io,observe:async()=>observation()},()=>true,true,true,observation())).toBe("input-unverified");
  expect(g.queries()).toBe(1);
});
test("XInput cancellation, capability changes and re-enumeration cannot verify input",async()=>{
  const f=fixture(); let active=true;
  expect(await f.workflow.run(pad,{...f.io,delay:async()=>{active=false;}},()=>active,true,true,observation())).toBe("cancelled");
  expect(f.queries()).toBe(1);
  const g=fixture();
  expect(await g.workflow.run(pad,{...g.io,observe:async()=>g.queries()?{...observation(true),state:{buttons:[{code:305,pressed:false}],axes:[]}}:observation()},()=>true,true,true,observation())).toBe("changed");
  const h=fixture();
  expect(await h.workflow.run(pad,{...h.io,list:async()=>h.queries()?[{...pad,sysfs:"/devices/new/input/input9"}]:[pad]},()=>true,true,true,observation())).toBe("changed");
});
test("XInput reordered controls are not activity and concurrent requests cannot duplicate a command",async()=>{
  const f=fixture();
  const baseline=observation();baseline.state.buttons.push({code:305,pressed:false});
  const reordered={...baseline,state:{buttons:baseline.state.buttons.slice().reverse(),axes:[]}};
  const io={...f.io,observe:async()=>reordered};
  const first=f.workflow.run(pad,io,()=>true,true,true,baseline);
  expect(await f.workflow.run(pad,io,()=>true,true,true,baseline)).toBe("already-attempted");
  expect(await first).toBe("input-unverified");
  expect(f.queries()).toBe(1);
});
