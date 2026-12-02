import { test, expect } from "@playwright/test";
import { registerInventoryService, type InventoryMessage } from "../services/web-input/src/inventory-service";

function setup(run: Parameters<typeof registerInventoryService>[1],
  sample: Parameters<typeof registerInventoryService>[2] = (_args, done) => done(null, '{"returnValue":true,"buttons":[],"axes":[]}')) {
  const handlers: Record<string, (message: InventoryMessage) => void> = {};
  registerInventoryService({ register: (name, handler) => { handlers[name] = handler; } }, run, sample);
  function request(name: string, payload: Record<string, unknown> = {}, isSubscription = false, sender = "com.fjtrujy.webosgamepad") {
    return new Promise<Record<string, unknown>>(resolve => {
      handlers[name]({ payload, isSubscription, sender, respond: resolve });
    });
  }
  return { handlers, request };
}

test("service exposes only inventory and explicitly gated XInput recovery", async () => {
  const { handlers, request } = setup(done => done(null, '{"returnValue":true,"devices":[]}'));
  expect(Object.keys(handlers).sort()).toEqual(["broker/status", "capture/read", "capture/start", "capture/stop", "ds3/inspect", "ds3/recovery", "ds3/recoveryStatus", "feedback/pilotSimulation", "feedback/simulation", "health", "input/capabilities", "input/capture", "input/list", "input/motion", "input/observe", "input/snapshot", "input/touch", "xinput/initialize", "xinput/inspect"]);
  expect(await request("health")).toEqual({ returnValue: true, apiVersion: 16, readOnly: false, xinputInitialization: true });
  expect(Object.keys(handlers).every(name=>/^(?:[A-Za-z0-9_]+\/)*[A-Za-z0-9_]+$/.test(name))).toBe(true);
  expect(await request("input/list", { subscribe: false })).toEqual({ returnValue: true, devices: [] });
});

test("Bluetooth DS3 binding status is manager-only, passive and normalized",async()=>{
  const candidate={instance:"0005:054C:0268.0002",address:"02:11:22:33:44:55",driver:"unbound"};
  let output:unknown={returnValue:true,writeEnabled:false,candidates:[{...candidate,path:"/private",inode:42}]};
  const calls:string[][]=[];
  const {request}=setup(done=>done(null,'{"returnValue":true,"devices":[]}'),(args,done)=>{calls.push(args);done(null,JSON.stringify(output));});
  expect(await request("ds3/recoveryStatus",{},false,"other.app")).toMatchObject({errorCode:6});
  expect(await request("ds3/recoveryStatus",{address:candidate.address})).toMatchObject({errorCode:1});
  expect(await request("ds3/recoveryStatus",{},true)).toMatchObject({errorCode:1});
  expect(calls).toHaveLength(0);
  expect(await request("ds3/recoveryStatus",{subscribe:false})).toEqual({returnValue:true,writeEnabled:false,candidates:[candidate]});
  expect(calls).toEqual([["--ds3-bt-scan"]]);
  for(const rows of [[candidate,candidate], [{...candidate,instance:"0003:054C:0268.0002"}],
    [{...candidate,address:"00:00:00:00:00:00"}], [{...candidate,driver:"ready"}], Array(9).fill(candidate)]){
    output={returnValue:true,writeEnabled:false,candidates:rows};
    expect(await request("ds3/recoveryStatus")).toMatchObject({errorCode:4});
  }
  output={returnValue:true,writeEnabled:true,candidates:[candidate]};
  expect(await request("ds3/recoveryStatus")).toMatchObject({errorCode:4});
  output={returnValue:true,writeEnabled:false,candidates:[candidate,{...candidate,instance:"0005:054C:0268.0003"}]};
  expect(await request("ds3/recoveryStatus")).toEqual(output);
  const second={...candidate,instance:"0005:054C:0268.0003",address:"02:11:22:33:44:66",driver:"generic"};
  output={returnValue:true,writeEnabled:false,candidates:[candidate,second],recoveryAvailable:true,activationTarget:second.instance};
  expect(await request("ds3/recoveryStatus")).toEqual(output);
  for(const malformed of [
    {...output as object,activationTarget:candidate.instance},
    {...output as object,activationTarget:"0005:054C:0268.0004"},
    {...output as object,recoveryAvailable:false},
    {...output as object,candidates:[candidate,{...second,address:candidate.address}]}
  ]){
    const saved=output;output=malformed;expect(await request("ds3/recoveryStatus")).toMatchObject({errorCode:4});output=saved;
  }
});

test("rejects caller-supplied paths, arguments and subscriptions", async () => {
  let calls = 0;
  const { request } = setup(() => { calls++; });
  expect(await request("input/list", { path: "/dev/input/event0" })).toMatchObject({ returnValue: false, errorCode: 1 });
  expect(await request("input/list", {}, true)).toMatchObject({ returnValue: false, errorCode: 1 });
  expect(calls).toBe(0);
});

test("shares a bounded in-flight inventory and releases it after failure", async () => {
  let complete!: (error: Error | null, output: string) => void;
  let calls=0;
  const { request } = setup(done => { calls++;complete = done; });
  const first = request("input/list");
  const shared=Array.from({length:7},()=>request("input/list",{subscribe:false}));
  expect(calls).toBe(1);
  expect(await request("input/list")).toMatchObject({ errorCode: 2 });
  expect(await request("input/list",{},false,"other.app")).toMatchObject({errorCode:6});
  expect(await request("input/list",{},true)).toMatchObject({errorCode:1});
  expect(await request("broker/status")).toMatchObject({errorCode:2});
  complete(new Error("helper unavailable"), "");
  for(const response of await Promise.all([first,...shared]))expect(response).toMatchObject({ errorCode: 3 });
  const retry = request("input/list");
  expect(calls).toBe(2);
  complete(null, '{"returnValue":true,"devices":[]}');
  expect(await retry).toMatchObject({ returnValue: true });
});

test("shared inventory returns one fresh result to all authorized callers even after cancellation",async()=>{
  let complete!:(error:Error|null,output:string)=>void,calls=0;
  const {handlers,request}=setup(done=>{calls++;complete=done;});
  handlers["input/list"]({sender:"com.fjtrujy.webosgamepad",payload:{},respond:()=>{throw Error("cancelled");}});
  const a=request("input/list"),b=request("input/list");
  expect(calls).toBe(1);
  complete(null,'{"returnValue":true,"devices":[]}');
  expect(await a).toEqual({returnValue:true,devices:[]});
  expect(await b).toEqual({returnValue:true,devices:[]});
  complete(null,'{"returnValue":true,"devices":[{}]}');
  const next=request("input/list");expect(calls).toBe(2);
  complete(null,'{"returnValue":true,"devices":[]}');
  expect(await next).toEqual({returnValue:true,devices:[]});
});

