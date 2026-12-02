import {parseAuxiliaryObservation,type AuxiliaryKind,type AuxiliaryObservation} from "../../../services/web-input/src/auxiliary-observation";
import {parseDs3RecoveryStatus,parseDs3RecoveryRequest,parseDs3RecoveryResult,type Ds3RecoveryStatus,type Ds3RecoveryRequest,type Ds3RecoveryResult} from "../../../services/web-input/src/ds3-recovery-status";
import {parseHelperStatus,parseHelperLinkRequest,type HelperStatus,type HelperLinkRequest} from "../../../services/web-input/src/ds3-helper";
import {validCaptureCounts,type ButtonEdges} from "../../../services/web-input/src/capture-history";
import {parsePilotResponse,type PilotRequest,type PilotResponse} from "./pilot-simulation";
import { Observable, firstValueFrom, map, take, takeUntil, takeWhile, timer, timeout } from "rxjs";
import type { Device } from "./interfaces/bluetooth-device.interface";
import { validSnapshot, validObservation, type InputSnapshot, type InputObservation } from "./input-state";
import { parseAdapterStatus, type AdapterStatus } from "./adapter-status";
import { validCapabilities, type Capabilities } from "./capabilities";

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
  address?: string;
  request?: string;
  passkey?: number;
  pinCode?: string;
}

export interface HidStatus {
  connected: boolean;
  connecting: boolean;
}

export interface NativeInput {
  bus: number;
  vendor: number;
  product: number;
  version: number;
  name: string;
  unique: string;
  physical: string;
  sysfs: string;
  event: string;
  joystick: string;
}

export interface Ds3Inspection {
  controllerAddress: string;
  previousHost: string;
  writeEnabled: false;
}

export interface XInputInspection { instance:string; attempted:boolean; }
export interface CaptureSelection {slot:number;input:NativeInput;}
export interface CaptureReading {slot:number;status:"ready"|"lost"|"disconnected";frames:number;changedFrames:number;buttonTransitions:number;lost:number;saturated:boolean;state:InputSnapshot|null;buttonEdges?:ButtonEdges[];}
const counter=(n:unknown):n is number=>typeof n==="number"&&Number.isInteger(n)&&n>=0&&n<=0xffffffff;
export function parseCapture(value:unknown,slots:number[]):CaptureReading[]{
  if(!Array.isArray(value)||value.length!==slots.length)throw Error("Invalid capture response");
  const seen=new Set<number>();
  return value.map(p=>{
    if(!p||slots.indexOf(p.slot)<0||seen.has(p.slot)||!["ready","lost","disconnected"].includes(p.status)||
      !counter(p.frames)||!counter(p.changedFrames)||p.changedFrames>p.frames||!counter(p.buttonTransitions)||p.buttonTransitions>p.changedFrames*36||
      !counter(p.lost)||typeof p.saturated!=="boolean"||(p.status==="ready"?!validSnapshot(p.state):p.state!==null))throw Error("Invalid capture response");
    if(!validCaptureCounts(p))throw Error("Invalid capture counters");
    seen.add(p.slot);
    return {slot:p.slot,status:p.status,frames:p.frames,changedFrames:p.changedFrames,buttonTransitions:p.buttonTransitions,lost:p.lost,saturated:p.saturated,
      state:p.state?{buttons:p.state.buttons,axes:p.state.axes}:null,
      ...(p.buttonEdges!==undefined?{buttonEdges:p.buttonEdges.map((e:ButtonEdges)=>[e[0],e[1],e[2]] as ButtonEdges)}:{})};
  });
}
export type BrokerStatus={mode:"absent"}|{mode:"passive"|"recovery"|"feedback-simulation"|"ds3-recovery";protocolVersion:2;remainingMs:number};
export function parseBrokerStatus(value:unknown):BrokerStatus{
  if(!value||typeof value!=="object")throw new Error("Invalid broker status response");
  const status=value as Record<string,unknown>;
  if(status.mode==="absent")return {mode:"absent"};
  if((status.mode!=="passive"&&status.mode!=="recovery"&&status.mode!=="feedback-simulation"&&status.mode!=="ds3-recovery")||status.protocolVersion!==2||
    typeof status.remainingMs!=="number"||!Number.isInteger(status.remainingMs)||status.remainingMs<1||status.remainingMs>180000)
    throw new Error("Invalid broker status response");
  return {mode:status.mode,protocolVersion:2,remainingMs:status.remainingMs};
}
export type XInputTransferStatus="transferred"|"already-attempted"|"uncertain";
export function isXInputCandidate(input:NativeInput):boolean {
  return input.bus===3&&input.vendor===0x045e&&input.product===0x028e&&input.version===0x0110;
}
function validInstance(value:unknown):value is string {
  return typeof value==="string"&&/^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}:[0-9]{1,3}:[0-9]{1,3}:[0-9]{1,20}:[0-9]{1,20}$/.test(value);
}

