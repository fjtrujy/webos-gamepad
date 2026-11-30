import { test, expect } from "@playwright/test";
import { firstValueFrom, filter, Subject } from "rxjs";
import { BluetoothGamepadManager, displayPasskey, isGamepad, validPasskey, validPin } from "../app/src/lib/management";
import { MockLuna, type MockScenario } from "../app/src/lib/mock-luna";

function setup(scenario: MockScenario = "default", latency = 1) {
  const luna = new MockLuna(scenario, latency);
  return { luna, manager: new BluetoothGamepadManager(luna) };
}
const first = "02:00:00:00:00:01";
const second = "02:00:00:00:00:02";
const third = "02:00:00:00:00:03";

test("discovery is bounded by the owner and does not duplicate devices", async () => {
  const { manager, luna } = setup();
  expect(await firstValueFrom(manager.watchDevices())).toHaveLength(2);
  await manager.startDiscovery();
  await manager.startDiscovery();
  const devices = await firstValueFrom(manager.watchDevices());
  expect(devices).toHaveLength(4);
  expect(new Set(devices.map(d => d.address)).size).toBe(4);
  expect(devices.filter(isGamepad)).toHaveLength(4);
  expect(isGamepad({ ...devices[0], classOfDevice: 0x0540 })).toBe(false);
  await manager.stopDiscovery();
  expect(luna.discoveryActive).toBe(false);
  expect(await firstValueFrom(manager.watchDevices())).toHaveLength(2);
  expect(luna.activeSubscriptions).toBe(0);
});

test("connect, disconnect and forget are independent across identical pads", async () => {
  const { manager, luna } = setup();
  const connected = () => firstValueFrom(manager.watchConnection(first));
  expect((await connected()).connected).toBe(true);
  await manager.connect(second);
  expect((await firstValueFrom(manager.watchConnection(second))).connected).toBe(true);
  await manager.disconnect(first);
  expect((await connected()).connected).toBe(false);
  expect((await firstValueFrom(manager.watchConnection(second))).connected).toBe(true);
  await manager.forget(second);
  expect((await firstValueFrom(manager.watchDevices())).map(d => d.address)).toEqual([first]);
  expect(luna.activeSubscriptions).toBe(0);
});

test("pairing and connection have distinct states", async () => {
  const { manager, luna } = setup();
  const result = await firstValueFrom(manager.pair(third).pipe(filter(e => e.request === "endPairing")));
  expect(result.returnValue).toBe(true);
  expect((await firstValueFrom(manager.watchConnection(third))).connected).toBe(false);
  await manager.connect(third);
  expect((await firstValueFrom(manager.watchConnection(third))).connected).toBe(true);
  expect(luna.activeSubscriptions).toBe(0);
});

test("passkey confirmation completes pairing only on approval", async () => {
  const { manager, luna } = setup("confirm");
  await new Promise<void>((resolve, reject) => {
    const sub = manager.pair(third).subscribe({
      next: event => {
        if (event.request === "confirmPasskey") {
          expect(event.passkey).toBe(123456);
          void manager.confirmPair(third, true).catch(reject);
        }
        if (event.request === "endPairing") { sub.unsubscribe(); resolve(); }
      },
      error: reject,
    });
  });
  expect((await firstValueFrom(manager.watchDevices())).find(d => d.address === third)?.paired).toBe(true);
  expect(luna.activeSubscriptions).toBe(0);
});

test("PIN and passkey entry preserve leading zeroes and wait for terminal pairing result", async () => {
  for (const [scenario, request, code] of [
    ["enter-pin", "enterPinCode", "0123"], ["enter-passkey", "enterPasskey", "012345"]
  ] as const) {
    const { manager, luna } = setup(scenario);
    await new Promise<void>((resolve, reject) => {
      const sub = manager.pair(third).subscribe({
        next: event => {
          if (event.request === request)
            void (scenario === "enter-pin" ? manager.supplyPin(third, code) : manager.supplyPasskey(third, code)).catch(reject);
          if (event.request === "endPairing") { sub.unsubscribe(); resolve(); }
        },
        error: reject
      });
    });
    expect((await firstValueFrom(manager.watchDevices())).find(d => d.address === third)?.paired).toBe(true);
    expect(luna.activeSubscriptions).toBe(0);
  }
  expect(displayPasskey(12345)).toBe("012345");
  expect(displayPasskey(0)).toBe("000000");
  expect(validPin("0123")).toBe(true);
  expect(validPin("")).toBe(false);
  expect(validPin("a".repeat(17))).toBe(false);
  expect(validPasskey("12345")).toBe(false);
  expect(validPasskey("12345x")).toBe(false);
  expect(() => displayPasskey(1000000)).toThrow();
  await expect(setup().manager.supplyPin(third, "")).rejects.toThrow("PIN");
  await expect(setup().manager.supplyPasskey(third, "12345")).rejects.toThrow("Passkey");
});