test("rejects malformed, oversized and failed native results", async () => {
  for (const output of ["not-json", '{"returnValue":false}', '{"returnValue":true,"devices":{}}',
    JSON.stringify({ returnValue: true, devices: new Array(65).fill({}) })]) {
    const { request } = setup(done => done(null, output));
    expect(await request("input/list")).toMatchObject({ returnValue: false, errorCode: 4 });
  }
});

test("synchronous execution failures cannot lock the service", async () => {
  const { request } = setup(() => { throw new Error("spawn failure"); });
  expect(await request("input/list")).toMatchObject({ errorCode: 3 });
  expect(await request("input/list")).toMatchObject({ errorCode: 3 });
});

test("snapshot requires verified sender and exact bounded identity", async () => {
  const app = "com.fjtrujy.webosgamepad";
  const payload = { event: "event7", bus: 3, vendor: 0x054c, product: 0x0268, version: 1,
    name: "Controller; not a shell command", unique: "", physical: "", sysfs: "/devices/fixture/input/input7" };
  const calls: string[][] = [];
  const { request } = setup(done => done(null, '{"returnValue":true,"devices":[]}'), (args, done) => {
    calls.push(args);
    done(null, '{"returnValue":true,"buttons":[],"axes":[]}');
  });
  expect(await request("input/snapshot", payload, false, "")).toMatchObject({ errorCode: 6 });
  expect(await request("input/snapshot", payload, false, "other.app")).toMatchObject({ errorCode: 6 });
  for (const invalid of [{ ...payload, event: "../event0" }, { ...payload, bus: 1 },
    { ...payload, vendor: 65536 }, { ...payload, unique: "a\0b" }, { ...payload, name: "é".repeat(64) },
    { ...payload, sender: app }]) {
    expect(await request("input/snapshot", invalid, false, app)).toMatchObject({ errorCode: 1 });
  }
  expect(await request("input/snapshot", payload, true, app)).toMatchObject({ errorCode: 1 });
  expect(calls).toHaveLength(0);
  expect(await request("input/list", {}, false, "other.app")).toMatchObject({ errorCode: 6 });
  expect(await request("input/snapshot", payload, false, app)).toMatchObject({ returnValue: true });
  expect(calls).toEqual([["--snapshot", "event7", "3", "1356", "616", "1", payload.name, "", "", payload.sysfs]]);
});

test("snapshot reports native disconnect instead of a successful neutral state", async () => {
  const payload = { event: "event7", bus: 5, vendor: 0x054c, product: 0x0268, version: 1,
    name: "Controller", unique: "02:00:00:00:00:01", physical: "", sysfs: "/devices/fixture/input/input7" };
  const { request } = setup(() => {}, (_args, done) =>
    done(null, '{"returnValue":false,"errorCode":12,"errorText":"Controller changed or disconnected"}'));
  expect(await request("input/snapshot", payload, false, "com.fjtrujy.webosgamepad")).toEqual({
    returnValue: false, errorCode: 12, errorText: "Controller changed or disconnected"
  });
});

test("missing kernel input paths are distinct from a disconnected controller", async () => {
  const payload = {event:"event7",bus:3,vendor:0x054c,product:0x0268,version:273,
    name:"Controller",unique:"",physical:"usb-fixture",sysfs:"/devices/fixture/input/input7"};
  const failure={returnValue:false,errorCode:13,errorText:"Native input paths unavailable in service environment; check read-only broker status"};
  const {request}=setup(()=>{},(_args,done)=>done(null,JSON.stringify(failure)));
  expect(await request("input/snapshot",payload)).toEqual(failure);
  expect(await request("input/observe",payload)).toEqual(failure);
});

test("DS3 inspection accepts only the manager's selected USB DS3 and never enables writes", async () => {
  const payload = { event: "event7", bus: 3, vendor: 0x054c, product: 0x0268, version: 1,
    name: "USB controller", unique: "", physical: "", sysfs: "/devices/fixture/input/input7" };
  const result = { returnValue: true, controllerAddress: "02:00:00:00:00:07",
    previousHost: "00:00:00:00:00:00", writeEnabled: false };
  const calls: string[][] = [];
  const { request } = setup(() => {}, (args, done) => {
    calls.push(args);
    done(null, JSON.stringify(result));
  });
  expect(await request("ds3/inspect", payload, false, "other.app")).toMatchObject({ errorCode: 6 });
  expect(await request("ds3/inspect", { ...payload, bus: 5 })).toMatchObject({ errorCode: 1 });
  expect(await request("ds3/inspect", { ...payload, product: 1 })).toMatchObject({ errorCode: 1 });
  expect(await request("ds3/inspect", { ...payload, host: "02:00:00:00:00:01" })).toMatchObject({ errorCode: 1 });
  expect(await request("ds3/inspect", payload, true)).toMatchObject({ errorCode: 1 });
  expect(calls).toHaveLength(0);
  expect(await request("ds3/inspect", payload)).toEqual(result);
  expect(calls).toEqual([["--ds3-inspect", "event7", "3", "1356", "616", "1", payload.name, "", "", payload.sysfs]]);
  const malformed = setup(() => {}, (_args, done) => done(null, JSON.stringify({ ...result, writeEnabled: true })));
  expect(await malformed.request("ds3/inspect", payload)).toMatchObject({ errorCode: 4 });
});

test("capability metadata is bounded, read-only and restricted to a selected controller", async () => {
  const payload = { event: "event7", bus: 3, vendor: 0x054c, product: 0x0268, version: 1,
    name: "Controller", unique: "", physical: "", sysfs: "/devices/fixture/input/input7" };
  const result = { returnValue: true, batteryPresent: true, capacity: 67, charge: "charging", ledCount: 4, playerLedMask:2, rumble: "advertised", effectSlots: 16, writeEnabled: false };
  const calls: string[][] = [];
  const { request } = setup(() => {}, (args, done) => {
    calls.push(args);
    done(null, JSON.stringify(result));
  });
  expect(await request("input/capabilities", payload, false, "other.app")).toMatchObject({ errorCode: 6 });
  expect(await request("input/capabilities", { ...payload, path: "/sys/class/leds" })).toMatchObject({ errorCode: 1 });
  expect(await request("input/capabilities", payload, true)).toMatchObject({ errorCode: 1 });
  expect(calls).toHaveLength(0);
  expect(await request("input/capabilities", payload)).toEqual(result);
  expect(calls[0][0]).toBe("--capabilities");
  for (const invalid of [{ capacity: 101 }, { capacity: -1 }, { batteryPresent: false },
    { charge: ["charging"] }, { ledCount: 257 }, {ledCount:3}, {playerLedMask:16}, {playerLedMask:1.5}, {playerLedMask:null}, { rumble: "unknown" },
    { rumble: "yes" }, { effectSlots: -1 }, { effectSlots: 1.5 }, { writeEnabled: true }]) {
    const malformed = setup(() => {}, (_args, done) => done(null, JSON.stringify({ ...result, ...invalid })));
    expect(await malformed.request("input/capabilities", payload)).toMatchObject({ errorCode: 4 });
  }
});

