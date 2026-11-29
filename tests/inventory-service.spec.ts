import { test, expect } from "@playwright/test";
import { registerInventoryService, type InventoryMessage } from "../services/web-input/src/inventory-service";

function setup(run: Parameters<typeof registerInventoryService>[1]) {
  const handlers: Record<string, (message: InventoryMessage) => void> = {};
  registerInventoryService({ register: (name, handler) => { handlers[name] = handler; } }, run);
  function request(name: string, payload: Record<string, unknown> = {}, isSubscription = false) {
    return new Promise<Record<string, unknown>>(resolve => {
      handlers[name]({ payload, isSubscription, respond: resolve });
    });
  }
  return { handlers, request };
}

test("service exposes only health and read-only inventory", async () => {
  const { handlers, request } = setup(done => done(null, '{"returnValue":true,"devices":[]}'));
  expect(Object.keys(handlers).sort()).toEqual(["health", "input/list"]);
  expect(await request("health")).toEqual({ returnValue: true, apiVersion: 1, readOnly: true });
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
