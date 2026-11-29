import { test, expect } from "@playwright/test";
import { PairingOwner } from "../app/src/lib/pairing-owner";

test("old wizard cleanup completes before a new pairing of the same address", async () => {
  let release!: () => void;
  const pending = new Promise<void>(resolve => { release = resolve; });
  const calls: string[] = [];
  const owner = new PairingOwner({ cancelPair: async address => { calls.push(address); await pending; } });
  const a = {}, b = {};
  const address = "02:00:00:00:00:01";
  await owner.reserve(a, address);
  expect(owner.start(a)).toBe(true);
  const cancel = owner.cancel(a);
  const next = owner.reserve(b, address);
  await Promise.resolve();
  expect(owner.start(b)).toBe(false);
  release();
  await cancel;
  await next;
  expect(owner.start(b)).toBe(true);
  await owner.cancel(a);
  expect(calls).toEqual([address]);
  owner.finish(b);
  await owner.cancel(b);
  expect(calls).toHaveLength(1);
});

test("cancelled reservation that never started does not cancel a device", async () => {
  let calls = 0;
  const owner = new PairingOwner({ cancelPair: async () => { ++calls; } });
  const a = {}, b = {};
  await owner.reserve(a, "first");
  await expect(owner.reserve(b, "second")).rejects.toThrow("active");
  await owner.cancel(a);
  expect(calls).toBe(0);
  await owner.reserve(b, "second");
  expect(owner.start(b)).toBe(true);
  owner.finish(a);
  expect(owner.start(b)).toBe(false);
  await owner.cancel(b);
  expect(calls).toBe(1);
});

test("failed cancellation surfaces error and cannot cancel a later reservation", async () => {
  let calls = 0;
  const owner = new PairingOwner({ cancelPair: async () => { ++calls; throw new Error("cancel failed"); } });
  const a = {}, b = {};
  await owner.reserve(a, "same");
  expect(owner.start(a)).toBe(true);
  await expect(owner.cancel(a)).rejects.toThrow("cancel failed");
  await owner.reserve(b, "same");
  expect(owner.start(b)).toBe(true);
  await owner.cancel(a);
  expect(calls).toBe(1);
  owner.finish(b);
});