test("event observation is fixed-window and rejects invalid counters", async () => {
  const payload = { event: "event7", bus: 5, vendor: 1356, product: 616, version: 1,
    name: "Controller", unique: "", physical: "", sysfs: "/devices/fixture/input/input7" };
  const result = {returnValue:true, frames:2, changedFrames:2, buttonTransitions:2, lost:0,
    state:{returnValue:true, buttons:[{code:304,pressed:false}],axes:[]}};
  const calls: string[][] = [];
  const {request} = setup(() => {}, (args, done) => { calls.push(args); done(null, JSON.stringify(result)); });
  expect(await request("input/observe", payload, false, "other.app")).toMatchObject({errorCode:6});
  expect(await request("input/observe", payload, true)).toMatchObject({errorCode:1});
  expect(await request("input/observe", {...payload,duration:10000})).toMatchObject({errorCode:1});
  expect(calls).toHaveLength(0);
  expect(await request("input/observe", payload)).toEqual(result);
  expect(calls[0][0]).toBe("--observe");
  for (const invalid of [{frames:1025},{changedFrames:3},{buttonTransitions:73},{lost:-1},{state:null}]) {
    const malformed = setup(() => {}, (_args,done) => done(null,JSON.stringify({...result,...invalid})));
    expect(await malformed.request("input/observe",payload)).toMatchObject({errorCode:4});
  }
});

const xinputSelection={event:"event6",bus:3,vendor:1118,product:654,version:272,
  name:"Controller",unique:"",physical:"usb-fixture",sysfs:"/devices/fixture/input/input9"};
const xinputInstance="00000000-0000-0000-0000-000000000001:3:7:1:99";
const xinputConsent={...xinputSelection,instance:xinputInstance,confirmed:true,baselineActuated:true};
const quietObservation={returnValue:true,frames:0,changedFrames:0,buttonTransitions:0,lost:0,
  state:{returnValue:true,buttons:[{code:304,pressed:false}],axes:[]}};
function xinputService(){
  const calls:string[][]=[];
  let attempted=false,observe=quietObservation,activateError=false,inspectResult:unknown;
  const service=setup(()=>{},(args,done)=>{
    calls.push(args);
    switch(args[0]){
      case "--xinput-inspect":done(null,JSON.stringify(inspectResult||{returnValue:true,instance:xinputInstance,attempted}));break;
      case "--observe":done(null,JSON.stringify(observe));break;
      case "--xinput-activate":
        attempted=true;
        if(activateError)done(Error("timeout"),"");
        else done(null,JSON.stringify({returnValue:true,status:"transferred",unexpected:"discard"}));
        break;
      default:done(Error("unexpected"),"");
    }
  });
  return {...service,calls,setObservation:(o:typeof quietObservation)=>{observe=o;},
    failActivation:()=>{activateError=true;},setInspection:(o:unknown)=>{inspectResult=o;}};
}
test("XInput service requires authorized sender, strict identity, explicit consent and fresh quiet observation",async()=>{
  const f=xinputService();
  expect(await f.request("xinput/inspect",xinputSelection,false,"other.app")).toMatchObject({errorCode:6});
  expect(await f.request("xinput/initialize",xinputConsent,false,"other.app")).toMatchObject({errorCode:6});
  for(const payload of [{...xinputConsent,confirmed:false},{...xinputConsent,baselineActuated:false},
    {...xinputConsent,request:1},{...xinputConsent,version:1},{...xinputConsent,instance:"../bad"},
    JSON.parse(JSON.stringify(xinputConsent).replace(/}$/,',"__proto__":{}}'))])
    expect(await f.request("xinput/initialize",payload)).toMatchObject({errorCode:1});
  expect(await f.request("xinput/initialize",xinputConsent,true)).toMatchObject({errorCode:1});
  expect(await f.request("xinput/inspect",{...xinputSelection,bus:5})).toMatchObject({errorCode:1});
  expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:7});
  expect(f.calls).toHaveLength(0);
  expect(await f.request("xinput/inspect",xinputSelection)).toEqual({returnValue:true,instance:xinputInstance,attempted:false});
  expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:7});
  await f.request("xinput/inspect",xinputSelection);
  await f.request("input/observe",xinputSelection);
  expect(await f.request("xinput/initialize",xinputConsent)).toEqual({returnValue:true,status:"transferred"});
  const commands=f.calls.filter(c=>c[0]==="--xinput-activate");
  expect(commands).toEqual([["--xinput-activate","event6","3","1118","654","272","Controller","","usb-fixture",xinputSelection.sysfs,xinputInstance]]);
  expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:7});
  expect(await f.request("xinput/inspect",xinputSelection)).toMatchObject({attempted:true});
  await f.request("input/observe",xinputSelection);
  expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:7});
  expect(f.calls.filter(c=>c[0]==="--xinput-activate")).toHaveLength(1);
});
test("XInput consent expires and is invalidated by changed input, loss, mismatched selection or native failure",async()=>{
  for(const observation of [{...quietObservation,frames:1,changedFrames:1},{...quietObservation,lost:1},
    {...quietObservation,state:{...quietObservation.state,buttons:[]}}]){
    const f=xinputService();await f.request("xinput/inspect",xinputSelection);
    f.setObservation(observation);await f.request("input/observe",xinputSelection);
    f.setObservation(quietObservation);await f.request("input/observe",xinputSelection);
    expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:7});
    expect(f.calls.filter(c=>c[0]==="--xinput-activate")).toHaveLength(0);
  }
  const f=xinputService();
  await f.request("xinput/inspect",xinputSelection);await f.request("input/observe",xinputSelection);
  expect(await f.request("xinput/initialize",{...xinputConsent,sysfs:"/devices/other/input/input9"})).toMatchObject({errorCode:7});
  const realNow=Date.now;
  try{
    let now=1000;Date.now=()=>now;
    await f.request("xinput/inspect",xinputSelection);await f.request("input/observe",xinputSelection);
    now+=5001;
    expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:7});
    await f.request("xinput/inspect",xinputSelection);now+=60001;await f.request("input/observe",xinputSelection);
    expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:7});
  }finally{Date.now=realNow;}
  await f.request("xinput/inspect",xinputSelection);await f.request("input/observe",xinputSelection);
  f.failActivation();
  expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:3});
  expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:7});
  expect(f.calls.filter(c=>c[0]==="--xinput-activate")).toHaveLength(1);
});
test("XInput malformed or unavailable native inspection cannot authorize an activation",async()=>{
  for(const response of [{returnValue:true,instance:"bad",attempted:false},{returnValue:true,instance:xinputInstance,attempted:0},
    {returnValue:false,errorCode:13,errorText:"Input device permission denied"}]){
    const f=xinputService();f.setInspection(response);
    expect(await f.request("xinput/inspect",xinputSelection)).toMatchObject({returnValue:false});
    await f.request("input/observe",xinputSelection);
    expect(await f.request("xinput/initialize",xinputConsent)).toMatchObject({errorCode:7});
  }
});

