// Gamepad Manager view of the rooted Bluetooth DS3 helper
// (scripts/webos/gamepad-ds3-bt). The helper publishes a read-only status
// file in a root-owned directory and accepts "unlink ADDR"/"relink ADDR"
// requests in a directory only this service's jail user can write.
// Keep this module compatible with the legacy TV Node runtime (ES5).
import * as fs from "fs";
import * as crypto from "crypto";

export type HelperState = "ready" | "activating" | "failed" | "unlinked" | "native";
export interface HelperController {instance:string;address:string;state:HelperState;player:number|null;led:boolean;}
export type HelperUsbResult = "paired" | "already-paired" | "failed";
export interface HelperStatus {
  installed:boolean;running:boolean;tvAddress:string|null;controllers:HelperController[];
  unlinked:string[];usb:{controller:string;result:HelperUsbResult}[];lastRequest:string|null;
}
export type HelperLinkRequest = {action:"unlink"|"relink";address:string};

export const STATUS_PATH = "/tmp/gamepad-ds3-bt-pub/status.json";
export const REQUEST_DIR = "/tmp/gamepad-ds3-bt-req";
// The helper rewrites status every ~2 s; older than this means not running.
const STALE_SECONDS = 15;
const ADDRESS = /^([0-9a-f]{2}:){5}[0-9a-f]{2}$/;
const validAddress = (v:unknown):v is string => typeof v === "string" && ADDRESS.test(v) && v !== "00:00:00:00:00:00";
const validInstance = (v:unknown):v is string => typeof v === "string" && /^0005:054C:0268\.[0-9A-F]{4,8}$/.test(v);
const STATES = ["ready", "activating", "failed", "unlinked", "native"];
const USB_RESULTS = ["paired", "already-paired", "failed"];

export const NOT_INSTALLED: HelperStatus = {installed:false,running:false,tvAddress:null,controllers:[],unlinked:[],usb:[],lastRequest:null};

/** Validate the helper's status JSON. Undefined for malformed input. */
export function parseHelperStatus(text:string|undefined, uptime:number|undefined): HelperStatus|undefined {
  if (text === undefined) return NOT_INSTALLED;
  let raw: unknown;
  try { raw = JSON.parse(text); } catch (e) { return; }
  if (!raw || typeof raw !== "object" || Array.isArray(raw)) return;
  const r = raw as Record<string, unknown>;
  if (r.version !== 1 || typeof r.updated !== "number" || !isFinite(r.updated) || r.updated < 0 ||
      (r.tvAddress !== null && !validAddress(r.tvAddress)) ||
      !Array.isArray(r.controllers) || r.controllers.length > 16 ||
      !Array.isArray(r.unlinked) || r.unlinked.length > 16 ||
      !Array.isArray(r.usb) || r.usb.length > 8 ||
      (r.lastRequest !== null && (typeof r.lastRequest !== "string" || !/^(unlink|relink) ([0-9a-f]{2}:){5}[0-9a-f]{2}$/.test(r.lastRequest))))
    return;
  const controllers: HelperController[] = [];
  for (const c of r.controllers) {
    if (!c || typeof c !== "object" || Array.isArray(c) || !validInstance(c.instance) || !validAddress(c.address) ||
        STATES.indexOf(c.state) < 0 || typeof c.led !== "boolean" ||
        (c.state === "ready" ? !(typeof c.player === "number" && c.player >= 1 && c.player <= 7 && Math.floor(c.player) === c.player) : c.player !== null) ||
        (c.led && c.state !== "ready") || controllers.some(o => o.instance === c.instance))
      return;
    controllers.push({instance:c.instance,address:c.address,state:c.state,player:c.player,led:c.led});
  }
  const unlinked: string[] = [];
  for (const a of r.unlinked) { if (!validAddress(a) || unlinked.indexOf(a) >= 0) return; unlinked.push(a); }
  const usb: {controller:string;result:HelperUsbResult}[] = [];
  for (const u of r.usb) {
    if (!u || typeof u !== "object" || Array.isArray(u) || !validAddress(u.controller) || USB_RESULTS.indexOf(u.result) < 0) return;
    usb.push({controller:u.controller,result:u.result});
  }
  // A status file left behind by a crashed helper must not look live.
  const running = uptime !== undefined && r.updated <= uptime + 1 && uptime - r.updated <= STALE_SECONDS;
  return {installed:true,running,tvAddress:r.tvAddress as string|null,controllers,unlinked,usb,lastRequest:r.lastRequest as string|null};
}