export function isUsbDs3(input: NativeInput): boolean {
  return input.bus === 3 && input.vendor === 0x054c && input.product === 0x0268;
}

function selection(input: NativeInput) {
  if (!isNativeInput(input)) throw new Error("Invalid input identity");
  return { event: input.event, bus: input.bus, vendor: input.vendor, product: input.product,
    version: input.version, name: input.name, unique: input.unique,
    physical: input.physical, sysfs: input.sysfs };
}

export interface GamepadManager {
  feedbackLab(request:FeedbackLabRequest):Promise<FeedbackLabResponse>;
  pilotSimulation(request:PilotRequest):Promise<PilotResponse>;
  startCapture(players:CaptureSelection[]):Promise<string>;
  readCapture(session:string,slots:number[]):Promise<CaptureReading[]>;
  stopCapture(session:string):Promise<void>;
  captureInputs(players:CaptureSelection[]):Promise<CaptureReading[]>;
  brokerStatus():Promise<BrokerStatus>;
  ds3RecoveryStatus():Promise<Ds3RecoveryStatus>;
  ds3HelperStatus():Promise<HelperStatus>;
  ds3HelperLink(request:HelperLinkRequest):Promise<HelperLinkRequest>;
  recoverDs3(request:Ds3RecoveryRequest):Promise<Ds3RecoveryResult>;
  listAdapters(): Promise<AdapterStatus[]>;
  watchDevices(): Observable<Device[]>;
  listNativeInputs(): Promise<NativeInput[]>;
  sampleInput(input: NativeInput): Promise<InputSnapshot>;
  observeInput(input: NativeInput): Promise<InputObservation>;
  observeAuxiliary(input:NativeInput,kind:AuxiliaryKind):Promise<AuxiliaryObservation>;
  readCapabilities(input: NativeInput): Promise<Capabilities>;
  inspectDs3(input: NativeInput): Promise<Ds3Inspection>;
  inspectXInput(input:NativeInput):Promise<XInputInspection>;
  initializeXInput(input:NativeInput,instance:string):Promise<XInputTransferStatus>;
  watchConnection(address: string): Observable<HidStatus>;
  startDiscovery(): Promise<void>;
  stopDiscovery(): Promise<void>;
  pair(address: string): Observable<PairingEvent>;
  cancelPair(address: string): Promise<void>;
  confirmPair(address: string, accept: boolean): Promise<void>;
  supplyPin(address: string, pin: string): Promise<void>;
  supplyPasskey(address: string, passkey: string): Promise<void>;
  connect(address: string, cancelled?: Observable<void>): Promise<void>;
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

export function validPin(pin: string): boolean {
  // Classic Bluetooth PIN is at most 16 bytes; use printable ASCII here.
  return typeof pin === "string" && /^[\x20-\x7e]{1,16}$/.test(pin);
}

export function validPasskey(passkey: string): boolean {
  return typeof passkey === "string" && /^[0-9]{6}$/.test(passkey);
}

export function displayPasskey(passkey: number | undefined): string {
  if (!Number.isInteger(passkey) || passkey < 0 || passkey > 999999)
    throw new Error("Invalid Bluetooth passkey");
  return ("000000" + passkey).slice(-6);
}

export class BluetoothGamepadManager implements GamepadManager {
  constructor(private readonly luna: LunaTransport, private readonly nativeLuna = luna) {}