test("broker status is caller-gated, bounded and redacts unexpected fields",async()=>{
  let output:Record<string,unknown>={returnValue:true,mode:"passive",protocolVersion:2,remainingMs:1000,privatePath:"/private"};
  let calls=0;
  const {request}=setup(()=>{},(args,done)=>{calls++;expect(args).toEqual(["--status"]);done(null,JSON.stringify(output));});
  expect(await request("broker/status",{},false,"other.app")).toMatchObject({errorCode:6});
  expect(await request("broker/status",{path:"/private"})).toMatchObject({errorCode:1});
  expect(await request("broker/status",{},true)).toMatchObject({errorCode:1});
  expect(calls).toBe(0);
  expect(await request("broker/status")).toEqual({returnValue:true,mode:"passive",protocolVersion:2,remainingMs:1000});
  output={returnValue:true,mode:"absent",privatePath:"/private"};
  expect(await request("broker/status")).toEqual({returnValue:true,mode:"absent"});
  for(const fields of [{mode:"unknown"},{protocolVersion:1},{remainingMs:0},{remainingMs:180001},{remainingMs:1.5}]){
    output={returnValue:true,mode:"recovery",protocolVersion:2,remainingMs:1000,...fields};
    expect(await request("broker/status")).toMatchObject({errorCode:4});
  }
});

test("simultaneous capture validates exact unique slots and returns no stale state",async()=>{
  const input={event:"event6",bus:3,vendor:1118,product:654,version:272,name:"Controller",unique:"",physical:"usb",sysfs:"/devices/test/input/input6"};
  const other={...input,event:"event7",sysfs:"/devices/other/input/input7"};
  const players=[{slot:1,input},{slot:4,input:other}];
  const ready={slot:1,status:"ready",frames:4,changedFrames:2,buttonTransitions:2,lost:0,saturated:false,state:{returnValue:true,buttons:[{code:304,pressed:false}],axes:[]}};
  const lost={...ready,slot:4,status:"lost",lost:1,state:null};
  let response:unknown={returnValue:true,players:[ready,lost]};
  const calls:string[][]=[];
  const {request}=setup(()=>{},(args,done)=>{calls.push(args);done(null,JSON.stringify(response));});
  for(const payload of [{players:[]},{players:[players[0],players[0]]},{players:[players[0],{slot:2,input}]},{players:[{slot:5,input}]},{players:[{slot:1,input:{...input,event:"../event0"}}]},{players,duration:10000}])
    expect(await request("input/capture",payload)).toMatchObject({errorCode:1});
  expect(await request("input/capture",{players},false,"other.app")).toMatchObject({errorCode:6});
  expect(await request("input/capture",{players},true)).toMatchObject({errorCode:1});
  expect(calls).toHaveLength(0);
  expect(await request("input/capture",{players})).toEqual(response);
  expect(calls[0]).toEqual(["--capture-window","1","event6","3","1118","654","272","Controller","","usb",input.sysfs,"4","event7","3","1118","654","272","Controller","","usb",other.sysfs]);
  for(const rows of [[ready],[ready,ready],[ready,{...lost,state:ready.state}],[ready,{...lost,slot:2}],[{...ready,changedFrames:5},lost],[{...ready,state:{...ready.state,buttons:[{code:1,pressed:true}]}},lost]]){
    response={returnValue:true,players:rows};expect(await request("input/capture",{players})).toMatchObject({errorCode:4});
  }
});

test("persistent capture binds reads and stop to the issued session and original slots",async()=>{
  const input={event:"event6",bus:3,vendor:1118,product:654,version:272,name:"Controller",unique:"",physical:"usb",sysfs:"/devices/test/input/input6"};
  const players=[{slot:3,input}];
  const session="0123456789abcdef0123456789abcdef";
  const row={slot:3,status:"ready",frames:20,changedFrames:2,buttonTransitions:2,lost:0,saturated:false,state:{returnValue:true,buttons:[{code:304,pressed:false}],axes:[]}};
  const calls:string[][]=[];
  const {request}=setup(()=>{},(args,done)=>{calls.push(args);done(null,JSON.stringify(args[0]==="--capture-start"?{returnValue:true,session}:args[0]==="--capture-read"?{returnValue:true,players:[row]}:{returnValue:true}));});
  expect(await request("capture/read",{session})).toMatchObject({errorCode:1});
  expect(await request("capture/start",{players},false,"other.app")).toMatchObject({errorCode:6});
  expect(await request("capture/start",{players})).toEqual({returnValue:true,session});
  expect(await request("capture/read",{session:"ffffffffffffffffffffffffffffffff"})).toMatchObject({errorCode:1});
  expect(await request("capture/read",{session})).toEqual({returnValue:true,players:[row]});
  expect(await request("capture/stop",{session})).toEqual({returnValue:true});
  expect(await request("capture/read",{session})).toMatchObject({errorCode:1});
  expect(calls.map(c=>c[0])).toEqual(["--capture-start","--capture-read","--capture-stop"]);
});

test("feedback simulation requires exact caller, token, consent and synthetic response",async()=>{
  const token="0123456789abcdef0123456789abcdef";
  const players=Array.from({length:4},(_,i)=>({slot:i+1,connected:true,ledSupported:i<2,rumbleSupported:i<3,ledMask:0,rumbleActive:false,strong:0,weak:0}));
  let reply:Record<string,unknown>={returnValue:true,simulation:true,session:token};
  const calls:string[][]=[];
  const {request}=setup(()=>{},(args,done)=>{calls.push(args);done(null,JSON.stringify(reply));});
  const run=(p:Record<string,unknown>)=>request("feedback/simulation",p);
  expect(await request("feedback/simulation",{action:"start"},false,"other.app")).toMatchObject({errorCode:6});
  expect(await request("feedback/simulation",{action:"start"},true)).toMatchObject({errorCode:1});
  expect(await run({action:"start",event:"event6"})).toMatchObject({errorCode:1});
  expect(await run({action:"read",session:token})).toMatchObject({errorCode:1});
  expect(calls).toHaveLength(0);
  expect(await run({action:"start"})).toEqual(reply);
  reply={returnValue:true,simulation:true,players};
  const pulse={action:"pulse",session:token,slot:1,strong:50,weak:25,duration:500,confirmed:true};
  for(const p of [{...pulse,confirmed:false},{...pulse,slot:5},{...pulse,duration:99},{...pulse,strong:101},{...pulse,session:"wrong"},{...pulse,path:"/dev/input/event6"}])
    expect(await run(p)).toMatchObject({errorCode:1});
  expect(await run(pulse)).toEqual(reply);
  expect(calls[1]).toEqual(["--feedback-pulse",token,"1","50","25","500","confirmed"]);
  reply={...reply,simulation:false};
  expect(await run({action:"read",session:token})).toMatchObject({errorCode:4});
  reply={returnValue:true,simulation:true,players:[{...players[0],slot:2},...players.slice(1)]};
  expect(await run({action:"read",session:token})).toMatchObject({errorCode:4});
  reply={returnValue:true,simulation:true};
  expect(await run({action:"stop",session:token})).toEqual(reply);
  expect(await run({action:"read",session:token})).toMatchObject({errorCode:1});
});

