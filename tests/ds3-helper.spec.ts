import { test, expect } from "@playwright/test";
import { registerDs3Helper, parseHelperStatus, parseHelperLinkRequest, type HelperIo } from "../services/web-input/src/ds3-helper";

const live = {version:1,updated:100,tvAddress:"20:3d:bd:95:ea:25",
  controllers:[{instance:"0005:054C:0268.0002",address:"34:c7:31:17:34:65",state:"ready",player:1,led:true},
    {instance:"0005:054C:0268.000A",address:"34:c7:31:1c:22:3a",state:"ready",player:2,led:false},
    {instance:"0005:054C:0268.000E",address:"00:1b:fb:f3:dc:39",state:"unlinked",player:null,led:false}],
  unlinked:["00:1b:fb:f3:dc:39"],usb:[{controller:"34:c7:31:1c:22:3a",result:"paired"}],lastRequest:"unlink 00:1b:fb:f3:dc:39"};

function setup(status:unknown, uptime:number|null=102, writable=true) {
  const handlers: Record<string,(m:any)=>void> = {};
  const written: string[] = [];
  const io: HelperIo = {
    readStatus: () => status === undefined ? undefined : typeof status === "string" ? status : JSON.stringify(status),
    uptime: () => uptime ?? undefined,
    writeRequest: line => { if (!writable) return false; written.push(line); return true; },
  };
  registerDs3Helper({register:(name,handler)=>{handlers[name]=handler;}}, io);
  const request = (name:string, payload:Record<string,unknown>={}, sender="com.fjtrujy.webosgamepad", isSubscription=false) =>
    new Promise<Record<string,unknown>>(resolve => handlers[name]({payload,sender,isSubscription,respond:resolve}));
  return {handlers, request, written};
}

test("helper status is manager-only and normalized", async () => {
  const {handlers, request} = setup(live);
  expect(Object.keys(handlers).sort()).toEqual(["ds3/helperLink", "ds3/helperStatus"]);
  expect(await request("ds3/helperStatus", {}, "other.app")).toMatchObject({returnValue:false, errorCode:6});
  expect(await request("ds3/helperStatus", {address:"x"})).toMatchObject({errorCode:1});
  expect(await request("ds3/helperStatus", {}, undefined, true)).toMatchObject({errorCode:1});
  const result = await request("ds3/helperStatus", {subscribe:false});
  expect(result).toMatchObject({returnValue:true, installed:true, running:true, tvAddress:"20:3d:bd:95:ea:25",
    unlinked:["00:1b:fb:f3:dc:39"], usb:[{controller:"34:c7:31:1c:22:3a", result:"paired"}]});
  expect((result.controllers as unknown[]).length).toBe(3);
});

test("missing, stale or future status is reported honestly", async () => {
  expect(await setup(undefined).request("ds3/helperStatus")).toMatchObject({installed:false, running:false, controllers:[]});
  expect(await setup(live, 200).request("ds3/helperStatus")).toMatchObject({installed:true, running:false});
  expect(await setup(live, null).request("ds3/helperStatus")).toMatchObject({running:false});
  expect(await setup(live, 50).request("ds3/helperStatus")).toMatchObject({running:false});
});

test("malformed helper status is rejected, not partially trusted", () => {
  const bad = [
    "not json", "[]", {...live, version:2}, {...live, tvAddress:"20:3D:BD:95:EA:25"},
    {...live, controllers:[{...live.controllers[0], instance:"0003:054C:0268.0002"}]},
    {...live, controllers:[{...live.controllers[0], state:"connected"}]},
    {...live, controllers:[{...live.controllers[0], player:8}]},
    {...live, controllers:[{...live.controllers[2], player:3}]},
    {...live, controllers:[{...live.controllers[2], led:true}]},
    {...live, controllers:[live.controllers[0], live.controllers[0]]},
    {...live, unlinked:["00:00:00:00:00:00"]}, {...live, unlinked:["a", "a"]},
    {...live, usb:[{controller:"34:c7:31:1c:22:3a", result:"ok"}]},
    {...live, lastRequest:"rm -rf /"}, {...live, controllers:Array(17).fill(live.controllers[0])},
  ];
  for (const value of bad) expect(parseHelperStatus(typeof value === "string" ? value : JSON.stringify(value), 102)).toBeUndefined();
});

