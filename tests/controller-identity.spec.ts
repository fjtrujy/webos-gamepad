import { test, expect } from "@playwright/test";
import { firstValueFrom } from "rxjs";
import { BluetoothGamepadManager, type NativeInput } from "../app/src/lib/management";
import { MockLuna } from "../app/src/lib/mock-luna";
import { reconcileControllers, controllerAddress, sameInput } from "../app/src/lib/controller-identity";
import { profileAddress } from "../app/src/lib/profiles";
import { calibrationKey } from "../app/src/lib/calibration";
import { axisPercent, stateChanged, validSnapshot } from "../app/src/lib/input-state";
import { observeDs3 } from "../app/src/lib/ds3-observation";
import { compareHost, parseAdapterStatus } from "../app/src/lib/adapter-status";
import { controllerFamily } from "../app/src/lib/controller-family";
import { validCapabilities } from "../app/src/lib/capabilities";

test("correlates exact addresses, preserves unknown identical USB pads", async () => {
  const manager = new BluetoothGamepadManager(new MockLuna("four"));
  const bt = await firstValueFrom(manager.watchDevices());
  const native = await manager.listNativeInputs();
  expect(reconcileControllers(bt, native)).toHaveLength(4);
  const usb: NativeInput = { ...native[0], bus: 3, unique: "", event: "event20" };
  expect(reconcileControllers(bt, [usb, { ...usb, event: "event21" }, ...native])).toHaveLength(6);
  const identifiedUsb = { ...usb, unique: native[0].unique.toLowerCase() };
  const merged = reconcileControllers(bt, [identifiedUsb, ...native]);
  expect(merged).toHaveLength(4);
  expect(merged.find(d => d.address === native[0].unique)?.native).toHaveLength(2);
});

test("MTK Bluetooth DS3 correlates the physical address without rewriting native identity or migrating profiles",async()=>{
  const manager=new BluetoothGamepadManager(new MockLuna("ds3-recovery-pilot"));
  const bt=await firstValueFrom(manager.watchDevices());
  const address="02:00:00:00:00:07";
  const input:NativeInput={bus:5,vendor:0x054c,product:0x0268,version:0x0100,name:"MTK HID",
    physical:address,unique:"07:00:00:00:00:02",event:"event6",joystick:"js3",
    sysfs:"/devices/virtual/misc/uhid/0005:054C:0268.0002/input/input8"};
  expect(controllerAddress(input)).toBe(address);
  const combined=reconcileControllers(bt,[input]);
  expect(combined).toHaveLength(1);
  expect(combined[0].native).toEqual([input]);
  expect(profileAddress(combined[0])).toBe(address);
  expect(sameInput(input,{...input,unique:address})).toBe(false);
  // WGP-PAD-1/2 identity remains raw unique; do not silently migrate an
  // older mapping to a different address. Session export is still possible.
  expect(calibrationKey(input,address,0)).toBeUndefined();
  for(const changed of [{...input,version:1},{...input,sysfs:"/devices/other/input/input8"},{...input,unique:"02:00:00:00:00:08"}]){
    expect(controllerAddress(changed)).toBeUndefined();
    expect(reconcileControllers(bt,[changed])).toHaveLength(2);
  }
  const duplicate={...input,event:"event9",sysfs:input.sysfs.replace(".0002/",".0003/")};
  expect(reconcileControllers(bt,[input,duplicate]).filter(c=>c.native.length).every(c=>c.identity==="session")).toBe(true);
  expect(observeDs3(address,{...input,bus:3,unique:"",event:"event7",sysfs:"/devices/usb/input/input7"},[input])).toEqual({state:"present",inputs:[input]});
});

test("cache absence does not remove a native controller; conflicting IDs fail closed", async () => {
  const manager = new BluetoothGamepadManager(new MockLuna("four"));
  const native = await manager.listNativeInputs();
  expect(reconcileControllers([], native)).toHaveLength(4);
  const conflicting = { ...native[0], product: 999, event: "event22" };
  const merged = reconcileControllers([], [native[0], conflicting]);
  expect(merged).toHaveLength(2);
  expect(merged.every(d => d.identity === "session")).toBe(true);
});