test("legacy DS4 lightbar metadata is model-scoped, bounded and read-only",async()=>{
  const input={event:"event7",bus:5,vendor:0x054c,product:0x05c4,version:1,name:"Controller",unique:"",physical:"",sysfs:"/devices/fixture/input/input7"};
  const lightbar={red:32,green:64,blue:128,enabled:true};
  const base={returnValue:true,batteryPresent:true,capacity:80,charge:"discharging",ledCount:4,rumble:"advertised",effectSlots:16,writeEnabled:false};
  let reply:Record<string,unknown>={...base,lightbar,privatePath:"/sys/private"};
  const {request}=setup(()=>{},(_args,done)=>done(null,JSON.stringify(reply)));
  expect(await request("input/capabilities",input)).toEqual({...base,lightbar});
  expect(await request("input/capabilities",{...input,product:0x09cc})).toEqual({...base,lightbar});
  expect(await request("input/capabilities",{...input,product:0x0ce6})).toMatchObject({errorCode:4});
  expect(await request("input/capabilities",{...input,vendor:0x045e})).toMatchObject({errorCode:4});
  for(const light of [null,{...lightbar,red:256},{...lightbar,blue:-1},{...lightbar,green:1.5},{...lightbar,enabled:1},{...lightbar,path:"/sys/private"}]){
    reply={...base,lightbar:light};
    expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
  }
  reply={...base,lightbar,ledCount:3};
  expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
  reply={...base,lightbar,playerLedMask:2};
  expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
  reply={...base,playerLedMask:2};
  expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
});

test("one-shot synthetic pilot binds tokens, phases and explicit consent",async()=>{
  const challenge="0123456789abcdef0123456789abcdef",session="abcdef0123456789abcdef0123456789";
  const base={returnValue:true,simulation:true,physicalVerified:false,attempted:false,adapterAttempted:false,result:0,cleanup:null,quarantined:false,motorActive:false,ledMask:1};
  let reply:Record<string,unknown>={...base,phase:"prepared",challenge};
  const calls:string[][]=[];
  const {request}=setup(()=>{},(args,done)=>{calls.push(args);done(null,JSON.stringify(reply));});
  const run=(p:Record<string,unknown>)=>request("feedback/pilotSimulation",p);
  expect(await request("feedback/pilotSimulation",{action:"prepare",feature:"rumble",player:0},false,"other.app")).toMatchObject({errorCode:6});
  expect(await run({action:"prepare",feature:"rumble",player:0,path:"/dev/input/event6"})).toMatchObject({errorCode:1});
  expect(await run({action:"prepare",feature:"led",player:0})).toMatchObject({errorCode:1});
  expect(await run({action:"fire",token:session,confirmed:true})).toMatchObject({errorCode:1});
  expect(calls).toHaveLength(0);
  expect(await run({action:"prepare",feature:"rumble",player:0})).toEqual(reply);
  expect(await run({action:"arm",token:challenge,confirmed:false})).toMatchObject({errorCode:1});
  expect(await run({action:"fire",token:challenge,confirmed:true})).toMatchObject({errorCode:1});
  reply={...base,phase:"armed",session};
  expect(await run({action:"arm",token:challenge,confirmed:true})).toEqual(reply);
  expect(await run({action:"arm",token:challenge,confirmed:true})).toMatchObject({errorCode:1});
  reply={...base,phase:"observing",attempted:true,adapterAttempted:true,motorActive:true};
  expect(await run({action:"fire",token:session,confirmed:true,duration:2000})).toMatchObject({errorCode:1});
  expect(await run({action:"fire",token:session,confirmed:true})).toEqual(reply);
  expect(await run({action:"fire",token:session,confirmed:true})).toMatchObject({errorCode:1});
  reply={...reply,physicalVerified:true};
  expect(await run({action:"status",token:session})).toMatchObject({errorCode:4});
  reply={...base,phase:"closed",attempted:true,adapterAttempted:true,cleanup:0};
  expect(await run({action:"cancel",token:session})).toEqual(reply);
  expect(calls.map(c=>c[0])).toEqual(["--feedback-pilot-prepare","--feedback-pilot-arm","--feedback-pilot-fire","--feedback-pilot-status","--feedback-pilot-cancel"]);
});

test("persistent capture negotiates compact snapshots and rejects malformed tuples",async()=>{
  const input={event:"event6",bus:3,vendor:1118,product:654,version:272,name:"Controller",unique:"",physical:"usb",sysfs:"/devices/test/input/input6"};
  const session="0123456789abcdef0123456789abcdef";
  const row={slot:1,status:"ready",frames:20,changedFrames:2,buttonTransitions:2,lost:0,saturated:false,state:{buttons:[[304,1]],axes:[[0,-2147483648,-2147483648,2147483647,0]]}};
  let response:unknown={returnValue:true,encoding:"compact-v1",players:[row]};
  const calls:string[][]=[];
  const {request}=setup(()=>{},(args,done)=>{calls.push(args);done(null,JSON.stringify(args[0]==="--capture-start"?{returnValue:true,session,encoding:"compact-v1"}:args[0]==="--capture-read-compact"?response:{returnValue:true}));});
  expect(await request("capture/start",{players:[{slot:1,input}]})).toEqual({returnValue:true,session});
  expect(await request("capture/read",{session})).toEqual({returnValue:true,players:[{...row,state:{returnValue:true,buttons:[{code:304,pressed:true}],axes:[{code:0,value:-2147483648,minimum:-2147483648,maximum:2147483647,flat:0}]}}]});
  for(const state of [{buttons:[[304,true]],axes:[]},{buttons:[[304,2]],axes:[]},{buttons:[[304,1,0]],axes:[]},{buttons:[[304,1],[304,0]],axes:[]},{buttons:[[1,1]],axes:[]},{buttons:[],axes:[[0,0,1,1,0]]},{buttons:[],axes:[[0,0,-1,1,-1]]},{buttons:[],axes:[[64,0,-1,1,0]]},{buttons:[],axes:[[0,0,-1,1]]},{buttons:[],axes:[[0,2147483648,-1,1,0]]}]){
    response={returnValue:true,encoding:"compact-v1",players:[{...row,state}]};
    expect(await request("capture/read",{session})).toMatchObject({errorCode:4});
    expect(await request("capture/read",{session})).toMatchObject({errorCode:12});
    expect(await request("capture/stop",{session})).toEqual({returnValue:true});
    expect(await request("capture/start",{players:[{slot:1,input}]})).toEqual({returnValue:true,session});
  }
  response={returnValue:true,players:[row]};expect(await request("capture/read",{session})).toMatchObject({errorCode:4});
  await request("capture/stop",{session});await request("capture/start",{players:[{slot:1,input}]});
  response={returnValue:true,encoding:"compact-v1",players:[{...row,status:"lost",state:null,lost:1}]};
  expect(await request("capture/read",{session})).toEqual({returnValue:true,players:[{...row,status:"lost",state:null,lost:1}]});
  expect(await request("capture/stop",{session})).toEqual({returnValue:true});
  expect(calls.filter(a=>a[0].indexOf("--capture-read")===0).every(a=>a[0]==="--capture-read-compact"&&a[1]===session)).toBe(true);
});

