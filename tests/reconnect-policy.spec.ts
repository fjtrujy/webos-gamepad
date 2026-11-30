import {test,expect} from "@playwright/test";
import {reconnectController,defaultReconnectPolicy,type ReconnectIO} from "../app/src/lib/reconnect-policy";
import {MockLuna} from "../app/src/lib/mock-luna";
import {BluetoothGamepadManager} from "../app/src/lib/management";
import {firstValueFrom} from "rxjs";
const address="02:00:00:00:00:02";
const policy={...defaultReconnectPolicy,enabled:true};
function fixture(){
  const luna=new MockLuna("default",1);
  const manager=new BluetoothGamepadManager(luna);
  let calls=0;
  const delays:number[]=[];
  const io:ReconnectIO={
    adapters:()=>manager.listAdapters(),
    devices:()=>firstValueFrom(manager.watchDevices()),
    status:a=>firstValueFrom(manager.watchConnection(a)),
    connect:async a=>{calls++;await manager.connect(a);},
    delay:async ms=>{delays.push(ms);}
  };
  return {io,luna,manager,delays,calls:()=>calls};
}
test("reconnect is disabled by default and verifies fresh status after bounded retry",async()=>{
  const f=fixture();
  expect(await reconnectController(address,defaultReconnectPolicy,f.io,()=>true)).toBe("disabled");
  expect(f.calls()).toBe(0);
  let attempts=0;
  const result=await reconnectController(address,policy,{...f.io,connect:async a=>{
    if(++attempts===1)throw new Error("failed");
    await f.io.connect(a);
  }},()=>true);
  expect(result).toBe("connected");
  expect(attempts).toBe(2);
  expect(f.delays).toEqual([1000,2000]);
  expect(f.luna.activeSubscriptions).toBe(0);
});
test("successful command without connected status exhausts attempts, not false success",async()=>{
  const f=fixture();let calls=0;
  expect(await reconnectController(address,policy,{...f.io,connect:async()=>{calls++;}},()=>true)).toBe("exhausted");
  expect(calls).toBe(3);
  expect(f.delays).toEqual([1000,2000,3000]);
});
test("adapter changes, untrusted or blocked target and unknown status stop without connect",async()=>{
  const f=fixture();
  for(const change of [{trusted:false},{blocked:true},{paired:false},{pairing:true}]){
    const result=await reconnectController(address,policy,{...f.io,devices:async()=>
      (await f.io.devices()).map(d=>d.address===address?{...d,...change}:d)},()=>true);
    expect(result).toBe("ineligible");
  }
  let reads=0;
  expect(await reconnectController(address,policy,{...f.io,adapters:async()=>++reads===1?
    f.io.adapters():[{address:"02:00:00:00:FF:EE",powered:true}]},()=>true)).toBe("ineligible");
  expect(await reconnectController(address,policy,{...f.io,status:async()=>{throw new Error("unknown");}},()=>true)).toBe("status-unavailable");
  expect(f.calls()).toBe(0);
});
test("cancellation during delay or attempt prevents further reconnect work",async()=>{
  const f=fixture();let active=true;
  expect(await reconnectController(address,policy,{...f.io,delay:async()=>{active=false;}},()=>active)).toBe("cancelled");
  expect(f.calls()).toBe(0);
  active=true;let calls=0;
  expect(await reconnectController(address,policy,{...f.io,connect:async()=>{calls++;active=false;}},()=>active)).toBe("cancelled");
  expect(calls).toBe(1);
});
