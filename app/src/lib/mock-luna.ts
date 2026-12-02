import { BehaviorSubject, Observable, Subscriber, map } from "rxjs";
import { TypeOfDevice, type Device } from "./interfaces/bluetooth-device.interface";
import {FeedbackSimulation} from "./feedback-simulation";
import type { LunaTransport, NativeInput, PairingEvent } from "./management";
import {parseDs3RecoveryRequest,type Ds3RecoveryPhase} from "../../../services/web-input/src/ds3-recovery-status";

export type MockScenario = "default" | "empty" | "four" | "pair-error" | "confirm" | "unavailable" | "usb" | "stale-cache" | "native-error" | "ds3-reconnect" | "mixed" | "enter-pin" | "enter-passkey" | "ds3-inactive" | "ds3-activation-error" | "ds3-no-input" | "ds3-legacy-usb" | "ds3-unbound" | "ds3-recovery-pilot" | "ds3-activation-pilot" | "xinput-inactive" | "feedback-lab" | "battery-monitor" | "hat-controller" | "ds3-helper";
export const mockScenarios: MockScenario[] = ["default", "empty", "four", "pair-error", "confirm", "unavailable", "usb", "stale-cache", "native-error", "ds3-reconnect", "mixed", "enter-pin", "enter-passkey", "ds3-inactive", "ds3-activation-error", "ds3-no-input", "ds3-legacy-usb", "ds3-unbound", "ds3-recovery-pilot", "ds3-activation-pilot", "xinput-inactive", "feedback-lab", "battery-monitor", "hat-controller", "ds3-helper"];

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
  private readonly sampleCounts = new Map<string, number>();
  private ds3Reconnected = false;
  private batteryReads=0;
  private activated = false;
  private ds3Phase:Ds3RecoveryPhase|"idle"="idle";
  private ds3Token="1234567890abcdef1234567890abcdef";
  private ds3Deadline=0;
  // Rooted Bluetooth DS3 helper (scripts/webos/gamepad-ds3-bt) simulation.
  private helperPads=[
    {instance:"0005:054C:0268.0002",address:"34:c7:31:17:34:65",player:1,led:true},
    {instance:"0005:054C:0268.000A",address:"34:c7:31:1c:22:3a",player:2,led:true},
    {instance:"0005:054C:0268.000E",address:"00:1b:fb:f3:dc:39",player:3,led:false}];
  private helperUnlinked:string[]=[];
  private helperLast:string|null=null;
  private ds3Bound=false;
  private ds3ActivationAttempted=false;
  private ds3Verifications=0;
  private captureSession?:{token:string;players:any[];reads:number};
  private captureSequence=0;
  private pilotLab?:{token:string;phase:"prepared"|"armed"|"observing"|"closed";feature:"rumble"|"led";player:number;deadline:number;until:number;attempted:boolean;ledMask:number};
  private feedbackLab?:{token:string;simulation:FeedbackSimulation;deadline:number};
  private xinputPrepared = false;
  private xinputQuiet = false;
  private readonly xinputInstance = "00000000-0000-0000-0000-000000000001:3:7:1:99";
  activationAttempts = 0;

  constructor(readonly scenario: MockScenario = "default", private readonly latency = 150) {
    const initial = scenario==="ds3-activation-pilot"?[device(7,"DualShock 3",true,true),device(8,"DualShock 3",true,true)]:scenario==="ds3-unbound"||scenario==="ds3-recovery-pilot"?[device(7,"DualShock 3",false,true)]:["empty", "usb", "stale-cache", "ds3-reconnect", "mixed", "ds3-inactive", "ds3-activation-error", "ds3-no-input", "ds3-legacy-usb", "xinput-inactive", "battery-monitor", "ds3-helper"].includes(scenario) ? [] : [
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
  simulateDs3Reconnect(): void {
    if (this.scenario === "ds3-reconnect") this.ds3Reconnected = true;
  }
  async simulateActivation(input: NativeInput, report: readonly number[]): Promise<void> {
    if (!["ds3-inactive", "ds3-activation-error", "ds3-no-input"].includes(this.scenario) ||
        input.bus !== 5 || input.vendor !== 0x054c || input.product !== 0x0268 ||
        !this.nativeInputs().some(candidate => JSON.stringify(candidate) === JSON.stringify(input)) ||
        report.join(",") !== "244,66,3,0,0") throw new Error("Unsupported simulation selection");
    ++this.activationAttempts;
    if (this.scenario === "ds3-activation-error") throw new Error("Simulated ambiguous activation result");
    this.activated = this.scenario !== "ds3-no-input";
  }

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
    if (this.scenario === "empty"||this.scenario==="ds3-unbound") return [];
    if(this.scenario==="ds3-helper")return this.helperPads.map((p,i)=>({bus:5,vendor:0x054c,product:0x0268,version:0x0100,name:"MTK HID",
      unique:p.address.split(":").reverse().join(":").toUpperCase(),physical:p.address.toUpperCase(),event:`event${6+i}`,joystick:`js${3+i}`,
      sysfs:`/devices/virtual/misc/uhid/${p.instance}/input/input${7+i}`}));
    if(this.scenario==="ds3-recovery-pilot")return this.ds3Bound?[{bus:5,vendor:0x054c,product:0x0268,version:0x0100,name:"MTK HID",
      unique:"07:00:00:00:00:02",physical:"02:00:00:00:00:07",event:"event6",joystick:"js3",sysfs:"/devices/virtual/misc/uhid/0005:054C:0268.0002/input/input8"}]:[];
    if(this.scenario==="ds3-activation-pilot")return [7,8].map((n,i)=>({bus:5,vendor:0x054c,product:0x0268,version:0x0100,name:"MTK HID",
      unique:`0${n}:00:00:00:00:02`,physical:`02:00:00:00:00:0${n}`,event:`event${6+i}`,joystick:`js${3+i}`,sysfs:`/devices/virtual/misc/uhid/0005:054C:0268.000${2+i}/input/input${8+i}`}));
    const usb: NativeInput = {
      bus: 3, vendor: 0x054c, product: 0x0268, version: 0x0111,
      name: "USB DualShock 3", unique: "", event: "event7", joystick: "js0",
      physical: "mock-usb", sysfs: "/devices/mock/usb7/input/input7"
    };
    if(this.scenario==="battery-monitor")return this.batteryReads>=3?[]:[usb];
    if (this.scenario === "usb" || this.scenario === "unavailable" || this.scenario === "ds3-legacy-usb") return [usb];
    if(this.scenario==="xinput-inactive")return [{...usb,vendor:0x045e,product:0x028e,version:0x0110,name:"Fixture XInput clone",event:"event23",joystick:"js3",sysfs:"/devices/mock/xpad/input/input23"}];
    if(this.scenario==="hat-controller")return [{...usb,bus:5,product:0x05c4,version:0x8001,name:"Fixture HAT DS4",unique:"02:00:00:00:00:11",event:"event21",joystick:"js1",sysfs:"/devices/mock/ds4/input/input21"}];
    if (this.scenario === "mixed") return [
      { ...usb, bus: 5, product: 0x05c4, name: "Fixture DS4", unique: "02:00:00:00:00:11", event: "event21", joystick: "js1", sysfs: "/devices/mock/ds4/input/input21" },
      { ...usb, bus: 5, product: 0x0ce6, name: "Fixture DualSense", unique: "02:00:00:00:00:12", event: "event22", joystick: "js2", sysfs: "/devices/mock/ds5/input/input22" },
      { ...usb, vendor: 0x045e, product: 0x028e, name: "Fixture XInput USB", event: "event23", joystick: "js3", sysfs: "/devices/mock/xpad/input/input23" },
      { ...usb, vendor: 0x057e, product: 0x2009, name: "Fixture Switch Pro", event: "event24", joystick: "js4", sysfs: "/devices/mock/switch/input/input24" }
    ];
    if (this.scenario === "ds3-reconnect") return this.ds3Reconnected ? [{
      ...usb, bus: 5, name: "Reconnected DualShock 3", unique: "02:00:00:00:00:07",
      event: "event17", joystick: "js7", physical: "mock-bt7", sysfs: "/devices/mock/bt7/input/input17"
    }] : [usb];
    if (["stale-cache", "ds3-inactive", "ds3-activation-error", "ds3-no-input"].includes(this.scenario)) return [{
      ...usb, bus: 5, name: "Legacy Bluetooth DualShock 3",
      unique: "02:00:00:00:00:09", event: "event8", joystick: "js1",
      physical: "mock-bt9", sysfs: "/devices/mock/bt9/input/input8"
    }];
    const connected = this.devices.value.filter(d => d.connectedProfiles.includes("hid"));
    const inputs = connected.map(d => ({
      ...usb, bus: 5, name: d.name, unique: d.address,
      product: d.name === "DualShock 3" ? 0x0268 : d.name === "Wireless Controller" ? 0x05c4 : 0x0ce6,
      physical: "mock-bt" + d.address.slice(-1), sysfs: "/devices/mock/bt" + d.address.slice(-1) + "/input/input" + (8 + Number(d.address.slice(-1))),
      event: "event" + (8 + Number(d.address.slice(-1))), joystick: "js" + Number(d.address.slice(-1))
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
    if(method==="feedback/pilotSimulation"){
      if(this.scenario!=="feedback-lab")return this.fail("Feedback simulation mode required",14);
      const now=Math.floor(performance.now());
      if(this.feedbackLab&&now>=this.feedbackLab.deadline)this.feedbackLab=undefined;
      if(this.feedbackLab)return this.fail("Close feedback group first");
      let lab=this.pilotLab;
      if(lab&&now>=lab.deadline){lab.phase="closed";lab.ledMask=1;lab.until=0;}
      const action=parameters.action;
      const issue=()=>("00000000000000000000000000000000"+(++this.captureSequence).toString(16)).slice(-32);
      let issued:Record<string,string>={};
      if(action==="prepare"){
        if(lab&&lab.phase!=="closed")return this.fail("Pilot already active");
        if(!((parameters.feature==="rumble"&&parameters.player===0)||(parameters.feature==="led"&&Number.isInteger(parameters.player)&&Number(parameters.player)>=1&&Number(parameters.player)<=4)))return this.fail("Invalid pilot action");
        lab={token:issue(),phase:"prepared",feature:parameters.feature as "rumble"|"led",player:Number(parameters.player),deadline:now+30000,until:0,attempted:false,ledMask:1};
        this.pilotLab=lab;issued={challenge:lab.token};
      }else{
        if(!lab||parameters.token!==lab.token)return this.fail("Invalid pilot token");
        if(action==="arm"&&lab.phase==="prepared"&&parameters.confirmed===true){
          lab.phase="armed";lab.token=issue();lab.deadline=Math.min(lab.deadline,now+5000);issued={session:lab.token};
        }else if(action==="fire"&&lab.phase==="armed"&&parameters.confirmed===true){
          if(lab.deadline-now<1000){lab.phase="closed";}else{
            lab.phase="observing";lab.attempted=true;
            if(lab.feature==="rumble")lab.until=now+500;else lab.ledMask=1<<(lab.player-1);
          }
        }else if(action==="cancel"){
          lab.phase="closed";lab.ledMask=1;lab.until=0;
        }else if(action!=="status"||lab.phase==="prepared")return this.fail("Invalid pilot command");
      }
      return {returnValue:true,simulation:true,physicalVerified:false,phase:lab.phase,attempted:lab.attempted,adapterAttempted:lab.attempted&&(lab.feature==="rumble"||lab.player!==1),result:0,cleanup:lab.phase==="closed"?0:null,quarantined:false,motorActive:lab.until>now,ledMask:lab.ledMask,...issued} as unknown as T;
    }
    if(method==="feedback/simulation"){
      if(this.pilotLab&&this.pilotLab.phase!=="closed"&&performance.now()<this.pilotLab.deadline)return this.fail("Close synthetic pilot first");
      if(this.scenario!=="feedback-lab")return this.fail("Feedback simulation mode required",14);
      const now=Math.floor(performance.now());
      if(this.feedbackLab&&now>=this.feedbackLab.deadline)this.feedbackLab=undefined;
      if(parameters.action==="start"){
        if(this.feedbackLab)return this.fail("Feedback session already running");
        const token=("00000000000000000000000000000000"+(++this.captureSequence).toString(16)).slice(-32);
        this.feedbackLab={token,deadline:now+5000,simulation:new FeedbackSimulation([1,2,3,4].map(i=>({id:String(i),name:"Fixture "+i,playerLeds:i<=2,rumble:i<=3})))};
        return {returnValue:true,simulation:true,session:token} as unknown as T;
      }
      const lab=this.feedbackLab;
      if(!lab||parameters.session!==lab.token)return this.fail("Invalid feedback session");
      if(parameters.action==="stop"){this.feedbackLab=undefined;return {returnValue:true,simulation:true} as unknown as T;}
      lab.deadline=now+5000;lab.simulation.tick(now);
      try{
        const id=String(parameters.slot);
        if(parameters.action==="player"&&parameters.confirmed===true)lab.simulation.setPlayer(id,Number(parameters.player));
        else if(parameters.action==="pulse"&&parameters.confirmed===true)lab.simulation.pulse(id,Number(parameters.strong),Number(parameters.weak),Number(parameters.duration),now);
        else if(parameters.action==="disconnect")lab.simulation.setConnected(id,false);
        else if(parameters.action!=="read")return this.fail("Invalid feedback command");
      }catch(_){return this.fail("Feedback command rejected");}
      const players=lab.simulation.snapshot().map((p,i)=>({slot:i+1,connected:p.connected,ledSupported:i<2,rumbleSupported:i<3,ledMask:p.player?1<<(p.player-1):0,rumbleActive:!!p.until,strong:Math.round(p.low*65535/100),weak:Math.round(p.high*65535/100)}));
      return {returnValue:true,simulation:true,players} as unknown as T;
    }
    if(method==="capture/start"){
      if(this.captureSession||!Array.isArray(parameters.players)||!parameters.players.length||parameters.players.length>4)return this.fail("Invalid capture selection");
      const token=("00000000000000000000000000000000"+(++this.captureSequence).toString(16)).slice(-32);
      this.captureSession={token,players:parameters.players,reads:0};
      return {returnValue:true,session:token} as unknown as T;
    }
    if(method==="capture/read"||method==="capture/stop"){
      const session=this.captureSession;
      if(!session||parameters.session!==session.token)return this.fail("Invalid capture session");
      if(method==="capture/stop"){this.captureSession=undefined;return {returnValue:true} as unknown as T;}
      const n=++session.reads;
      const players=await Promise.all(session.players.map(async(p)=>{
        const state=await this.request<import("./input-state").InputSnapshot>("input/snapshot",p.input);
        return {slot:p.slot,status:"ready",frames:4*n,changedFrames:2*n,buttonTransitions:2*n,lost:0,saturated:false,
          state:{...state,buttons:state.buttons.map(b=>({...b,pressed:false}))},
          buttonEdges:state.buttons.map((b,i)=>[b.code,i===0?n:0,i===0?n:0])};
      }));
      return {returnValue:true,players} as unknown as T;
    }
    if(method==="input/capture"){
      if(!Array.isArray(parameters.players)||parameters.players.length<1||parameters.players.length>4)return this.fail("Invalid capture selection");
      const players=await Promise.all(parameters.players.map(async(p)=>({slot:p.slot,status:"ready",frames:4,changedFrames:2,buttonTransitions:2,lost:0,saturated:false,
        state:await this.request("input/snapshot",p.input)})));
      return {returnValue:true,players} as unknown as T;
    }
    if(method==="broker/status"){
      if(this.scenario==="native-error")return this.fail("Native inventory unavailable",3);
      if(this.scenario==="empty")return {returnValue:true,mode:"absent"} as unknown as T;
      return {returnValue:true,mode:this.scenario==="feedback-lab"?"feedback-simulation":this.scenario==="usb"?"passive":"recovery",protocolVersion:2,remainingMs:120000} as unknown as T;
    }
    if(method==="ds3/helperStatus"){
      if(this.scenario!=="ds3-helper")return {returnValue:true,installed:false,running:false,tvAddress:null,controllers:[],unlinked:[],usb:[],lastRequest:null} as unknown as T;
      return {returnValue:true,installed:true,running:true,tvAddress:"20:3d:bd:95:ea:25",
        controllers:this.helperPads.map(p=>({...p,state:"ready"})),unlinked:this.helperUnlinked.slice(),
        usb:[{controller:"34:c7:31:1c:22:3a",result:"paired"},{controller:"34:c7:31:17:34:65",result:"already-paired"}],
        lastRequest:this.helperLast} as unknown as T;
    }
    if(method==="ds3/helperLink"){
      if(this.scenario!=="ds3-helper")return this.fail("DS3 helper is not running",3);
      const action=parameters.action,address=String(parameters.address);
      if(action==="unlink"){
        this.helperPads=this.helperPads.filter(p=>p.address!==address);
        if(!this.helperUnlinked.includes(address))this.helperUnlinked.push(address);
      }else if(action==="relink"){
        this.helperUnlinked=this.helperUnlinked.filter(a=>a!==address);
        // The pad returns once its owner presses PS; simulate that at once.
        const used=this.helperPads.map(p=>p.player);
        const player=[1,2,3,4,5,6,7].find(n=>!used.includes(n))||1;
        this.helperPads.push({instance:"0005:054C:0268.00"+(16+player).toString(16).toUpperCase(),address,player,led:true});
      }else return this.fail("Invalid DS3 helper request");
      this.helperLast=action+" "+address;
      return {returnValue:true,queued:true,action,address} as unknown as T;
    }
    if(method==="ds3/recoveryStatus"){
      if(this.scenario==="native-error"||this.scenario==="empty")return this.fail("Native inventory unavailable",3);
      if(this.scenario==="ds3-activation-pilot")return {returnValue:true,writeEnabled:false,
        ...(this.ds3Phase==="idle"?{recoveryAvailable:true,activationTarget:"0005:054C:0268.0003"}:{}),
        candidates:[{instance:"0005:054C:0268.0002",address:"02:00:00:00:00:07",driver:"generic"},
          {instance:"0005:054C:0268.0003",address:"02:00:00:00:00:08",driver:"generic"}]} as unknown as T;
      return {returnValue:true,writeEnabled:false,...(this.scenario==="ds3-recovery-pilot"&&this.ds3Phase==="idle"?{recoveryAvailable:true}:{}),
        candidates:this.scenario==="ds3-unbound"||this.scenario==="ds3-recovery-pilot"?
        [{instance:"0005:054C:0268.0002",address:"02:00:00:00:00:07",driver:this.ds3Bound?"generic":"unbound"}]:[]} as unknown as T;
    }
    if(method==="ds3/recovery"){
      const request=parseDs3RecoveryRequest(parameters);
      const activationOnly=this.scenario==="ds3-activation-pilot";
      if((this.scenario!=="ds3-recovery-pilot"&&!activationOnly)||!request)return this.fail("DS3 recovery session or operation unavailable",14);
      if(request.action==="prepare"&&this.ds3Phase==="idle"&&request.address===(activationOnly?"02:00:00:00:00:08":"02:00:00:00:00:07")&&request.instance===(activationOnly?"0005:054C:0268.0003":"0005:054C:0268.0002")){
        this.ds3Phase="prepared";this.ds3Deadline=Date.now()+30000;
      }else if(request.action!=="prepare"&&request.token===this.ds3Token){
        if(request.action==="confirm"&&this.ds3Phase==="prepared"){
          if(Date.now()>this.ds3Deadline)this.ds3Phase="changed";
          else{if(!activationOnly)this.ds3Bound=true;this.ds3ActivationAttempted=true;this.ds3Phase="await-input";this.ds3Deadline=Date.now()+30000;}
        }else if(request.action==="verify"&&this.ds3Phase==="await-input"){
          if(Date.now()>this.ds3Deadline)this.ds3Phase="input-unverified";
          else if(++this.ds3Verifications>=2)this.ds3Phase="ready";
        }else if(request.action==="cancel"&&(this.ds3Phase==="prepared"||this.ds3Phase==="await-input"))this.ds3Phase="cancelled";
        else return this.fail("DS3 recovery session or operation unavailable",14);
      }else return this.fail("DS3 recovery session or operation unavailable",14);
      return {returnValue:true,phase:this.ds3Phase,token:this.ds3Token,bindAttempted:this.ds3Bound,
        activationAttempted:this.ds3ActivationAttempted,physicalVerified:this.ds3Phase==="ready",...(activationOnly?{activationOnly:true}:{})} as unknown as T;
    }
    if (method === "input/snapshot" || method === "ds3/inspect" || method === "input/capabilities" || method === "input/observe" || method === "input/motion" || method === "input/touch" || method === "xinput/inspect" || method === "xinput/initialize") {
      const input = this.nativeInputs().find(d => d.event === parameters.event &&
        d.bus === parameters.bus && d.vendor === parameters.vendor && d.product === parameters.product &&
        d.version === parameters.version && d.name === parameters.name && d.unique === parameters.unique &&
        d.physical === parameters.physical && d.sysfs === parameters.sysfs);
      if (!input || this.scenario === "native-error") return this.fail("Controller no longer available", 5);
      if(method==="input/motion"||method==="input/touch"){
        if(input.vendor!==0x054c||input.product!==0x0ce6)return this.fail("Unsupported controller capabilities",14);
        const counts={returnValue:true,frames:8,changedFrames:3,lost:0,resyncs:0};
        return (method==="input/motion"?
          {...counts,kind:"motion",state:{axes:[0,1,2,3,4,5].map(code=>({code,value:code===2?8192:code*100,minimum:-32768,maximum:32767,resolution:8192}))}}:
          {...counts,kind:"touch",state:{xmin:0,xmax:1919,ymin:0,ymax:1079,clicked:false,contacts:[{slot:0,active:true,x:480,y:270},{slot:1,active:true,x:1440,y:810}]}}) as unknown as T;
      }
      if(method==="xinput/inspect"){
        if(this.scenario!=="xinput-inactive")return this.fail("Unsupported controller capabilities",14);
        this.xinputPrepared=!this.activated;this.xinputQuiet=false;
        return {returnValue:true,instance:this.xinputInstance,attempted:this.activated} as unknown as T;
      }
      if(method==="xinput/initialize"){
        if(this.scenario!=="xinput-inactive"||!this.xinputPrepared||!this.xinputQuiet||
          parameters.instance!==this.xinputInstance||parameters.confirmed!==true||parameters.baselineActuated!==true)
          return this.fail("Fresh XInput inspection and quiet observation required",7);
        this.xinputPrepared=false;this.xinputQuiet=false;
        this.activated=true;++this.activationAttempts;
        return {returnValue:true,status:"transferred"} as unknown as T;
      }
      if (method === "input/capabilities") {
        const battery = input.bus === 5 || input.vendor === 0x054c;
        const sample=this.scenario==="battery-monitor"?++this.batteryReads:0;
        return { returnValue: true, batteryPresent: battery,
          capacity: battery ? (sample===1?15:sample===2?8:input.bus === 3 ? 67 : 84) : null,
          charge: battery ? (sample===2?"discharging":input.bus === 3 ? "charging" : "discharging") : "unknown",
          ledCount: input.vendor === 0x054c ? (input.product===0x0ce6||input.product===0x0df2?6:input.product === 0x0268||input.product===0x05c4||input.product===0x09cc?4:0) : 0,
          ...(input.vendor===0x054c&&input.product===0x0268?{playerLedMask:2}:{}),
          ...(input.vendor===0x054c&&(input.product===0x05c4||input.product===0x09cc)?{lightbar:{red:32,green:64,blue:128,enabled:true}}:{}),
          ...(input.vendor===0x054c&&input.product===0x0ce6?{auxiliary:{accelerometer:true,gyroscope:true,touchpad:"separate"}}:{}),
          ...(input.vendor===0x054c&&input.product===0x05c4?{auxiliary:{touchpad:"integrated"}}:{}),
          ...(input.vendor===0x054c&&input.product===0x0ce6?{playstationVersions:{firmware:"0x00010203",hardware:"0x00000004"}}:{}),
          ...(input.vendor===0x054c&&(input.product===0x0ce6||input.product===0x0df2)?{dualsenseLeds:{lightbar:{red:16,green:32,blue:128,brightness:192},playerMask:4}}:{}),
          rumble: input.bus === 5 ? "advertised" : "unknown",
          effectSlots: input.bus === 5 ? 16 : null,
          writeEnabled: false } as unknown as T;
      }
      if (method === "ds3/inspect") {
        if (input.bus !== 3 || input.vendor !== 0x054c || input.product !== 0x0268)
          return this.fail("Unsupported USB controller");
        return { returnValue: true, controllerAddress: "02:00:00:00:00:07",
          previousHost: this.scenario === "ds3-reconnect" ? "02:00:00:00:FF:FF" : "02:00:00:00:FF:01",
          writeEnabled: false } as unknown as T;
      }
      const key = input.unique || input.event;
      const count = this.sampleCounts.get(key) || 0;
      this.sampleCounts.set(key, count + 1);
      const phase = ["ds3-inactive", "ds3-activation-error", "ds3-no-input", "xinput-inactive"].includes(this.scenario) &&
        !this.activated ? 0 : count % 4;
      const state = { returnValue: true,
        buttons: [{ code: 0x130, pressed: phase === 1 }, { code: 0x131, pressed: phase === 2 }],
        axes: [0, 1, 3, 4].map(code => ({
          code, value: phase === 1 && code === 0 ? 255 : phase === 2 && code === 1 ? 0 : 128,
          minimum: 0, maximum: 255, flat: 0
        }))
      };
      if (this.scenario === "mixed" && input.product === 0x05c4) {
        state.buttons.push(...[307,308,310,311,314,315,317,318,544,545,546,547]
          .map(code=>({code,pressed:false})));
      }
      if(this.scenario==="hat-controller"){
        state.buttons=[304,305,307,308,310,311,312,313,314,315,316,317,318].map(code=>({code,pressed:false}));
        state.axes=[0,1,2,3,4,5,16,17].map(code=>({code,value:code<16?(code===2||code===5?0:128):code===16?-1:1,minimum:code<16?0:-1,maximum:code<16?255:1,flat:0}));
      }
      if (this.scenario === "ds3-legacy-usb"||this.scenario === "ds3-recovery-pilot"||this.scenario==="ds3-activation-pilot") {
        const bluetooth=this.scenario!=="ds3-legacy-usb";
        state.buttons=Array.from({length:16},(_,i)=>({code:288+i,pressed:i===14&&phase===1}));
        state.axes=[0,1,2,5,...Array.from({length:bluetooth?24:23},(_,i)=>40+i)].map(code=>({
          code,minimum:0,maximum:!bluetooth&&code>=59?1023:255,flat:bluetooth?15:0,
          value:code===2&&phase===1?255:code<6?128:0
        }));
      }
      if (method === "input/observe") {
        if(this.scenario==="xinput-inactive"&&!this.activated){
          if(this.xinputPrepared)this.xinputQuiet=true;
          state.buttons=state.buttons.map(button=>({...button,pressed:false}));
          state.axes=state.axes.map(axis=>({...axis,value:128}));
          return {returnValue:true,frames:0,changedFrames:0,buttonTransitions:0,lost:0,state} as unknown as T;
        }
        // A short press and release between snapshots, ending neutral.
        state.buttons = state.buttons.map(button => ({ ...button, pressed: false }));
        return { returnValue: true, frames: 2, changedFrames: 2, buttonTransitions: 2, lost: 0, state } as unknown as T;
      }
      return state as unknown as T;
    }
    if (method === "input/list") {
      if (this.scenario === "native-error") return this.fail("Native inventory unavailable", 3);
      return { returnValue: true, devices: this.nativeInputs() } as unknown as T;
    }
    if (this.scenario === "unavailable") return this.fail("Bluetooth adapter unavailable");
    const address = String(parameters.address || "");
    switch (method) {
      case "adapter/getStatus":
        return { returnValue: true, adapters: [{ adapterAddress: "02:00:00:00:FF:FF", powered: true }] } as unknown as T;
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
      case "adapter/supplyPinCode":
      case "adapter/supplyPasskey":
        if (!this.pendingPair || this.pendingPair.address !== address) return this.fail("No active pairing");
        if (method === "adapter/supplyPinCode" && this.scenario === "enter-pin") this.finishPair(parameters.pin === "0123");
        else if (method === "adapter/supplyPasskey" && this.scenario === "enter-passkey") this.finishPair(parameters.passkey === 12345);
        else return this.fail("Unexpected pairing code type");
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
            else if (this.scenario === "enter-pin") pair.subscriber.next({ returnValue: true, request: "enterPinCode" });
            else if (this.scenario === "enter-passkey") pair.subscriber.next({ returnValue: true, request: "enterPasskey" });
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