test("DualSense LED metadata separates RGB intensity, brightness and five white LEDs",async()=>{
  const input={event:"event7",bus:5,vendor:0x054c,product:0x0ce6,version:1,name:"Controller",unique:"",physical:"",sysfs:"/devices/fixture/input/input7"};
  const lightbar={red:16,green:32,blue:128,brightness:192};
  const dualsenseLeds={lightbar,playerMask:4};
  const base={returnValue:true,batteryPresent:true,capacity:80,charge:"discharging",ledCount:6,rumble:"advertised",effectSlots:16,writeEnabled:false};
  let reply:Record<string,unknown>={...base,dualsenseLeds,privatePath:"/sys/private"};
  const {request}=setup(()=>{},(_args,done)=>done(null,JSON.stringify(reply)));
  expect(await request("input/capabilities",input)).toEqual({...base,dualsenseLeds});
  expect(await request("input/capabilities",{...input,product:0x0df2})).toEqual({...base,dualsenseLeds});
  expect(await request("input/capabilities",{...input,product:0x05c4})).toMatchObject({errorCode:4});
  expect(await request("input/capabilities",{...input,vendor:0x045e})).toMatchObject({errorCode:4});
  for(const leds of [null,{},[],{playerMask:32},{playerMask:-1},{playerMask:1.5},{playerMask:4,path:"/sys/private"},{lightbar:{...lightbar,brightness:256}},{lightbar:{...lightbar,enabled:true}},{lightbar:{red:1,green:2,blue:3}}]){
    reply={...base,dualsenseLeds:leds};
    expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
  }
  reply={...base,dualsenseLeds,ledCount:5};expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
  reply={...base,dualsenseLeds,playerLedMask:2};expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
  for(const leds of [{lightbar},{playerMask:0}]){
    reply={...base,dualsenseLeds:leds,ledCount:"lightbar" in leds?1:5};
    expect(await request("input/capabilities",input)).toEqual(reply);
  }
});


test("PlayStation firmware and hardware metadata is canonical, optional and model scoped",async()=>{
  const input={event:"event7",bus:5,vendor:0x054c,product:0x0ce6,version:1,name:"Controller",unique:"",physical:"",sysfs:"/devices/fixture/input/input7"};
  const base={returnValue:true,batteryPresent:false,capacity:null,charge:"unknown",ledCount:0,rumble:"unknown",effectSlots:null,writeEnabled:false};
  const versions={firmware:"0x00010203",hardware:"0xffffffff"};
  let reply:Record<string,unknown>={...base,playstationVersions:versions};
  const {request}=setup(()=>{},(_args,done)=>done(null,JSON.stringify(reply)));
  for(const product of [0x05c4,0x09cc,0x0ce6,0x0df2])expect(await request("input/capabilities",{...input,product})).toEqual(reply);
  expect(await request("input/capabilities",{...input,product:0x0268})).toMatchObject({errorCode:4});
  expect(await request("input/capabilities",{...input,vendor:0x045e})).toMatchObject({errorCode:4});
  for(const bad of [{},{firmware:"0x1234"},{hardware:"0xFFFFFFFF"},{firmware:1},{...versions,path:"/sys/private"},null,[]]){
    reply={...base,playstationVersions:bad};expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
  }
  reply={...base,playstationVersions:{hardware:"0x00000000"}};
  expect(await request("input/capabilities",input)).toEqual(reply);
});

test("auxiliary metadata is positive-only, bounded and scoped to supported PlayStation models",async()=>{
  const input={event:"event7",bus:5,vendor:0x054c,product:0x0ce6,version:1,name:"Controller",unique:"",physical:"",sysfs:"/devices/fixture/input/input7"};
  const base={returnValue:true,batteryPresent:false,capacity:null,charge:"unknown",ledCount:0,rumble:"unknown",effectSlots:null,writeEnabled:false};
  const auxiliary={accelerometer:true,gyroscope:true,touchpad:"separate"};
  let reply:Record<string,unknown>={...base,auxiliary};
  const {request}=setup(()=>{},(_args,done)=>done(null,JSON.stringify(reply)));
  for(const product of [0x05c4,0x09cc,0x0ce6,0x0df2])expect(await request("input/capabilities",{...input,product})).toEqual(reply);
  expect(await request("input/capabilities",{...input,product:0x0268})).toMatchObject({errorCode:4});
  expect(await request("input/capabilities",{...input,vendor:0x045e})).toMatchObject({errorCode:4});
  for(const bad of [{},{accelerometer:false},{gyroscope:1},{touchpad:"unknown"},{...auxiliary,path:"/dev/input/event1"},{touchpad:"integrated",gyroscope:true},null,[]]){
    reply={...base,auxiliary:bad};expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
  }
  reply={...base,auxiliary:{touchpad:"integrated"}};
  expect(await request("input/capabilities",input)).toMatchObject({errorCode:4});
  expect(await request("input/capabilities",{...input,product:0x05c4})).toEqual(reply);
});