test("mock input is independent across pads and stale selections are rejected", async () => {
  const manager = new BluetoothGamepadManager(new MockLuna("four"));
  const [a, b] = await manager.listNativeInputs();
  const first = await manager.sampleInput(a);
  expect(validSnapshot(first)).toBe(true);
  const changed = await manager.sampleInput(a);
  expect(stateChanged(first, changed)).toBe(true);
  expect(changed.buttons[0].pressed).toBe(true);
  expect(axisPercent(changed.axes[0])).toBe(100);
  expect(await manager.sampleInput(b)).toEqual(first);
  await manager.disconnect(a.unique);
  await expect(manager.sampleInput(a)).rejects.toMatchObject({ errorCode: 5 });
});

test("snapshot rejects unrelated key codes, duplicates and invalid axis ranges", () => {
  expect(validSnapshot({ buttons: [{ code: 30, pressed: true }], axes: [] })).toBe(false);
  expect(validSnapshot({ buttons: [{ code: 0x130, pressed: true }, { code: 0x130, pressed: false }], axes: [] })).toBe(false);
  expect(validSnapshot({ buttons: [], axes: [{ code: 0, value: 0, minimum: 1, maximum: 1, flat: 0 }] })).toBe(false);
  expect(axisPercent({ code: 0, value: 2147483647, minimum: -2147483648, maximum: 2147483647, flat: 0 })).toBe(100);
});

test("read-only USB DS3 inspection reports identity and stored host", async () => {
  const manager = new BluetoothGamepadManager(new MockLuna("usb"));
  const [usb] = await manager.listNativeInputs();
  expect(await manager.inspectDs3(usb)).toEqual({
    controllerAddress: "02:00:00:00:00:07", previousHost: "02:00:00:00:FF:01", writeEnabled: false
  });
  await expect(manager.inspectDs3({ ...usb, bus: 5 })).rejects.toThrow("Select a USB DualShock 3 candidate");
  await expect(manager.inspectDs3({ ...usb, event: "event999" })).rejects.toMatchObject({ errorCode: 5 });
});

test("guided reconnect correlates only the selected DS3 address and rejects conflicts", async () => {
  const luna = new MockLuna("ds3-reconnect");
  const manager = new BluetoothGamepadManager(luna);
  const [usb] = await manager.listNativeInputs();
  const info = await manager.inspectDs3(usb);
  expect(compareHost(info.previousHost, await manager.listAdapters())).toBe("matches");
  expect(observeDs3(info.controllerAddress, usb, [usb])).toEqual({ state: "usb-present" });
  expect(observeDs3(info.controllerAddress, usb, [])).toEqual({ state: "waiting" });
  luna.simulateDs3Reconnect();
  const [bt] = await manager.listNativeInputs();
  expect(await firstValueFrom(manager.watchDevices())).toHaveLength(0);
  expect(observeDs3(info.controllerAddress, usb, [bt])).toEqual({ state: "present", inputs: [bt] });
  expect(observeDs3(info.controllerAddress, usb, [bt, usb])).toEqual({ state: "usb-present" });
  expect(observeDs3(info.controllerAddress, usb, [{ ...bt, unique: "02:00:00:00:00:08" }])).toEqual({ state: "waiting" });
  expect(observeDs3(info.controllerAddress, usb, [bt, { ...bt, product: 999 }])).toEqual({ state: "conflict" });
  expect(observeDs3(info.controllerAddress, usb, [bt, { ...bt, sysfs: "/devices/another/input/input8", event: "event8" }])).toEqual({ state: "conflict" });
});

