import { BluetoothGamepadManager } from "./management";
import { MockLuna, mockScenarios, type MockScenario } from "./mock-luna";
import { WebOSService } from "./webos-service";

export const isMock = import.meta.env.DEV && import.meta.env.MODE === "mock";
const requested = isMock ? new URLSearchParams(location.search).get("scenario") : null;
export const scenario = mockScenarios.includes(requested as MockScenario) ? requested as MockScenario : "default";

const mock = isMock ? new MockLuna(scenario) : undefined;
export function simulateDs3Reconnect(): void { mock?.simulateDs3Reconnect(); }
export const manager = new BluetoothGamepadManager(
  mock || new WebOSService("com.webos.service.bluetooth2"),
  mock || new WebOSService("com.fjtrujy.webosgamepad.service")
);
