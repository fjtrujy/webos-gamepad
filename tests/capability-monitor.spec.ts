import {test,expect} from "@playwright/test";
import {readFreshCapabilities,currentCapabilities,batteryBand,CAPABILITY_MAX_AGE_MS} from "../app/src/lib/capability-monitor";
import type {Capabilities} from "../app/src/lib/capabilities";
import type {NativeInput} from "../app/src/lib/management";
import {readBatteryOverview,expireBatteryOverview} from "../app/src/lib/battery-overview";
const input:NativeInput={bus:3,vendor:0x054c,product:0x0268,version:1,name:"Fixture",unique:"",physical:"usb",sysfs:"/devices/fixture/input/input6",event:"event6",joystick:"js0"};
const caps:Capabilities={batteryPresent:true,capacity:67,charge:"charging",ledCount:4,rumble:"unknown",effectSlots:null,writeEnabled:false};
test("read-only capability monitor samples exact identity before and after, then expires",async()=>{
  let now=1000,lists=0,reads=0;
  const r=await readFreshCapabilities(input,{listNativeInputs:async()=>{lists++;return [input];},readCapabilities:async()=>{reads++;now+=100;return caps;}},()=>true,()=>now);
  expect(r).toEqual({state:"fresh",caps,sampledAt:1000});
  expect([lists,reads]).toEqual([2,1]);
  expect(currentCapabilities(r,1000+CAPABILITY_MAX_AGE_MS-1)).toEqual(r);
  expect(currentCapabilities(r,1000+CAPABILITY_MAX_AGE_MS)).toEqual({state:"stale"});
  expect(currentCapabilities(r,999)).toEqual({state:"stale"});
});
test("duplicate aliases and removed or reused input never expose previous battery",async()=>{
  for(const rows of [[],[{...input,vendor:0x045e}],[input,{...input,sysfs:"/devices/other/input/input6"}]]){
    let reads=0;
    expect(await readFreshCapabilities(input,{listNativeInputs:async()=>rows,readCapabilities:async()=>{reads++;return caps;}},()=>true,()=>0)).toEqual({state:"changed"});
    expect(reads).toBe(0);
  }
  let lists=0;
  expect(await readFreshCapabilities(input,{listNativeInputs:async()=>++lists===1?[input]:[{...input,sysfs:"/devices/new/input/input6"}],readCapabilities:async()=>caps},()=>true,()=>0)).toEqual({state:"changed"});
});
test("hidden, failed or slow samples cannot return cached values",async()=>{
  let active=true,now=0;
  const io={listNativeInputs:async()=>[input],readCapabilities:async()=>caps};
  expect(await readFreshCapabilities(input,{...io,readCapabilities:async()=>{active=false;return caps;}},()=>active,()=>now)).toEqual({state:"paused"});
  active=true;
  expect(await readFreshCapabilities(input,{...io,readCapabilities:async()=>{throw Error("unavailable");}},()=>active,()=>now)).toEqual({state:"unavailable"});
  expect(await readFreshCapabilities(input,{...io,readCapabilities:async()=>{now+=30000;return caps;}},()=>active,()=>now)).toEqual({state:"stale"});
  expect(await readFreshCapabilities(input,{...io,readCapabilities:async()=>({...caps,capacity:101})},()=>active,()=>now)).toEqual({state:"unavailable"});
});
test("battery thresholds distinguish unknown, critical, low and normal without fabricating a percentage",()=>{
  for(const [capacity,band] of [[null,"unknown"],[0,"critical"],[10,"critical"],[11,"low"],[20,"low"],[21,"normal"],[100,"normal"]] as const)
    expect(batteryBand({...caps,capacity})).toBe(band);
  expect(batteryBand({...caps,batteryPresent:false,capacity:null,charge:"unknown"})).toBe("unknown");
});

test("battery overview bounds and serializes reads, prioritizes reservations, expires independently",async()=>{
  const inputs=Array.from({length:6},(_,i)=>({...input,event:`event${i}`,sysfs:`/devices/pad${i}/input/input${i}`,unique:`02:00:00:00:00:0${i+1}`}));
  let busy=false,now=100,reads:string[]=[];
  const result=await readBatteryOverview({listNativeInputs:async()=>inputs,readCapabilities:async d=>{
    expect(busy).toBe(false);busy=true;reads.push(d.event);await Promise.resolve();busy=false;now+=100;
    return {...caps,capacity:Number(d.event.slice(5))*10};
  }},{version:1,entries:[{address:inputs[5].unique,slot:1}]},()=>true,()=>now);
  expect(result?.rows.length).toBe(4);expect(result?.omitted).toBe(2);expect(reads[0]).toBe("event5");
  expect(result?.rows[0]).toMatchObject({player:1,reading:{state:"fresh",caps:{capacity:50},sampledAt:100}});
  expect(expireBatteryOverview(result!,100+CAPABILITY_MAX_AGE_MS).rows.map(r=>r.reading.state)).toEqual(["stale","fresh","fresh","fresh"]);
});

test("battery overview rejects ambiguous interfaces, late reuse and cancelled publication",async()=>{
  const other={...input,event:"event7",sysfs:"/devices/other/input/input7"};
  let active=true,reads=0,devices=[input,other];
  const io={listNativeInputs:async()=>devices,readCapabilities:async(d:NativeInput)=>{
    reads++;if(d.event===other.event)devices=[{...input,sysfs:"/devices/reused/input/input6"},other];return caps;
  }};
  const profiles={version:1 as const,entries:[]};
  const result=await readBatteryOverview(io,profiles,()=>active,()=>0);
  expect(result?.rows.map(r=>r.reading.state)).toEqual(["changed","fresh"]);expect(reads).toBe(2);
  devices=[input,{...other,event:input.event}];reads=0;
  expect(await readBatteryOverview(io,profiles,()=>active,()=>0)).toEqual({rows:[],omitted:2});expect(reads).toBe(0);
  devices=[input,other];
  expect(await readBatteryOverview({...io,readCapabilities:async()=>{active=false;return caps;}},profiles,()=>active,()=>0)).toBeUndefined();
});
