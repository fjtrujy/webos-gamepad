// Keep this module compatible with the legacy TV Node runtime.
export interface InventoryMessage {
  isSubscription?: boolean;
  payload?: Record<string, unknown>;
  respond(response: Record<string, unknown>): unknown;
}

export interface InventoryRegistrar {
  register(name: string, handler: (message: InventoryMessage) => void): unknown;
}

type RunInventory = (done: (error: Error | null, output: string) => void) => void;

export function registerInventoryService(service: InventoryRegistrar, run: RunInventory): void {
  let busy = false;
  service.register("health", message => {
    message.respond({ returnValue: true, apiVersion: 1, readOnly: true });
  });
  service.register("input/list", message => {
    const payload = message.payload || {};
    if (message.isSubscription || typeof payload !== "object" || Array.isArray(payload) || Object.keys(payload).some(key =>
      key !== "subscribe" || payload[key] !== false)) {
      message.respond({ returnValue: false, errorCode: 1, errorText: "Unexpected inventory parameters" });
      return;
    }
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
        if (!result || result.returnValue !== true || !Array.isArray(result.devices) ||
            result.devices.length > 64) throw new Error("Invalid inventory result");
      } catch (_) {
        message.respond({ returnValue: false, errorCode: 4, errorText: "Invalid native inventory response" });
        return;
      }
      message.respond(result);
    }
    try { run(finish); }
    catch (error) { finish(error as Error, ""); }
  });
}