test("inventory and snapshot normalize records and never forward unsolicited fields",async()=>{
  const input={event:"event7",bus:5,vendor:1356,product:616,version:1,name:"Controller",unique:"",physical:"",sysfs:"/devices/fixture/input/input7",joystick:"js0"};
  let reply:unknown={returnValue:true,devices:[{...input,privatePath:"/private"}],privatePath:"/private"};
  const {request}=setup(done=>done(null,JSON.stringify(reply)),(_args,done)=>done(null,JSON.stringify(reply)));
  expect(await request("input/list")).toEqual({returnValue:true,devices:[input]});
  for(const invalid of [{...input,bus:1},{...input,event:"../event0"},{...input,joystick:"mouse0"},{...input,name:"é".repeat(64)},null,{}]){
    reply={returnValue:true,devices:[invalid]};expect(await request("input/list")).toMatchObject({errorCode:4});
  }
  const {joystick,...selection}=input;
  const state={returnValue:true,buttons:[{code:304,pressed:true}],axes:[{code:0,value:123,minimum:-32768,maximum:32767,flat:16}]};
  reply={...state,privatePath:"/private",buttons:[{...state.buttons[0],raw:1}]};
  expect(await request("input/snapshot",selection)).toEqual(state);
  for(const invalid of [{buttons:[{code:304,pressed:1}]},{buttons:[state.buttons[0],state.buttons[0]]},{buttons:[{code:1,pressed:false}]},{axes:[{...state.axes[0],value:2147483648}]},{axes:[{...state.axes[0],flat:-1}]},{axes:[{...state.axes[0],minimum:32767}]}]){
    reply={...state,...invalid};expect(await request("input/snapshot",selection)).toMatchObject({errorCode:4});
    reply={returnValue:true,frames:1,changedFrames:0,buttonTransitions:0,lost:0,state:reply};
    expect(await request("input/observe",selection)).toMatchObject({errorCode:4});
  }
  reply={returnValue:true,frames:1,changedFrames:1,buttonTransitions:1,lost:0,state:{...state,path:"/private"},privatePath:"/private"};
  expect(await request("input/observe",selection)).toEqual({returnValue:true,frames:1,changedFrames:1,buttonTransitions:1,lost:0,state});
});

test("capture history rejects regressions, invalid state changes and terminal resurrection",async()=>{
  const input={event:"event6",bus:3,vendor:1118,product:654,version:272,name:"Controller",unique:"",physical:"usb",sysfs:"/devices/test/input/input6"};
  const session="0123456789abcdef0123456789abcdef",players=[{slot:1,input}];
  const state={returnValue:true,buttons:[{code:304,pressed:false}],axes:[{code:0,value:0,minimum:-1,maximum:1,flat:0}]};
  const row={slot:1,status:"ready",frames:20,changedFrames:2,buttonTransitions:2,lost:0,saturated:false,state};
  let reply:unknown={returnValue:true,players:[row]},reads=0;
  let failure:Error|null=null;
  const {request}=setup(()=>{},(args,done)=>{
    if(args[0]==="--capture-start")done(null,JSON.stringify({returnValue:true,session}));
    else if(args[0]==="--capture-read"){reads++;done(failure,JSON.stringify(reply));}
    else done(null,JSON.stringify({returnValue:true}));
  });
  const start=async()=>{expect(await request("capture/start",{players})).toEqual({returnValue:true,session});reply={returnValue:true,players:[row]};expect(await request("capture/read",{session})).toMatchObject({returnValue:true});};
  for(const changed of [{frames:19},{changedFrames:4,frames:21},{buttonTransitions:3},{status:"lost",state:null},{state:{...state,buttons:[{code:304,pressed:true}]}},{state:{...state,axes:[{...state.axes[0],maximum:2}]}},{saturated:true},{frames:21,changedFrames:3,buttonTransitions:4},{frames:21,changedFrames:3,buttonTransitions:3}]){
    await start();reply={returnValue:true,players:[{...row,...changed}]};
    expect(await request("capture/read",{session})).toMatchObject({errorCode:4});
    const before=reads;expect(await request("capture/read",{session})).toMatchObject({errorCode:12});expect(reads).toBe(before);
    expect(await request("capture/stop",{session})).toMatchObject({returnValue:true});
  }
  await start();
  reply={returnValue:true,players:[{...row,status:"lost",state:null,lost:1}]};
  expect(await request("capture/read",{session})).toMatchObject({returnValue:true});
  reply={returnValue:true,players:[{...row,lost:1,state:{...state,buttons:[{code:304,pressed:true}]}}]};
  expect(await request("capture/read",{session})).toMatchObject({returnValue:true});
  reply={returnValue:true,players:[{...row,lost:1,status:"disconnected",state:null}]};
  expect(await request("capture/read",{session})).toMatchObject({returnValue:true});
  reply={returnValue:true,players:[{...row,lost:1}]};
  expect(await request("capture/read",{session})).toMatchObject({errorCode:4});
  await request("capture/stop",{session});
  await start();failure=Error("transport failed");
  expect(await request("capture/read",{session})).toMatchObject({errorCode:3});
  expect(await request("capture/read",{session})).toMatchObject({errorCode:12});
  failure=null;await request("capture/stop",{session});
  await start();reply={returnValue:false,errorCode:12,errorText:"Controller changed or disconnected"};
  expect(await request("capture/read",{session})).toMatchObject({errorCode:12});
  expect(await request("capture/stop",{session})).toMatchObject({errorCode:1});
});

test("capture edge extension is optional but strictly validated across reads",async()=>{
  const input={event:"event6",bus:3,vendor:1118,product:654,version:272,name:"Controller",unique:"",physical:"usb",sysfs:"/devices/test/input/input6"};
  const session="0123456789abcdef0123456789abcdef";
  const row={slot:1,status:"ready",frames:4,changedFrames:2,buttonTransitions:2,lost:0,saturated:false,state:{buttons:[[304,0],[305,0]],axes:[]},buttonEdges:[[304,1,1],[305,0,0]]};
  let reply:unknown;
  const {request}=setup(()=>{},(args,done)=>done(null,JSON.stringify(args[0]==="--capture-start"?{returnValue:true,session,encoding:"compact-v1"}:args[0]==="--capture-read-compact"?reply:{returnValue:true})));
  const start=()=>request("capture/start",{players:[{slot:1,input}]});
  const read=(r:unknown)=>{reply={returnValue:true,encoding:"compact-v1",players:[r]};return request("capture/read",{session});};
  for(const buttonEdges of [null,[[304,1,1]],[[304,1,1],[304,0,0]],[[305,0,0],[304,1,1]],[[304,1,1,0],[305,0,0]],[[304,-1,3],[305,0,0]],[[304,2,0],[305,0,0]],[[304,1,2],[305,0,0]]]){
    await start();expect(await read({...row,buttonEdges})).toMatchObject({errorCode:4});
    await request("capture/stop",{session});
  }
  await start();expect(await read(row)).toMatchObject({returnValue:true,players:[{buttonEdges:row.buttonEdges}]});
  expect(await read({...row,frames:6,changedFrames:4,buttonTransitions:4,buttonEdges:[[304,1,1],[305,1,1]]})).toMatchObject({returnValue:true});
  expect(await read({...row,frames:8,changedFrames:6,buttonTransitions:6,buttonEdges:[[304,2,2],[305,0,2]],lost:1})).toMatchObject({errorCode:4});
  await request("capture/stop",{session});
  await start();expect(await read(row)).toMatchObject({returnValue:true});
  const {buttonEdges,...legacy}=row;
  expect(await read(legacy)).toMatchObject({errorCode:4});
  await request("capture/stop",{session});
  await start();expect(await read(legacy)).toMatchObject({returnValue:true});
  expect(await read(row)).toMatchObject({errorCode:4});
  await request("capture/stop",{session});
});