  async pilotSimulation(request:PilotRequest):Promise<PilotResponse>{
    return parsePilotResponse(checked(await this.nativeLuna.request<LunaResult>("feedback/pilotSimulation",{...request})),request);
  }

  async feedbackLab(request:FeedbackLabRequest):Promise<FeedbackLabResponse>{
    const result=checked(await this.nativeLuna.request<LunaResult&FeedbackLabResponse>("feedback/simulation",{...request}));
    if(result.returnValue!==true||result.simulation!==true)throw Error("Invalid synthetic feedback response");
    if(request.action==="start"){
      if(typeof result.session!=="string"||!/^[0-9a-f]{32}$/.test(result.session))throw Error("Invalid feedback session");
      return {simulation:true,session:result.session};
    }
    if(request.action==="stop")return {simulation:true};
    if(!Array.isArray(result.players)||result.players.length!==4||result.players.some((p,i)=>!p||p.slot!==i+1||typeof p.connected!=="boolean"||p.ledSupported!==(i<2)||p.rumbleSupported!==(i<3)||!Number.isInteger(p.ledMask)||p.ledMask<0||p.ledMask>15||typeof p.rumbleActive!=="boolean"||![p.strong,p.weak].every(n=>Number.isInteger(n)&&n>=0&&n<=65535)||((!p.connected||!p.ledSupported)&&p.ledMask!==0)||((!p.connected||!p.rumbleSupported)&&p.rumbleActive)||(!p.rumbleActive&&(p.strong!==0||p.weak!==0))||(p.rumbleActive&&!p.strong&&!p.weak)))throw Error("Invalid synthetic feedback state");
    return {simulation:true,players:result.players};
  }

  async brokerStatus():Promise<BrokerStatus>{
    const result=checked(await this.nativeLuna.request<LunaResult&BrokerStatus>("broker/status"));
    if(result.returnValue!==true)throw new Error("Invalid broker status response");
    return parseBrokerStatus(result);
  }
  async ds3RecoveryStatus():Promise<Ds3RecoveryStatus>{
    const result=parseDs3RecoveryStatus(checked(await this.nativeLuna.request<LunaResult>("ds3/recoveryStatus")));
    if(!result)throw Error("Invalid DS3 recovery status");
    return result;
  }
  async ds3HelperStatus():Promise<HelperStatus>{
    const r=checked(await this.nativeLuna.request<LunaResult>("ds3/helperStatus"));
    const {returnValue:_ignored,...rest}=r as LunaResult&Record<string,unknown>;
    // The service already reports liveness; re-validate the shape only.
    const parsed=rest.installed===false?parseHelperStatus(undefined,undefined):parseHelperStatus(JSON.stringify({version:1,updated:0,...rest}),0);
    if(!parsed||typeof rest.running!=="boolean"||typeof rest.installed!=="boolean")throw Error("Invalid DS3 helper status");
    return {...parsed,installed:rest.installed,running:rest.running};
  }
  async ds3HelperLink(request:HelperLinkRequest):Promise<HelperLinkRequest>{
    const clean=parseHelperLinkRequest(request);
    if(!clean)throw Error("Invalid DS3 helper request");
    const r=checked(await this.nativeLuna.request<LunaResult&{queued?:unknown;action?:unknown;address?:unknown}>("ds3/helperLink",{...clean}));
    if(r.queued!==true||r.action!==clean.action||r.address!==clean.address)throw Error("Invalid DS3 helper response");
    return clean;
  }
  async recoverDs3(request:Ds3RecoveryRequest):Promise<Ds3RecoveryResult>{
    const clean=parseDs3RecoveryRequest(request);
    if(!clean)throw Error("Invalid DS3 recovery request");
    const result=parseDs3RecoveryResult(checked(await this.nativeLuna.request<LunaResult>("ds3/recovery",{...clean})),clean);
    if(!result)throw Error("Invalid DS3 recovery result");
    return result;
  }
  async captureInputs(players:CaptureSelection[]):Promise<CaptureReading[]>{
    if(!players.length||players.length>4||players.some(p=>!Number.isInteger(p.slot)||p.slot<1||p.slot>4)||new Set(players.map(p=>p.slot)).size!==players.length)
      throw Error("Invalid capture selection");
    const result=checked(await this.nativeLuna.request<LunaResult&{players:unknown}>("input/capture",{players:players.map(p=>({slot:p.slot,input:selection(p.input)}))}));
    if(result.returnValue!==true)throw Error("Invalid capture response");
    return parseCapture(result.players,players.map(p=>p.slot));
  }
  async startCapture(players:CaptureSelection[]):Promise<string>{
    if(!players.length||players.length>4||players.some(p=>!Number.isInteger(p.slot)||p.slot<1||p.slot>4)||new Set(players.map(p=>p.slot)).size!==players.length)
      throw Error("Invalid capture selection");
    const result=checked(await this.nativeLuna.request<LunaResult&{session:unknown}>("capture/start",{players:players.map(p=>({slot:p.slot,input:selection(p.input)}))}));
    if(result.returnValue!==true||typeof result.session!=="string"||!/^[0-9a-f]{32}$/.test(result.session))throw Error("Invalid capture session");
    return result.session;
  }
  async readCapture(session:string,slots:number[]):Promise<CaptureReading[]>{
    if(!/^[0-9a-f]{32}$/.test(session))throw Error("Invalid capture session");
    const result=checked(await this.nativeLuna.request<LunaResult&{players:unknown}>("capture/read",{session}));
    if(result.returnValue!==true)throw Error("Invalid capture response");
    return parseCapture(result.players,slots);
  }
  async stopCapture(session:string):Promise<void>{
    if(!/^[0-9a-f]{32}$/.test(session))throw Error("Invalid capture session");
    const result=checked(await this.nativeLuna.request<LunaResult>("capture/stop",{session}));
    if(result.returnValue!==true)throw Error("Invalid capture response");
  }

