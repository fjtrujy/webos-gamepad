import type { Device } from "./interfaces/bluetooth-device.interface";
import type { NativeInput } from "./management";

export interface Controller {
  id: string;
  name: string;
  bluetooth?: Device;
  native: NativeInput[];
  identity: "address" | "session";
  address?: string;
  conflicted?: boolean;
}

export function canonicalAddress(value: string): string | undefined {
  if (typeof value !== "string" || !/^([0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(value)) return undefined;
  const address = value.toUpperCase();
  return address === "00:00:00:00:00:00" || address === "FF:FF:FF:FF:FF:FF" ? undefined : address;
}

/* Retail MTK UHID reports the Bluetooth physical address in display order
 * and may reverse the raw HID unique bytes. Restrict this exception to the
 * observed DS3 interface, and never rewrite the kernel identity fields.
 * Address correlation is not authentication. */
export function controllerAddress(input:NativeInput):string|undefined {
  const unique=canonicalAddress(input.unique);
  if(input.bus!==5||input.vendor!==0x054c||input.product!==0x0268||input.name!=="MTK HID")return unique;
  const physical=canonicalAddress(input.physical);
  if(input.version!==0x0100||!/^\/devices\/virtual\/misc\/uhid\/0005:054C:0268\.[0-9A-Fa-f]{4,8}\/input\/input[0-9]+$/.test(input.sysfs)||!physical||!unique)return undefined;
  return unique===physical||unique.split(":").reverse().join(":")===physical?physical:undefined;
}

// Exact selected kernel identity. Joystick is display metadata, not
// part of the verified event-reader identity.
export function sameInput(a:NativeInput,b:NativeInput):boolean {
  return a.bus===b.bus && a.vendor===b.vendor && a.product===b.product &&
    a.version===b.version && a.name===b.name && a.unique===b.unique &&
    a.physical===b.physical && a.sysfs===b.sysfs && a.event===b.event;
}

// Preserve list ordering and every displayed/identity field. Avoid
// replacing Svelte props on identical polls; never hide node reuse.
export function sameNativeInventory(a:NativeInput[],b:NativeInput[]):boolean {
  return a.length===b.length && a.every((input,i)=>sameInput(input,b[i]) && input.joystick===b[i].joystick);
}

// Only correlate exact address evidence. Never merge by display name,
// VID/PID, joystick number, or arrival order. Unknown USB identities are
// intentionally session-local; a later verified F2 report may resolve them.
export function reconcileControllers(bluetooth: Device[], native: NativeInput[]): Controller[] {
  const byId = new Map<string, Controller>();
  const conflicting = new Set<string>();
  const models = new Map<string, string>();
  const instanceByTransport = new Map<string, string>();
  for (const input of native) {
    const address = controllerAddress(input);
    if (!address) continue;
    const model = input.vendor + ":" + input.product;
    if (models.has(address) && models.get(address) !== model) conflicting.add(address);
    else models.set(address, model);
    const transportKey = address + ":" + input.bus;
    // Same address/model/transport on two unrelated kernel HID parents
    // may be cloned devices, not two interfaces of one controller.
    const instance = input.sysfs ? input.sysfs.replace(/\/input\/input[0-9]+$/, "") : input.event;
    if (instanceByTransport.has(transportKey) && instanceByTransport.get(transportKey) !== instance)
      conflicting.add(address);
    else instanceByTransport.set(transportKey, instance);
  }
  for (const device of bluetooth) {
    const address = canonicalAddress(device.address);
    if (!address || !(device.paired || device.connectedProfiles?.includes("hid"))) continue;
    const id = "address:" + address;
    if (!byId.has(id)) byId.set(id, {
      id, address, identity: "address", name: device.name || "Bluetooth controller",
      bluetooth: device, native: [], conflicted: conflicting.has(address)
    });
  }
  for (const input of native) {
    const address = controllerAddress(input);
    const trusted = address && !conflicting.has(address);
    const id = trusted ? "address:" + address :
      ["session", input.bus, input.vendor, input.product, input.sysfs || input.event, input.event].join(":");
    let controller = byId.get(id);
    if (!controller) {
      controller = { id, name: input.name || "Native controller", native: [],
        identity: trusted ? "address" : "session", address: trusted ? address : undefined };
      byId.set(id, controller);
    }
    if (!controller.native.some(other => other.event === input.event && other.bus === input.bus))
      controller.native.push(input);
  }
  return Array.from(byId.values()).sort((a, b) => a.name.localeCompare(b.name) || a.id.localeCompare(b.id));
}
