import { Observable, firstValueFrom, map, take, timeout } from "rxjs";
import type { Device } from "./interfaces/bluetooth-device.interface";

export interface LunaTransport {
  request<T>(method: string, parameters?: Record<string, unknown>): Promise<T>;
  subscription<T>(method: string, parameters?: Record<string, unknown>): Observable<T>;
}

interface LunaResult {
  returnValue?: boolean;
  errorCode?: number;
  errorText?: string;
}

export interface PairingEvent extends LunaResult {
  request?: string;
  passkey?: number;
  pinCode?: string;
}

export interface HidStatus {
  connected: boolean;
  connecting: boolean;
}

export interface GamepadManager {
  watchDevices(): Observable<Device[]>;
  watchConnection(address: string): Observable<HidStatus>;
  startDiscovery(): Promise<void>;
  stopDiscovery(): Promise<void>;
  pair(address: string): Observable<PairingEvent>;
  cancelPair(address: string): Promise<void>;
  confirmPair(address: string, accept: boolean): Promise<void>;
  connect(address: string): Promise<void>;
  disconnect(address: string): Promise<void>;
  forget(address: string): Promise<void>;
}

export function isGamepad(device: Device): boolean {
  const cod = device.classOfDevice;
  // Bluetooth Peripheral major class, Joystick or Gamepad minor class.
  return (cod & 0x1f00) === 0x0500 &&
    ((cod & 0x3c) === 0x04 || (cod & 0x3c) === 0x08);
}

export function errorMessage(error: unknown): string {
  if (error instanceof Error) return error.message;
  if (typeof error === "object" && error !== null && "errorText" in error) {
    const result = error as LunaResult;
    return (result.errorCode === undefined ? "" : "[" + result.errorCode + "] ") +
      (result.errorText || "Bluetooth operation failed");
  }
  return String(error);
}

function checked<T extends LunaResult>(result: T): T {
  if (result.returnValue === false || result.errorCode !== undefined)
    throw new Error(errorMessage(result));
  return result;
}

function addressParameters(address: string): { address: string } {
  if (!/^([0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(address))
    throw new Error("Invalid Bluetooth address");
  return { address };
}

export class BluetoothGamepadManager implements GamepadManager {
  constructor(private readonly luna: LunaTransport) {}

  watchDevices(): Observable<Device[]> {
    return this.luna.subscription<LunaResult & { devices: Device[] }>("device/getStatus")
      .pipe(map(result => checked(result).devices.filter(isGamepad)));
  }

  watchConnection(address: string): Observable<HidStatus> {
    return this.luna.subscription<LunaResult & HidStatus>("hid/getStatus", addressParameters(address))
      .pipe(map(checked));
  }

  private async request(method: string, parameters?: Record<string, unknown>): Promise<void> {
    checked(await this.luna.request<LunaResult>(method, parameters));
  }

  startDiscovery(): Promise<void> { return this.request("adapter/startDiscovery"); }
  stopDiscovery(): Promise<void> { return this.request("adapter/cancelDiscovery"); }

  pair(address: string): Observable<PairingEvent> {
    return this.luna.subscription<PairingEvent>("adapter/pair", addressParameters(address))
      .pipe(timeout({ each: 60000 }), map(checked));
  }

  cancelPair(address: string): Promise<void> {
    return this.request("adapter/cancelPairing", addressParameters(address));
  }

  confirmPair(address: string, accept: boolean): Promise<void> {
    return this.request("adapter/supplyPasskeyConfirmation", { ...addressParameters(address), accept });
  }

  async connect(address: string): Promise<void> {
    const result = await firstValueFrom(this.luna.subscription<LunaResult>("hid/connect", addressParameters(address))
      .pipe(timeout({ first: 20000 }), take(1)));
    checked(result);
  }

  disconnect(address: string): Promise<void> {
    return this.request("hid/disconnect", addressParameters(address));
  }

  forget(address: string): Promise<void> {
    return this.request("adapter/unpair", addressParameters(address));
  }
}