test("auxiliary observation is explicit, selected, bounded and redacted",async()=>{
  const selected={event:"event9",bus:5,vendor:1356,product:3302,version:1,name:"Fixture",unique:"",physical:"",sysfs:"/devices/test/input/input9"};
  const axes=[0,1,2].map(code=>({code,value:code===0?-2147483648:code,minimum:-100,maximum:100,resolution:10,extra:"private"}));
  let response:any={returnValue:true,kind:"motion",frames:2,changedFrames:1,lost:0,resyncs:0,state:{axes},path:"private"};
  const calls:string[][]=[];
  const {request}=setup(()=>{},(args,done)=>{calls.push(args);done(null,JSON.stringify(response));});
  expect(await request("input/motion",selected,false,"other.app")).toMatchObject({errorCode:6});
  expect(await request("input/touch",selected,true)).toMatchObject({errorCode:1});
  expect(await request("input/motion",{...selected,product:616})).toMatchObject({errorCode:1});
  expect(await request("input/touch",{...selected,child:"event10"})).toMatchObject({errorCode:1});
  expect(await request("input/motion",{...selected,duration:10000})).toMatchObject({errorCode:1});
  expect(calls).toHaveLength(0);
  expect(await request("input/motion",selected)).toEqual({returnValue:true,kind:"motion",frames:2,changedFrames:1,lost:0,resyncs:0,state:{axes:axes.map(({extra,...a})=>a)}});
  expect(calls[0]).toEqual(["--observe-motion","event9","5","1356","3302","1","Fixture","","","/devices/test/input/input9"]);
  for(const invalid of [{changedFrames:3},{frames:1025},{lost:1},{resyncs:1},{kind:"touch"},{state:{axes:[axes[0],axes[0],axes[2]]}},{state:{axes:[axes[0],axes[1],{...axes[2],code:3}]}}]){
    const before=response;response={...response,...invalid};
    expect(await request("input/motion",selected)).toMatchObject({errorCode:4});response=before;
  }
  response={returnValue:true,kind:"touch",frames:4,changedFrames:2,lost:1,resyncs:1,state:{xmin:0,xmax:1919,ymin:0,ymax:1079,clicked:true,contacts:[{slot:0,active:false,x:999,y:999,id:77},{slot:1,active:true,x:100,y:200,trackingId:123}]}};
  expect(await request("input/touch",selected)).toEqual({returnValue:true,kind:"touch",frames:4,changedFrames:2,lost:1,resyncs:1,state:{xmin:0,xmax:1919,ymin:0,ymax:1079,clicked:true,contacts:[{slot:0,active:false},{slot:1,active:true,x:100,y:200}]}});
  expect(calls[calls.length-1][0]).toBe("--observe-touch");
  for(const contacts of [[{slot:1,active:false}],[{slot:0,active:true,x:1920,y:0}],[{slot:0,active:true,x:1}],[{slot:0,active:false},{slot:0,active:false}]]){
    const before=response;response={...response,state:{...response.state,contacts}};
    expect(await request("input/touch",selected)).toMatchObject({errorCode:4});response=before;
  }
});

test("DS3 recovery is manager-only, scoped, token-bound and distinguishes physical proof",async()=>{
  const token="0123456789abcdef0123456789abcdef";
  const prepare={action:"prepare",address:"02:11:22:33:44:55",instance:"0005:054C:0268.0002"};
  const confirm={action:"confirm",token,confirmed:true,scopeAcknowledged:true};
  const verify={action:"verify",token};
  const calls:string[][]=[];
  let response:Record<string,unknown>={returnValue:true,phase:"prepared",token,bindAttempted:false,activationAttempted:false,physicalVerified:false};
  const {request}=setup(done=>done(null,'{"returnValue":true,"devices":[]}'),(args,done)=>{calls.push(args);done(null,JSON.stringify(response));});
  expect(await request("ds3/recovery",prepare,false,"other.app")).toMatchObject({errorCode:6});
  expect(await request("ds3/recovery",prepare,true)).toMatchObject({errorCode:1});
  for(const payload of [{...prepare,path:"/sys"},{...prepare,address:"00:00:00:00:00:00"},{...prepare,instance:"0003:054C:0268.0002"},{...confirm,confirmed:false},{...confirm,scopeAcknowledged:false},{...verify,token:"bad"},{...verify,report:[244]}])
    expect(await request("ds3/recovery",payload)).toMatchObject({errorCode:1});
  expect(calls).toHaveLength(0);
  expect(await request("ds3/recovery",prepare)).toEqual(response);
  expect(calls[0]).toEqual(["--ds3-bt-prepare",prepare.address,prepare.instance]);
  response={...response,phase:"await-input",bindAttempted:true,activationAttempted:true};
  expect(await request("ds3/recovery",confirm)).toEqual(response);
  expect(calls[1]).toEqual(["--ds3-bt-confirm",token,"confirmed","scope-acknowledged"]);
  response={...response,phase:"ready",physicalVerified:true};
  expect(await request("ds3/recovery",confirm)).toMatchObject({errorCode:4});
  expect(await request("ds3/recovery",verify)).toEqual(response);
  expect(calls[3]).toEqual(["--ds3-bt-verify",token]);
  for(const bad of [{...response,physicalVerified:false},{...response,token:"f".repeat(32)},{...response,activationAttempted:false}]){
    const saved=response;response=bad;expect(await request("ds3/recovery",verify)).toMatchObject({errorCode:4});response=saved;
  }
  response={...response,phase:"cancelled",physicalVerified:false};
  expect(await request("ds3/recovery",{action:"cancel",token})).toEqual(response);
  response={returnValue:true,phase:"prepared",token,bindAttempted:false,activationAttempted:false,physicalVerified:false,activationOnly:true};
  expect(await request("ds3/recovery",prepare)).toEqual(response);
  response={...response,phase:"await-input",activationAttempted:true};
  expect(await request("ds3/recovery",confirm)).toEqual(response);
  response={...response,phase:"ready",physicalVerified:true};
  expect(await request("ds3/recovery",verify)).toEqual(response);
  for(const bad of [{...response,bindAttempted:true},{...response,activationOnly:false},{...response,activationOnly:undefined},{...response,activationAttempted:false}]){
    const saved=response;response=bad;expect(await request("ds3/recovery",verify)).toMatchObject({errorCode:4});response=saved;
  }
});