  async listAdapters(): Promise<AdapterStatus[]> {
    const result = checked(await this.luna.request<LunaResult & { adapters: unknown }>("adapter/getStatus"));
    if (result.returnValue !== true) throw new Error("Invalid Bluetooth adapter response");
    return parseAdapterStatus(result.adapters);
  }

  watchDevices(): Observable<Device[]> {
    return this.luna.subscription<LunaResult & { devices: Device[] }>("device/getStatus")
      .pipe(map(result => checked(result).devices.filter(isGamepad)));
  }

  async listNativeInputs(): Promise<NativeInput[]> {
    const result = checked(await this.nativeLuna.request<LunaResult & { devices: NativeInput[] }>("input/list"));
    if (!Array.isArray(result.devices) || result.devices.length > 64 ||
        !result.devices.every(isNativeInput)) throw new Error("Invalid native inventory response");
    return result.devices;
  }

  async sampleInput(input: NativeInput): Promise<InputSnapshot> {
    const result = checked(await this.nativeLuna.request<LunaResult & InputSnapshot>("input/snapshot", selection(input)));
    if (!validSnapshot(result)) throw new Error("Invalid controller snapshot");
    return { buttons: result.buttons, axes: result.axes };
  }
  async observeInput(input: NativeInput): Promise<InputObservation> {
    const result = checked(await this.nativeLuna.request<LunaResult & InputObservation>("input/observe", selection(input)));
    if (!validObservation(result)) throw new Error("Invalid controller event observation");
    const { frames, changedFrames, buttonTransitions, lost, state } = result;
    return { frames, changedFrames, buttonTransitions, lost, state: { buttons: state.buttons, axes: state.axes } };
  }

  async observeAuxiliary(input:NativeInput,kind:AuxiliaryKind):Promise<AuxiliaryObservation>{
    if((kind!=="motion"&&kind!=="touch")||input.vendor!==0x054c||![0x05c4,0x09cc,0x0ce6,0x0df2].includes(input.product))
      throw Error("Unsupported controller capabilities");
    const result=checked(await this.nativeLuna.request<LunaResult>("input/"+kind,selection(input)));
    const parsed=parseAuxiliaryObservation(result,kind);
    if(!parsed)throw Error("Invalid auxiliary observation");
    return parsed;
  }

