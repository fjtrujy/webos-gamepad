import { BehaviorSubject, Observable, Subscriber, map } from "rxjs";
import { TypeOfDevice, type Device } from "./interfaces/bluetooth-device.interface";
import type { LunaTransport, NativeInput, PairingEvent } from "./management";

export type MockScenario = "default" | "empty" | "four" | "pair-error" | "confirm" | "unavailable" | "usb" | "stale-cache" | "native-error";
export const mockScenarios: MockScenario[] = ["default", "empty", "four", "pair-error", "confirm", "unavailable", "usb", "stale-cache", "native-error"];

function device(index: number, name: string, paired: boolean, connected: boolean): Device {
  return {
    name, address: "02:00:00:00:00:0" + index, adapterAddress: "02:00:00:00:FF:FF",
    paired, connectedProfiles: connected ? ["hid"] : [], classOfDevice: 0x0508,
    pairing: false, trusted: paired, serviceClasses: [], rssi: -30,
    scanRecord: [], manufacturerData: {}, typeOfDevice: TypeOfDevice.Bredr, blocked: false
  };
}

export class MockLuna implements LunaTransport {
  private readonly devices: BehaviorSubject<Device[]>;
  private discovering = false;
  private pendingPair?: { address: string; subscriber: Subscriber<PairingEvent>; timer?: ReturnType<typeof setTimeout> };
  private watchers = 0;

  constructor(readonly scenario: MockScenario = "default", private readonly latency = 150) {
    const initial = ["empty", "usb", "stale-cache"].includes(scenario) ? [] : [
      device(1, "DualShock 3", true, true),
      device(2, "DualShock 3", true, false),
      device(3, "DualSense", false, false),
      device(4, "Wireless Controller", false, false)
    ];
    if (scenario === "four") initial.forEach(d => { d.paired = true; d.connectedProfiles = ["hid"]; });
    this.devices = new BehaviorSubject(initial);
  }

  get activeSubscriptions(): number { return this.watchers; }
  get discoveryActive(): boolean { return this.discovering; }

  private fail(errorText: string, errorCode = 1): never {
    throw { returnValue: false, errorText, errorCode };
  }

  private get(address: string): Device {
    const found = this.devices.value.find(d => d.address === address);
    if (!found) return this.fail("Controller not found", 106);
    return found;
  }

  private update(address: string, change: Partial<Device>) {
    this.devices.next(this.devices.value.map(d => d.address === address ? { ...d, ...change } : d));
  }

  private status(address: string) {
    const found = this.get(address);
    return { returnValue: true, connected: found.connectedProfiles.includes("hid"), connecting: false };
  }

  private visible() {
    return this.devices.value.filter(d => d.paired || d.connectedProfiles.length || this.discovering)
      .map(d => ({ ...d, connectedProfiles: d.connectedProfiles.slice() }));
  }

  private nativeInputs(): NativeInput[] {
    if (this.scenario === "empty") return [];
    const usb: NativeInput = {
      bus: 3, vendor: 0x054c, product: 0x0268, version: 0x0111,
      name: "USB DualShock 3", unique: "", event: "event7", joystick: "js0"
    };
    if (this.scenario === "usb" || this.scenario === "unavailable") return [usb];
    if (this.scenario === "stale-cache") return [{
      ...usb, bus: 5, name: "Legacy Bluetooth DualShock 3",
      unique: "02:00:00:00:00:09", event: "event8", joystick: "js1"
    }];
    const connected = this.devices.value.filter(d => d.connectedProfiles.includes("hid"));
    const inputs = connected.map((d, index) => ({
      ...usb, bus: 5, name: d.name, unique: d.address,
      product: d.name === "DualShock 3" ? 0x0268 : 0x0ce6,
      event: "event" + (8 + index), joystick: "js" + (1 + index)
    }));
    return this.scenario === "four" ? inputs : [usb, ...inputs];
  }

  private finishPair(accepted: boolean) {
    const pair = this.pendingPair;
    if (!pair) return;
    this.pendingPair = undefined;
    if (pair.timer !== undefined) clearTimeout(pair.timer);
    if (accepted) {
      this.update(pair.address, { paired: true, trusted: true });
      pair.subscriber.next({ returnValue: true, request: "endPairing" });
    } else {
      pair.subscriber.next({ returnValue: false, request: "endPairing", errorCode: 2, errorText: "Pairing rejected or failed" });
    }
    pair.subscriber.complete();
  }

  async request<T>(method: string, parameters: Record<string, unknown> = {}): Promise<T> {
    if (method === "input/list") {
      if (this.scenario === "native-error") return this.fail("Native inventory unavailable", 3);
      return { returnValue: true, devices: this.nativeInputs() } as unknown as T;
    }
    if (this.scenario === "unavailable") return this.fail("Bluetooth adapter unavailable");
    const address = String(parameters.address || "");
    switch (method) {
      case "adapter/startDiscovery":
        this.discovering = true;
        this.devices.next(this.devices.value);
        break;
      case "adapter/cancelDiscovery":
        this.discovering = false;
        this.devices.next(this.devices.value);
        break;
      case "adapter/cancelPairing":
        if (this.pendingPair?.address === address) this.finishPair(false);
        break;
      case "adapter/supplyPasskeyConfirmation":
        if (!this.pendingPair || this.pendingPair.address !== address) return this.fail("No active pairing");
        this.finishPair(parameters.accept === true);
        break;
      case "hid/disconnect":
        this.get(address);
        this.update(address, { connectedProfiles: [] });
        break;
      case "adapter/unpair":
        this.get(address);
        this.update(address, { paired: false, trusted: false, connectedProfiles: [] });
        break;
      default: return this.fail("Unsupported mock method: " + method);
    }
    return { returnValue: true } as unknown as T;
  }

  subscription<T>(method: string, parameters: Record<string, unknown> = {}): Observable<T> {
    return new Observable<T>(subscriber => {
      if (this.scenario === "unavailable") {
        subscriber.error({ returnValue: false, errorText: "Bluetooth adapter unavailable" });
        return;
      }
      this.watchers++;
      subscriber.add(() => this.watchers--);
      const address = String(parameters.address || "");
      switch (method) {
        case "device/getStatus":
          return this.devices.pipe(map(() => ({ returnValue: true, devices: this.visible() } as unknown as T))).subscribe(subscriber);
        case "hid/getStatus":
          return this.devices.pipe(map(() => this.status(address) as unknown as T)).subscribe(subscriber);
        case "hid/connect": {
          if (!this.get(address).paired) return subscriber.error({ errorText: "Controller is not paired" });
          const timer = setTimeout(() => {
            this.update(address, { connectedProfiles: ["hid"] });
            subscriber.next({ returnValue: true } as unknown as T);
            subscriber.complete();
          }, this.latency);
          return () => clearTimeout(timer);
        }
        case "adapter/pair": {
          this.get(address);
          if (this.pendingPair) return subscriber.error({ errorText: "Pairing already in progress" });
          const pair = { address, subscriber: subscriber as unknown as Subscriber<PairingEvent>, timer: undefined };
          this.pendingPair = pair;
          pair.timer = setTimeout(() => {
            if (this.scenario === "confirm") pair.subscriber.next({ returnValue: true, request: "confirmPasskey", passkey: 123456 });
            else this.finishPair(this.scenario !== "pair-error");
          }, this.latency);
          return () => {
            if (pair.timer !== undefined) clearTimeout(pair.timer);
            if (this.pendingPair === pair) this.pendingPair = undefined;
          };
        }
        default: subscriber.error({ errorText: "Unsupported mock subscription: " + method });
      }
    });
  }
}
