// Keep this module compatible with the legacy TV Node runtime.
export interface InventoryMessage {
  sender?: string;
  isSubscription?: boolean;
  payload?: Record<string, unknown>;
  respond(response: Record<string, unknown>): unknown;
}

export interface InventoryRegistrar {
  register(name: string, handler: (message: InventoryMessage) => void): unknown;
}

type RunInventory = (done: (error: Error | null, output: string) => void) => void;
type RunSnapshot = (args: string[], done: (error: Error | null, output: string) => void) => void;

const APP_ID = "com.fjtrujy.webosgamepad";
const isU16 = (value: unknown): value is number =>
  typeof value === "number" && isFinite(value) && Math.floor(value) === value && value >= 0 && value <= 65535;
const isField = (value: unknown, limit = 128): value is string =>
  typeof value === "string" && value.indexOf("\0") < 0 && Buffer.byteLength(value, "utf8") < limit;

function snapshotArgs(payload: Record<string, unknown> | undefined): string[] | undefined {
  if (!payload || typeof payload !== "object" || Array.isArray(payload) ||
      Object.keys(payload).some(key => ["event", "bus", "vendor", "product", "version", "name", "unique", "physical", "sysfs"].indexOf(key) < 0 &&
        !(key === "subscribe" && payload[key] === false))) return;
  if (typeof payload.event !== "string" || !/^event[0-9]{1,26}$/.test(payload.event) ||
      (payload.bus !== 3 && payload.bus !== 5) || !isU16(payload.vendor) ||
      !isU16(payload.product) || !isU16(payload.version) || !isField(payload.name) ||
      !isField(payload.unique) || !isField(payload.physical) || !isField(payload.sysfs, 512) || !payload.sysfs) return;
  return ["--snapshot", payload.event, String(payload.bus), String(payload.vendor),
    String(payload.product), String(payload.version), payload.name, payload.unique, payload.physical, payload.sysfs];
}

export function registerInventoryService(service: InventoryRegistrar, run: RunInventory, sample: RunSnapshot): void {
  let busy = false;
  service.register("health", message => {
    message.respond({ returnValue: true, apiVersion: 2, readOnly: true });
  });

  function invoke(message: InventoryMessage, operation: RunInventory, snapshot: boolean): void {
    if (busy) {
      message.respond({ returnValue: false, errorCode: 2, errorText: "Inventory already running" });
      return;
    }
    busy = true;
    let completed = false;
    function finish(error: Error | null, output: string) {
      if (completed) return;
      completed = true;
      busy = false;
      if (error) {
        message.respond({ returnValue: false, errorCode: 3, errorText: "Native inventory unavailable" });
        return;
      }
      let result: Record<string, unknown>;
      try {
        result = JSON.parse(output);
        if (snapshot && result && result.returnValue === false &&
            isU16(result.errorCode) && result.errorCode >= 11 && result.errorCode <= 15 &&
            typeof result.errorText === "string" && result.errorText.length <= 128) {
          message.respond({ returnValue: false, errorCode: result.errorCode, errorText: result.errorText });
          return;
        }
        if (!result || result.returnValue !== true) throw new Error("Invalid native result");
        if (snapshot ? !Array.isArray(result.buttons) || result.buttons.length > 36 ||
            !Array.isArray(result.axes) || result.axes.length > 64 :
            !Array.isArray(result.devices) || result.devices.length > 64)
          throw new Error("Invalid native result");
      } catch (_) {
        message.respond({ returnValue: false, errorCode: 4, errorText: "Invalid native inventory response" });
        return;
      }
      message.respond(result);
    }
    try { operation(finish); }
    catch (error) { finish(error as Error, ""); }
  }

  service.register("input/list", message => {
    if (message.sender !== APP_ID) {
      message.respond({ returnValue: false, errorCode: 6, errorText: "Controller inventory caller not authorized" });
      return;
    }
    const payload = message.payload || {};
    if (message.isSubscription || typeof payload !== "object" || Array.isArray(payload) || Object.keys(payload).some(key =>
      key !== "subscribe" || payload[key] !== false)) {
      message.respond({ returnValue: false, errorCode: 1, errorText: "Unexpected inventory parameters" });
      return;
    }
    invoke(message, run, false);
  });

  service.register("input/snapshot", message => {
    // The target webos-service library derives sender from the LS2 message.
    // Actual app-to-service registration and permissions remain to be tested.
    // Never trust a caller ID from the JSON payload.
    if (message.sender !== APP_ID) {
      message.respond({ returnValue: false, errorCode: 6, errorText: "Controller tester caller not authorized" });
      return;
    }
    const args = !message.isSubscription && snapshotArgs(message.payload);
    if (!args) {
      message.respond({ returnValue: false, errorCode: 1, errorText: "Invalid controller selection" });
      return;
    }
    invoke(message, done => sample(args, done), true);
  });
}