test("adapter status must be a single valid powered adapter for host comparison", () => {
  const address = "02:00:00:00:FF:FF";
  const adapter = { adapterAddress: address.toLowerCase(), powered: true };
  const parsed = parseAdapterStatus([adapter]);
  expect(compareHost(address, parsed)).toBe("matches");
  expect(compareHost("00:00:00:00:00:00", parsed)).toBe("different");
  expect(compareHost(address, [])).toBe("unavailable");
  expect(compareHost(address, parseAdapterStatus([{ ...adapter, powered: false }]))).toBe("unavailable");
  expect(compareHost(address, parseAdapterStatus([adapter, { ...adapter, adapterAddress: "02:00:00:00:00:05" }]))).toBe("ambiguous");
  for (const value of [null, {}, [null], [adapter, adapter], [{ ...adapter, powered: "true" }], [{ ...adapter, adapterAddress: "bad" }]]) {
    expect(() => parseAdapterStatus(value)).toThrow();
  }
});

test("mixed controller families use reported IDs and never infer Xbox Bluetooth from USB", async () => {
  const manager = new BluetoothGamepadManager(new MockLuna("mixed"));
  const inputs = await manager.listNativeInputs();
  expect(inputs.map(input => controllerFamily(input).id)).toEqual(["ds4", "dualsense", "xinput-usb", "switch-pro"]);
  expect(controllerFamily({ ...inputs[2], bus: 5 }).id).toBe("generic");
  expect(controllerFamily({ ...inputs[0], vendor: 1, name: "DualShock 4" }).id).toBe("generic");
  for (const input of inputs) {
    expect(validSnapshot(await manager.sampleInput(input))).toBe(true);
    expect(stateChanged(await manager.sampleInput(input), await manager.sampleInput(input))).toBe(true);
  }
});

test("controller capability metadata distinguishes absent data and real zero capacity", async () => {
  const manager = new BluetoothGamepadManager(new MockLuna("mixed"));
  const inputs = await manager.listNativeInputs();
  const ds4 = await manager.readCapabilities(inputs[0]);
  const xbox = await manager.readCapabilities(inputs[2]);
  expect(ds4).toMatchObject({ batteryPresent: true, capacity: 84, writeEnabled: false });
  expect(xbox).toEqual({ batteryPresent: false, capacity: null, charge: "unknown", ledCount: 0, rumble: "unknown", effectSlots: null, writeEnabled: false });
  expect(validCapabilities({ ...ds4, capacity: 0 })).toBe(true);
  expect(validCapabilities({ ...xbox, capacity: 0 })).toBe(false);
  expect(validCapabilities({ ...ds4, ledCount: -1 })).toBe(false);
  expect(ds4).toMatchObject({rumble:"advertised",effectSlots:16});
  expect(ds4.lightbar).toEqual({red:32,green:64,blue:128,enabled:true});
  expect(validCapabilities({...ds4,lightbar:{...ds4.lightbar,red:256}})).toBe(false);
  expect(validCapabilities({...ds4,playerLedMask:1})).toBe(false);
  expect(validCapabilities({...ds4,rumble:"unknown"})).toBe(false);
  await expect(manager.readCapabilities({ ...inputs[0], event: "event99" })).rejects.toBeDefined();
});

test("DualSense native metadata cannot be confused with legacy DS3 or DS4 LEDs",async()=>{
  const manager=new BluetoothGamepadManager(new MockLuna("mixed"));
  const input=(await manager.listNativeInputs()).find(i=>i.product===0x0ce6)!;
  const caps=await manager.readCapabilities(input);
  expect(caps.dualsenseLeds).toEqual({lightbar:{red:16,green:32,blue:128,brightness:192},playerMask:4});
  expect(validCapabilities({...caps,dualsenseLeds:{playerMask:31}})).toBe(true);
  expect(validCapabilities({...caps,dualsenseLeds:{playerMask:32}})).toBe(false);
  expect(validCapabilities({...caps,ledCount:5})).toBe(false);
  expect(validCapabilities({...caps,dualsenseLeds:{}})).toBe(false);
  expect(validCapabilities({...caps,playerLedMask:1})).toBe(false);
});
