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

test("service exposes only health and read-only inventory", async () => {
  const { handlers, request } = setup(done => done(null, '{"returnValue":true,"devices":[]}'));
  expect(Object.keys(handlers).sort()).toEqual(["ds3/inspect", "health", "input/capabilities", "input/list", "input/observe", "input/snapshot"]);
  expect(await request("health")).toEqual({ returnValue: true, apiVersion: 6, readOnly: true });
  expect(await request("input/list", { subscribe: false })).toEqual({ returnValue: true, devices: [] });
});

test("rejects caller-supplied paths, arguments and subscriptions", async () => {
  let calls = 0;
  const { request } = setup(() => { calls++; });
  expect(await request("input/list", { path: "/dev/input/event0" })).toMatchObject({ returnValue: false, errorCode: 1 });
  expect(await request("input/list", {}, true)).toMatchObject({ returnValue: false, errorCode: 1 });
  expect(calls).toBe(0);
});

test("bounds concurrency and releases the operation after failure", async () => {
  let complete: (error: Error | null, output: string) => void;
  const { request } = setup(done => { complete = done; });
  const first = request("input/list");
  expect(await request("input/list")).toMatchObject({ errorCode: 2 });
  complete(new Error("helper unavailable"), "");
  expect(await first).toMatchObject({ errorCode: 3 });
  const retry = request("input/list");
  complete(null, '{"returnValue":true,"devices":[]}');
  expect(await retry).toMatchObject({ returnValue: true });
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
  const result = { returnValue: true, batteryPresent: true, capacity: 67, charge: "charging", ledCount: 4, rumble: "advertised", effectSlots: 16, writeEnabled: false };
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
    { charge: ["charging"] }, { ledCount: 257 }, { rumble: "unknown" },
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