export function parseHelperLinkRequest(value:unknown): HelperLinkRequest|undefined {
  if (!value || typeof value !== "object" || Array.isArray(value)) return;
  const r = value as Record<string, unknown>;
  if (Object.keys(r).some(k => k === "subscribe" ? r[k] !== false : k !== "action" && k !== "address")) return;
  if ((r.action !== "unlink" && r.action !== "relink") || typeof r.address !== "string") return;
  const address = r.address.toLowerCase();
  return validAddress(address) ? {action:r.action, address} : undefined;
}

export interface HelperIo {
  readStatus(): string|undefined;      // undefined when the helper is not installed/running
  uptime(): number|undefined;
  /** Atomically place one request line; false if the request box is unavailable. */
  writeRequest(line: string): boolean;
}

export function nodeHelperIo(): HelperIo {
  return {
    readStatus() {
      try {
        const stat = fs.lstatSync(STATUS_PATH);
        if (!stat.isFile() || stat.size > 16384) return;
        return fs.readFileSync(STATUS_PATH, "utf8");
      } catch (e) { return; }
    },
    uptime() {
      try { const v = parseFloat(fs.readFileSync("/proc/uptime", "utf8")); return isFinite(v) ? v : undefined; }
      catch (e) { return; }
    },
    writeRequest(line) {
      try {
        const dir = fs.lstatSync(REQUEST_DIR);
        const uid = process.getuid ? process.getuid() : -1;
        if (!dir.isDirectory() || dir.uid !== uid || (dir.mode & 0o777) !== 0o700) return false;
        const name = REQUEST_DIR + "/" + Date.now() + "-" + crypto.randomBytes(8).toString("hex");
        fs.writeFileSync(name + ".tmp", line + "\n", {mode: 0o600});
        fs.renameSync(name + ".tmp", name + ".req");
        return true;
      } catch (e) { return false; }
    }
  };
}

interface Message {sender?:string;isSubscription?:boolean;payload?:Record<string,unknown>;respond(response:Record<string,unknown>):unknown;}
const APP_ID = "com.fjtrujy.webosgamepad";

export function registerDs3Helper(service:{register(name:string,handler:(message:Message)=>void):unknown}, io:HelperIo): void {
  function status(): HelperStatus|undefined { return parseHelperStatus(io.readStatus(), io.uptime()); }
  service.register("ds3/helperStatus", message => {
    if (message.sender !== APP_ID) { message.respond({returnValue:false,errorCode:6,errorText:"DS3 helper status caller not authorized"}); return; }
    const payload = message.payload || {};
    if (message.isSubscription || Object.keys(payload).some(k => k !== "subscribe" || payload[k] !== false)) {
      message.respond({returnValue:false,errorCode:1,errorText:"Unexpected DS3 helper status parameters"}); return;
    }
    const result = status();
    if (!result) { message.respond({returnValue:false,errorCode:4,errorText:"Invalid DS3 helper status"}); return; }
    message.respond({returnValue:true,...result});
  });
  service.register("ds3/helperLink", message => {
    if (message.sender !== APP_ID) { message.respond({returnValue:false,errorCode:6,errorText:"DS3 helper caller not authorized"}); return; }
    const request = !message.isSubscription && parseHelperLinkRequest(message.payload);
    if (!request) { message.respond({returnValue:false,errorCode:1,errorText:"Invalid DS3 helper request"}); return; }
    const current = status();
    if (!current || !current.running) { message.respond({returnValue:false,errorCode:3,errorText:"DS3 helper is not running"}); return; }
    if (!io.writeRequest(request.action + " " + request.address)) {
      message.respond({returnValue:false,errorCode:5,errorText:"DS3 helper request box unavailable"}); return;
    }
    message.respond({returnValue:true,queued:true,action:request.action,address:request.address});
  });
}