  async readCapabilities(input: NativeInput): Promise<Capabilities> {
    const result = checked(await this.nativeLuna.request<LunaResult & Capabilities>("input/capabilities", selection(input)));
    if (!validCapabilities(result)) throw new Error("Invalid controller capabilities");
    const { batteryPresent, capacity, charge, ledCount, rumble, effectSlots, writeEnabled,playerLedMask,lightbar,dualsenseLeds,playstationVersions,auxiliary } = result;
    if(playerLedMask!==undefined&&(input.vendor!==0x054c||input.product!==0x0268))throw Error("Invalid player LED mapping");
    if(lightbar!==undefined&&(input.vendor!==0x054c||(input.product!==0x05c4&&input.product!==0x09cc)))throw Error("Invalid lightbar mapping");
    if(dualsenseLeds!==undefined&&(input.vendor!==0x054c||(input.product!==0x0ce6&&input.product!==0x0df2)))throw Error("Invalid DualSense LED mapping");
    if(playstationVersions!==undefined&&(input.vendor!==0x054c||![0x05c4,0x09cc,0x0ce6,0x0df2].includes(input.product)))throw Error("Invalid PlayStation version metadata");
    if(auxiliary!==undefined&&(input.vendor!==0x054c||![0x05c4,0x09cc,0x0ce6,0x0df2].includes(input.product)||(auxiliary.touchpad==="integrated"&&![0x05c4,0x09cc].includes(input.product))))throw Error("Invalid auxiliary capabilities");
    return { batteryPresent, capacity, charge, ledCount, rumble, effectSlots, writeEnabled,...(playerLedMask===undefined?{}:{playerLedMask}),...(lightbar===undefined?{}:{lightbar}),...(dualsenseLeds===undefined?{}:{dualsenseLeds}),...(playstationVersions===undefined?{}:{playstationVersions}),...(auxiliary===undefined?{}:{auxiliary}) };
  }

  async inspectDs3(input: NativeInput): Promise<Ds3Inspection> {
    if (!isUsbDs3(input)) throw new Error("Select a USB DualShock 3 candidate");
    const result = checked(await this.nativeLuna.request<LunaResult & Ds3Inspection>("ds3/inspect", selection(input)));
    const address = (value: unknown) => typeof value === "string" && /^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(value);
    if (!address(result.controllerAddress) || result.controllerAddress === "00:00:00:00:00:00" ||
        result.controllerAddress === "FF:FF:FF:FF:FF:FF" || !address(result.previousHost) ||
        result.writeEnabled !== false) throw new Error("Invalid DS3 inspection response");
    return { controllerAddress: result.controllerAddress, previousHost: result.previousHost, writeEnabled: false };
  }

  async inspectXInput(input:NativeInput):Promise<XInputInspection> {
    if(!isXInputCandidate(input))throw new Error("Select a compatible USB XInput candidate");
    const result=checked(await this.nativeLuna.request<LunaResult&XInputInspection>("xinput/inspect",selection(input)));
    if(result.returnValue!==true||!validInstance(result.instance)||typeof result.attempted!=="boolean")
      throw new Error("Invalid XInput inspection response");
    return {instance:result.instance,attempted:result.attempted};
  }

  // Only the explicit consent workflow calls this method; the service
  // independently requires fresh inspection/observation and a one-shot token.
  async initializeXInput(input:NativeInput,instance:string):Promise<XInputTransferStatus> {
    if(!isXInputCandidate(input)||!validInstance(instance))throw new Error("Invalid XInput selection");
    const result=checked(await this.nativeLuna.request<LunaResult&{status:XInputTransferStatus}>("xinput/initialize",
      {...selection(input),instance,confirmed:true,baselineActuated:true}));
    if(result.returnValue!==true||!["transferred","already-attempted","uncertain"].includes(result.status))
      throw new Error("Invalid XInput initialization response");
    return result.status;
  }

