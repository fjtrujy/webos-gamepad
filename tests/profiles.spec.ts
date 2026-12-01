import { test, expect } from "@playwright/test";
import { assignSlot, emptyProfiles, loadProfiles, parseProfiles, playerSlot, profileAddress, storeProfiles, swapSlots, replaceProfiles, resetInvalidProfiles, PROFILE_KEY, type ProfileStorage } from "../app/src/lib/profiles";
import type { Controller } from "../app/src/lib/controller-identity";

const first = "02:00:00:00:00:01";
const second = "02:00:00:00:00:02";
const third = "02:00:00:00:00:03";
const fourth = "02:00:00:00:00:04";

function memory(): ProfileStorage {
  let value: string | null = null;
  return { getItem: () => value, setItem: (_key, next) => { value = next; } };
}
function controller(address: string, extra: Partial<Controller> = {}): Controller {
  return { id: "address:" + address, name: "Controller", native: [], identity: "address", address, ...extra };
}

test("four logical slots are unique and persist even when a controller disconnects", () => {
  const storage = memory();
  let profiles = loadProfiles(storage);
  [first, second, third, fourth].forEach((address, i) => { profiles = assignSlot(profiles, address, i + 1); });
  storeProfiles(storage, profiles);
  profiles = loadProfiles(storage);
  expect(profiles.entries.map(entry => entry.slot)).toEqual([1, 2, 3, 4]);
  expect(playerSlot(profiles, controller(second))).toBe(2);
  expect(() => assignSlot(profiles, second, 1)).toThrow("already reserved");
  expect(playerSlot(profiles, controller(first))).toBe(1);
  profiles = assignSlot(profiles, first, 0);
  profiles = assignSlot(profiles, second, 1);
  expect(playerSlot(profiles, controller(second))).toBe(1);
  expect(playerSlot(profiles, controller(first))).toBeUndefined();
  expect(profiles.entries.map(entry => entry.slot)).toEqual([1, 3, 4]);
});

test("session and conflicting identities cannot inherit persistent reservations", () => {
  const profiles = assignSlot(emptyProfiles(), first, 1);
  expect(playerSlot(profiles, controller(first, { conflicted: true }))).toBeUndefined();
  expect(profileAddress(controller(first, { identity: "session" }))).toBeUndefined();
  expect(profileAddress(controller("00:00:00:00:00:00"))).toBeUndefined();
  expect(() => assignSlot(profiles, "invalid", 2)).toThrow();
});

test("swap occupied players without eviction and reject stale edits",()=>{
  const storage=memory();
  let original=assignSlot(assignSlot(emptyProfiles(),first,1),second,2);
  storeProfiles(storage,original);
  const swapped=swapSlots(original,1,2);
  expect(swapped.entries).toEqual([{address:second,slot:1},{address:first,slot:2}]);
  expect(original.entries[0].address).toBe(first);
  expect(()=>swapSlots(original,1,3)).toThrow();
  expect(()=>swapSlots(original,1,1)).toThrow();
  expect(replaceProfiles(storage,{...original,entries:original.entries.slice().reverse()},swapped)).toEqual(swapped);
  expect(()=>replaceProfiles(storage,original,assignSlot(original,third,3))).toThrow("Stored profiles changed");
  expect(loadProfiles(storage)).toEqual(swapped);
  expect(()=>resetInvalidProfiles(storage)).toThrow("Stored profiles changed");
  storage.setItem(PROFILE_KEY,"broken");
  expect(()=>replaceProfiles(storage,swapped,original)).toThrow();
  expect(storage.getItem(PROFILE_KEY)).toBe("broken");
  expect(resetInvalidProfiles(storage)).toEqual(emptyProfiles());
});

test("malformed or unsupported storage is rejected without silently changing assignments", () => {
  for (const raw of ["{", '{"version":2,"entries":[]}',
    JSON.stringify({ version: 1, entries: [{ address: first, slot: 1 }, { address: second, slot: 1 }] }),
    JSON.stringify({ version: 1, entries: [{ address: first, slot: 1 }, { address: first, slot: 2 }] }),
    JSON.stringify({ version: 1, entries: [{ address: first, slot: 5 }] }),
    JSON.stringify({ version: 1, entries: [{ address: first, slot: 1.5 }] }),
    JSON.stringify({ version: 1, entries: [null] })]) {
    expect(() => parseProfiles(raw)).toThrow();
  }
  const storage = memory();
  const profiles = assignSlot(emptyProfiles(), first, 1);
  storeProfiles(storage, profiles);
  expect(() => storeProfiles(storage, { version: 1, entries: [{ address: first, slot: 9 }] })).toThrow();
  expect(loadProfiles(storage)).toEqual(profiles);
});
