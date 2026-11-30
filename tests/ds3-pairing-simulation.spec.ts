import {test,expect} from "@playwright/test";
import {Ds3PairingSimulation} from "../app/src/lib/ds3-pairing-simulation";
test("DS3 pairing and restoration require explicit confirmation and a new backup",()=>{
  const s=new Ds3PairingSimulation(), original=s.snapshot().host;
  expect(s.preparePair()).toBe(true);
  expect(s.commit(false)).toBe("cancelled");
  expect(s.snapshot().writes).toBe(0);
  expect(s.preparePair()).toBe(true);
  expect(s.commit(true)).toBe("verified");
  expect(s.snapshot()).toMatchObject({host:s.snapshot().target,writes:1});
  expect(s.prepareRestore(0)).toBe(true);
  expect(s.commit(true)).toBe("verified");
  expect(s.snapshot()).toMatchObject({host:original,writes:2});
  expect(s.snapshot().backups).toHaveLength(2);
  expect(s.prepareRestore(0)).toBe(true);
  expect(s.commit(true)).toBe("unchanged");
  expect(s.snapshot().writes).toBe(2);
});
test("DS3 backup failure or changed host prevents a write",()=>{
  const s=new Ds3PairingSimulation();
  s.preparePair();expect(s.commit(true,"backup-failed")).toBe("backup-failed");
  expect(s.snapshot().backups).toHaveLength(0);
  s.preparePair();expect(s.commit(true,"changed-after-backup")).toBe("changed");
  expect(s.snapshot().writes).toBe(0);
  expect(s.prepareRestore(0)).toBe(false);
});
test("DS3 uncertain write requires explicit reconnect and new restore transaction",()=>{
  const s=new Ds3PairingSimulation();
  s.preparePair();expect(s.commit(true,"unplug-after-write")).toBe("write-uncertain");
  expect(s.prepareRestore(0)).toBe(false);
  expect(s.commit(true)).toBe("invalid");
  s.setConnected(true);
  expect(s.prepareRestore(0)).toBe(true);
  expect(s.commit(true)).toBe("verified");
  expect(s.snapshot().writes).toBe(2);
});
test("DS3 verification failure does not retry and duplicate backup is preserved",()=>{
  const s=new Ds3PairingSimulation();
  s.preparePair();expect(s.commit(true,"verify-failed")).toBe("verify-failed");
  expect(s.commit(true)).toBe("invalid");
  s.preparePair();expect(s.commit(true)).toBe("backup-failed");
  expect(s.snapshot().writes).toBe(1);
  expect(s.snapshot().backups).toHaveLength(1);
});