  watchConnection(address: string): Observable<HidStatus> {
    return this.luna.subscription<LunaResult & HidStatus & {address?:string}>("hid/getStatus", addressParameters(address))
      .pipe(map(result=>{
        checked(result);
        if(result.returnValue!==true||typeof result.connected!=="boolean"||typeof result.connecting!=="boolean"||
           (result.address!==undefined&&(typeof result.address!=="string"||result.address.toUpperCase()!==address.toUpperCase())))
          throw Error("Invalid or mismatched HID connection status");
        return {connected:result.connected,connecting:result.connecting};
      }));
  }

  private async request(method: string, parameters?: Record<string, unknown>): Promise<void> {
    checked(await this.luna.request<LunaResult>(method, parameters));
  }

  startDiscovery(): Promise<void> { return this.request("adapter/startDiscovery"); }
  stopDiscovery(): Promise<void> { return this.request("adapter/cancelDiscovery"); }

  pair(address: string): Observable<PairingEvent> {
    return this.luna.subscription<PairingEvent>("adapter/pair", addressParameters(address))
      .pipe(timeout({ each: 60000 }), map(result => {
        checked(result);
        if (result.address !== undefined && (typeof result.address !== "string" ||
            result.address.toUpperCase() !== address.toUpperCase()))
          throw new Error("Pairing response addressed to another device");
        return result;
      }), takeWhile(result => result.request !== "endPairing", true), takeUntil(timer(60000)));
  }

  cancelPair(address: string): Promise<void> {
    return this.request("adapter/cancelPairing", addressParameters(address));
  }

  confirmPair(address: string, accept: boolean): Promise<void> {
    return this.request("adapter/supplyPasskeyConfirmation", { ...addressParameters(address), accept });
  }

  async supplyPin(address: string, pin: string): Promise<void> {
    if (!validPin(pin)) throw new Error("PIN must contain 1–16 printable ASCII characters");
    await this.request("adapter/supplyPinCode", { ...addressParameters(address), pin });
  }

  async supplyPasskey(address: string, passkey: string): Promise<void> {
    if (!validPasskey(passkey)) throw new Error("Passkey must contain six digits");
    await this.request("adapter/supplyPasskey", { ...addressParameters(address), passkey: Number(passkey) });
  }

  async connect(address: string, cancelled?: Observable<void>): Promise<void> {
    const operation = this.luna.subscription<LunaResult>("hid/connect", addressParameters(address))
      .pipe(timeout({ first: 20000 }), take(1));
    const result = await firstValueFrom(cancelled ? operation.pipe(takeUntil(cancelled)) : operation);
    checked(result);
  }

  disconnect(address: string): Promise<void> {
    return this.request("hid/disconnect", addressParameters(address));
  }

  forget(address: string): Promise<void> {
    return this.request("adapter/unpair", addressParameters(address));
  }
}

function isNativeInput(device: NativeInput): boolean {
  const isU16 = (value: number) => Number.isInteger(value) && value >= 0 && value <= 0xffff;
  const isField = (value: string) => typeof value === "string" && value.length < 128;
  return !!device && (device.bus === 3 || device.bus === 5) &&
    isU16(device.vendor) && isU16(device.product) && isU16(device.version) &&
    isField(device.name) && isField(device.unique) && isField(device.physical) &&
    typeof device.sysfs === "string" && device.sysfs.length < 512 &&
    typeof device.event === "string" && /^event[0-9]{1,26}$/.test(device.event) &&
    typeof device.joystick === "string" && /^(js[0-9]{1,29})?$/.test(device.joystick);
}

export type FeedbackLabRequest =
  {action:"start"} |
  {action:"read"|"stop";session:string} |
  {action:"disconnect";session:string;slot:number} |
  {action:"player";session:string;slot:number;player:number;confirmed:true} |
  {action:"pulse";session:string;slot:number;strong:number;weak:number;duration:number;confirmed:true};
export interface FeedbackLabPlayer {slot:number;connected:boolean;ledSupported:boolean;rumbleSupported:boolean;ledMask:number;rumbleActive:boolean;strong:number;weak:number;}
export interface FeedbackLabResponse {simulation:true;session?:string;players?:FeedbackLabPlayer[];}