test("incorrect entered PIN never marks the controller paired", async () => {
  const { manager, luna } = setup("enter-pin");
  await expect(new Promise<void>((resolve, reject) => {
    const sub = manager.pair(third).subscribe({
      next: event => {
        if (event.request === "enterPinCode") void manager.supplyPin(third, "9999").catch(reject);
        if (event.request === "endPairing") { sub.unsubscribe(); resolve(); }
      },
      error: reject
    });
  })).rejects.toThrow("Pairing rejected or failed");
  expect((await firstValueFrom(manager.watchDevices())).some(d => d.address === third)).toBe(false);
  expect(luna.activeSubscriptions).toBe(0);
});

test("cancellation prevents delayed pairing and releases subscriptions", async () => {
  const { manager, luna } = setup("default", 20);
  const sub = manager.pair(third).subscribe({ error: () => {} });
  sub.unsubscribe();
  await manager.cancelPair(third);
  await new Promise(resolve => setTimeout(resolve, 40));
  expect((await firstValueFrom(manager.watchDevices())).some(d => d.address === third)).toBe(false);
  expect(luna.activeSubscriptions).toBe(0);
});

test("cancelling an in-flight HID connection releases its subscription", async () => {
  const { manager, luna } = setup("default", 100);
  const cancelled = new Subject<void>();
  const connection = manager.connect(second, cancelled);
  cancelled.next();
  await expect(connection).rejects.toThrow();
  await new Promise(resolve => setTimeout(resolve, 120));
  expect((await firstValueFrom(manager.watchConnection(second))).connected).toBe(false);
  expect(luna.activeSubscriptions).toBe(0);
});

test("failure is visible and no controller is marked paired", async () => {
  const { manager, luna } = setup("pair-error");
  await expect(firstValueFrom(manager.pair(third))).rejects.toThrow("Pairing rejected or failed");
  expect((await firstValueFrom(manager.watchDevices())).some(d => d.address === third)).toBe(false);
  expect(luna.activeSubscriptions).toBe(0);
});

test("four independent pads, empty adapter and unavailable adapter", async () => {
  expect(await firstValueFrom(setup("four").manager.watchDevices())).toHaveLength(4);
  expect(await firstValueFrom(setup("empty").manager.watchDevices())).toHaveLength(0);
  await expect(firstValueFrom(setup("unavailable").manager.watchDevices())).rejects.toMatchObject({
    errorText: "Bluetooth adapter unavailable"
  });
});

test("native USB inventory works independently of Bluetooth cache and errors", async () => {
  const usb = setup("usb").manager;
  expect(await firstValueFrom(usb.watchDevices())).toHaveLength(0);
  expect(await usb.listNativeInputs()).toMatchObject([{ bus: 3, vendor: 0x054c, product: 0x0268 }]);
  const stale = setup("stale-cache").manager;
  expect(await firstValueFrom(stale.watchDevices())).toHaveLength(0);
  expect(await stale.listNativeInputs()).toMatchObject([{ bus: 5, name: "Legacy Bluetooth DualShock 3" }]);
  expect(await setup("unavailable").manager.listNativeInputs()).toMatchObject([{ bus: 3 }]);
  expect(await setup("four").manager.listNativeInputs()).toHaveLength(4);
  expect(await setup("empty").manager.listNativeInputs()).toHaveLength(0);
  await expect(setup("native-error").manager.listNativeInputs()).rejects.toMatchObject({
    errorText: "Native inventory unavailable"
  });
});

test("broker status recognizes only bounded compatible responses",async()=>{
  const {manager}=setup("four");
  expect(await manager.brokerStatus()).toEqual({mode:"recovery",protocolVersion:2,remainingMs:120000});
  expect(await setup("usb").manager.brokerStatus()).toEqual({mode:"passive",protocolVersion:2,remainingMs:120000});
  expect(await setup("empty").manager.brokerStatus()).toEqual({mode:"absent"});
  await expect(setup("native-error").manager.brokerStatus()).rejects.toMatchObject({errorText:"Native inventory unavailable"});
});
