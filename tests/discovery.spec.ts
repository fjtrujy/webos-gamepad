import { test, expect } from "@playwright/test";
import { DiscoveryCoordinator } from "../app/src/lib/discovery";

function deferred() {
  let resolve!: () => void;
  const promise = new Promise<void>(done => { resolve = done; });
  return { promise, resolve };
}

test("closing a pending discovery cannot stop a later wizard's search", async () => {
  const started = deferred(), stopped = deferred();
  const calls: string[] = [];
  const coordinator = new DiscoveryCoordinator({
    startDiscovery: async () => { calls.push("start"); if (calls.length === 1) await started.promise; },
    stopDiscovery: async () => { calls.push("stop"); await stopped.promise; }
  });
  const a = {}, b = {};
  const first = coordinator.acquire(a);
  const close = coordinator.release(a);
  const next = coordinator.acquire(b);
  await Promise.resolve();
  expect(calls).toEqual(["start"]);
  started.resolve();
  await first;
  await Promise.resolve();
  expect(calls).toEqual(["start", "stop"]);
  stopped.resolve();
  await close;
  await next;
  await coordinator.release(a);
  expect(calls).toEqual(["start", "stop", "start"]);
  await coordinator.release(b);
  expect(calls).toEqual(["start", "stop", "start", "stop"]);
});

test("discovery cannot stop unowned search or acquire while another owner is active", async () => {
  let starts = 0, stops = 0;
  const coordinator = new DiscoveryCoordinator({
    startDiscovery: async () => { ++starts; },
    stopDiscovery: async () => { ++stops; }
  });
  const a = {}, b = {};
  await coordinator.release(b);
  await coordinator.acquire(a);
  await coordinator.acquire(a);
  await expect(coordinator.acquire(b)).rejects.toThrow("already owned");
  await coordinator.release(b);
  expect([starts, stops]).toEqual([1, 0]);
  await coordinator.release(a);
  expect([starts, stops]).toEqual([1, 1]);
});

test("failed discovery stop blocks new start until explicit cleanup succeeds", async () => {
  let starts = 0, stops = 0, fail = true;
  const coordinator = new DiscoveryCoordinator({
    startDiscovery: async () => { ++starts; },
    stopDiscovery: async () => { ++stops; if (fail) throw new Error("stop failed"); }
  });
  const a = {}, b = {};
  await coordinator.acquire(a);
  await expect(coordinator.release(a)).rejects.toThrow("stop failed");
  await expect(coordinator.acquire(b)).rejects.toThrow("stop failed");
  expect([starts, stops]).toEqual([1, 2]);
  fail = false;
  await coordinator.acquire(b);
  await coordinator.release(a);
  expect([starts, stops]).toEqual([2, 3]);
  await coordinator.release(b);
  expect([starts, stops]).toEqual([2, 4]);
});

test("failed discovery start never triggers an unowned stop", async () => {
  let stops = 0;
  const coordinator = new DiscoveryCoordinator({
    startDiscovery: async () => { throw new Error("start rejected"); },
    stopDiscovery: async () => { ++stops; }
  });
  const owner = {};
  await expect(coordinator.acquire(owner)).rejects.toThrow("start rejected");
  await coordinator.release(owner);
  expect(stops).toBe(0);
});