test("unlink and relink requests are strict single lines for a running helper", async () => {
  const {request, written} = setup(live);
  expect(await request("ds3/helperLink", {action:"unlink", address:"34:C7:31:17:34:65"}, "other.app")).toMatchObject({errorCode:6});
  for (const payload of [{}, {action:"forget", address:"34:c7:31:17:34:65"}, {action:"unlink", address:"34:c7:31:17:34:65\nrelink"},
    {action:"unlink", address:"00:00:00:00:00:00"}, {action:"unlink", address:"34:c7:31:17:34:65", extra:1}])
    expect(await request("ds3/helperLink", payload)).toMatchObject({errorCode:1});
  expect(written).toEqual([]);
  expect(await request("ds3/helperLink", {action:"unlink", address:"34:C7:31:17:34:65"}))
    .toEqual({returnValue:true, queued:true, action:"unlink", address:"34:c7:31:17:34:65"});
  expect(await request("ds3/helperLink", {action:"relink", address:"00:1b:fb:f3:dc:39", subscribe:false})).toMatchObject({queued:true});
  expect(written).toEqual(["unlink 34:c7:31:17:34:65", "relink 00:1b:fb:f3:dc:39"]);
  expect(parseHelperLinkRequest({action:"relink", address:"00:1B:FB:F3:DC:39"})).toEqual({action:"relink", address:"00:1b:fb:f3:dc:39"});
});

test("requests are refused when the helper is stopped or the box is unavailable", async () => {
  expect(await setup(live, 500).request("ds3/helperLink", {action:"unlink", address:"34:c7:31:17:34:65"})).toMatchObject({errorCode:3});
  expect(await setup(undefined).request("ds3/helperLink", {action:"unlink", address:"34:c7:31:17:34:65"})).toMatchObject({errorCode:3});
  expect(await setup(live, 102, false).request("ds3/helperLink", {action:"unlink", address:"34:c7:31:17:34:65"})).toMatchObject({errorCode:5});
});

test("app client re-validates helper status and link replies", async () => {
  const {BluetoothGamepadManager} = await import("../app/src/lib/management");
  let reply: Record<string, unknown> = {};
  const calls: unknown[] = [];
  const luna = {request: async (method:string, parameters?:Record<string,unknown>) => { calls.push([method, parameters]); return reply as never; },
    subscribe: () => { throw new Error("unused"); }} as never;
  const manager = new BluetoothGamepadManager(luna, luna);
  const {version:_v, updated:_u, ...shape} = live;
  reply = {returnValue:true, installed:true, running:true, ...shape};
  expect(await manager.ds3HelperStatus()).toMatchObject({running:true, unlinked:["00:1b:fb:f3:dc:39"]});
  reply = {returnValue:true, installed:false, running:false, tvAddress:null, controllers:[], unlinked:[], usb:[], lastRequest:null};
  expect(await manager.ds3HelperStatus()).toMatchObject({installed:false, running:false});
  reply = {returnValue:true, installed:true, running:true, ...shape, controllers:[{...live.controllers[0], state:"bogus"}]};
  await expect(manager.ds3HelperStatus()).rejects.toThrow("Invalid DS3 helper status");
  reply = {returnValue:false, errorCode:3, errorText:"DS3 helper is not running"};
  await expect(manager.ds3HelperLink({action:"unlink", address:"34:c7:31:17:34:65"})).rejects.toThrow("not running");
  reply = {returnValue:true, queued:true, action:"unlink", address:"34:c7:31:17:34:65"};
  expect(await manager.ds3HelperLink({action:"unlink", address:"34:C7:31:17:34:65"})).toEqual({action:"unlink", address:"34:c7:31:17:34:65"});
  reply = {returnValue:true, queued:true, action:"relink", address:"34:c7:31:17:34:65"};
  await expect(manager.ds3HelperLink({action:"unlink", address:"34:c7:31:17:34:65"})).rejects.toThrow("Invalid DS3 helper response");
  await expect(manager.ds3HelperLink({action:"forget" as never, address:"34:c7:31:17:34:65"})).rejects.toThrow("Invalid DS3 helper request");
  expect(calls.filter(c => (c as string[])[0] === "ds3/helperLink").length).toBe(3);
});
