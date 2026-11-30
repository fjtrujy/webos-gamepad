import { BluetoothGamepadManager } from "./management";
import { MockLuna, mockScenarios, type MockScenario } from "./mock-luna";
import { WebOSService } from "./webos-service";
import { activateDs3, type ActivationResult } from "./ds3-activation";
import type { NativeInput } from "./management";
import { DiscoveryCoordinator } from "./discovery";
import { PairingOwner } from "./pairing-owner";

export const isMock = import.meta.env.DEV && import.meta.env.MODE === "mock";
const requested = isMock ? new URLSearchParams(location.search).get("scenario") : null;
export const scenario = mockScenarios.includes(requested as MockScenario) ? requested as MockScenario : "default";

const mock = isMock ? new MockLuna(scenario) : undefined;
export function simulateDs3Reconnect(): void { mock?.simulateDs3Reconnect(); }
export async function inspectSimulatedXInput(input:NativeInput):Promise<boolean>{return !!mock?.simulateXInputFingerprint(input);}
export async function initializeSimulatedXInput(input:NativeInput):Promise<void>{
  if(!mock)throw new Error("Simulation only");await mock.simulateXInputQuery(input);
}
export async function simulateDs3Activation(input: NativeInput, active: () => boolean): Promise<ActivationResult> {
  if (!mock) return "cancelled";
  return activateDs3(input, {
    list: () => manager.listNativeInputs(),
    sample: selected => manager.sampleInput(selected),
    activate: (selected, report) => mock.simulateActivation(selected, report),
    delay: () => new Promise(resolve => setTimeout(resolve, 250))
  }, active, true);
}
export const manager = new BluetoothGamepadManager(
  mock || new WebOSService("com.webos.service.bluetooth2"),
  mock || new WebOSService("com.fjtrujy.webosgamepad.service")
);
export const discovery = new DiscoveryCoordinator(manager);
export const pairingOwner = new PairingOwner(manager);
