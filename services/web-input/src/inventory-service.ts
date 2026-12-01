import {parseAuxiliaryObservation} from "./auxiliary-observation";
import {parseDs3RecoveryStatus,parseDs3RecoveryRequest,parseDs3RecoveryResult,ds3RecoveryArguments} from "./ds3-recovery-status";
import {nextCaptureHistory,validCaptureCounts,type CaptureHistory,type ButtonEdges} from "./capture-history";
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
function validAuxiliary(value:unknown):boolean {
  if(!value||typeof value!=="object"||Array.isArray(value))return false;
  const c=value as Record<string,unknown>,keys=Object.keys(c);
  return keys.length>0&&keys.every(k=>k==="touchpad"?(c[k]==="integrated"||c[k]==="separate"):(k==="accelerometer"||k==="gyroscope")&&c[k]===true)&&
    (c.touchpad!=="integrated"||(!c.accelerometer&&!c.gyroscope));
}
function validPlaystationVersions(value:unknown):boolean {
  if(!value||typeof value!=="object"||Array.isArray(value))return false;
  const c=value as Record<string,unknown>,keys=Object.keys(c);
  return keys.length>0&&keys.every(k=>(k==="firmware"||k==="hardware")&&typeof c[k]==="string"&&/^0x[0-9a-f]{8}$/.test(c[k] as string));
}
function validLightbar(value:unknown):boolean {
  if(!value||typeof value!=="object"||Array.isArray(value))return false;
  const c=value as Record<string,unknown>;
  return Object.keys(c).length===4&&[c.red,c.green,c.blue].every(n=>isU16(n)&&n<=255)&&typeof c.enabled==="boolean";
}
function validDualsenseLeds(value:unknown,count:unknown):boolean {
  if(!value||typeof value!=="object"||Array.isArray(value)||!isU16(count))return false;
  const c=value as Record<string,unknown>,keys=Object.keys(c);
  if(!keys.length||keys.some(k=>k!=="lightbar"&&k!=="playerMask"))return false;
  let required=0;
  if(c.lightbar!==undefined){
    if(!c.lightbar||typeof c.lightbar!=="object"||Array.isArray(c.lightbar))return false;
    const rgb=c.lightbar as Record<string,unknown>;
    if(Object.keys(rgb).length!==4||![rgb.red,rgb.green,rgb.blue,rgb.brightness].every(n=>isU16(n)&&n<=255))return false;
    required++;
  }
  if(c.playerMask!==undefined){if(!isU16(c.playerMask)||c.playerMask>31)return false;required+=5;}
  return required>0&&count>=required;
}
const isField = (value: unknown, limit = 128): value is string =>
  typeof value === "string" && value.indexOf("\0") < 0 && Buffer.byteLength(value, "utf8") < limit;
const isInstance = (value: unknown): value is string => typeof value === "string" &&
  /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}:[0-9]{1,3}:[0-9]{1,3}:[0-9]{1,20}:[0-9]{1,20}$/.test(value);
const isXInput = (args: string[]) => args[2] === "3" && args[3] === "1118" && args[4] === "654" && args[5] === "272";
const consentLifetime = 60000;
const baselineLifetime = 5000;
const u32=(n:unknown):n is number=>typeof n==="number"&&isFinite(n)&&Math.floor(n)===n&&n>=0&&n<=4294967295;

// Native output is untrusted at the IPC boundary. Normalize every
// returned record instead of forwarding arbitrary helper fields.
function cleanInventory(value:unknown):Record<string,unknown>[]|undefined{
  if(!Array.isArray(value)||value.length>64)return;
  const clean=[];
  for(const d of value){
    if(!d||typeof d!=="object"||Array.isArray(d)||(d.bus!==3&&d.bus!==5)||
       !isU16(d.vendor)||!isU16(d.product)||!isU16(d.version)||
       !isField(d.name)||!isField(d.unique)||!isField(d.physical)||!isField(d.sysfs,512)||
       typeof d.event!=="string"||!/^event[0-9]{1,26}$/.test(d.event)||
       typeof d.joystick!=="string"||!/^(js[0-9]{1,29})?$/.test(d.joystick))return;
    clean.push({bus:d.bus,vendor:d.vendor,product:d.product,version:d.version,name:d.name,unique:d.unique,physical:d.physical,sysfs:d.sysfs,event:d.event,joystick:d.joystick});
  }
  return clean;
}
type CleanState={returnValue:true;buttons:{code:number;pressed:boolean}[];axes:{code:number;value:number;minimum:number;maximum:number;flat:number}[]};
type CapturePlayer={slot:number;status:string;frames:number;changedFrames:number;buttonTransitions:number;lost:number;saturated:boolean;state:CleanState|null;buttonEdges?:ButtonEdges[]};
function cleanState(value:unknown,compact=false):CleanState|undefined{
  if(!value||typeof value!=="object"||Array.isArray(value))return;
  const s=value as Record<string,unknown>;
  if((!compact&&s.returnValue!==true)||!Array.isArray(s.buttons)||s.buttons.length>36||!Array.isArray(s.axes)||s.axes.length>64)return;
  const buttons=[],axes=[];let last=-1;
  for(const raw of s.buttons){
    if(compact&&(!Array.isArray(raw)||raw.length!==2||(raw[1]!==0&&raw[1]!==1)))return;
    const b=compact?{code:raw[0],pressed:raw[1]===1}:raw;
    if(!b||!isU16(b.code)||!((b.code>=0x120&&b.code<=0x13f)||(b.code>=0x220&&b.code<=0x223))||b.code<=last||typeof b.pressed!=="boolean")return;
    last=b.code;buttons.push({code:b.code,pressed:b.pressed});
  }
  last=-1;
  const i32=(n:unknown):n is number=>typeof n==="number"&&isFinite(n)&&Math.floor(n)===n&&n>=-2147483648&&n<=2147483647;
  for(const raw of s.axes){
    if(compact&&(!Array.isArray(raw)||raw.length!==5))return;
    const a=compact?{code:raw[0],value:raw[1],minimum:raw[2],maximum:raw[3],flat:raw[4]}:raw;
    if(!a||!isU16(a.code)||a.code>63||a.code<=last||!i32(a.minimum)||!i32(a.maximum)||!i32(a.value)||!i32(a.flat)||a.minimum>=a.maximum||a.flat<0)return;
    last=a.code;axes.push({code:a.code,value:a.value,minimum:a.minimum,maximum:a.maximum,flat:a.flat});
  }
  return {returnValue:true,buttons,axes};
}
function capturePlayers(value:unknown,slots:number[],compact=false):CapturePlayer[]|undefined{
  if(!Array.isArray(value)||value.length!==slots.length)return;
  const seen:number[]=[];
  const clean:CapturePlayer[]=[];
  for(const p of value){
    if(!p||typeof p!=="object"||slots.indexOf(p.slot)<0||seen.indexOf(p.slot)>=0||
      ["ready","lost","disconnected"].indexOf(p.status)<0||!u32(p.frames)||!u32(p.changedFrames)||
      !u32(p.buttonTransitions)||!u32(p.lost)||p.changedFrames>p.frames||p.buttonTransitions>p.changedFrames*36||typeof p.saturated!=="boolean"||(p.status==="lost"&&!p.lost))return;
    const state=p.status==="ready"?cleanState(p.state,compact):null;
    if(p.status==="ready"?!state:p.state!==null)return;
    const row:CapturePlayer={slot:p.slot,status:p.status,frames:p.frames,changedFrames:p.changedFrames,buttonTransitions:p.buttonTransitions,lost:p.lost,saturated:p.saturated,state:state||null};
    if(p.buttonEdges!==undefined)row.buttonEdges=p.buttonEdges;
    if(!validCaptureCounts(row))return;
    if(row.buttonEdges)row.buttonEdges=row.buttonEdges.map(e=>[e[0],e[1],e[2]]);
    seen.push(p.slot);clean.push(row);
  }
  return clean;
}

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
  let sharedInventory:InventoryMessage[]|undefined;
  const maxInventoryWaiters=8;
  // Only one pending selection. A service restart invalidates consent;
  // the native tmpfs ledger independently prevents duplicate transfers.
  let pending: { selection:string; instance:string; issued:number; baselineAt:number|undefined } | undefined;
  let captureSession:{token:string;slots:number[];compact:boolean;readable:boolean;history:CaptureHistory[]}|undefined;
  let feedbackToken:string|undefined;
  let pilot:{token:string;phase:string}|undefined;
  service.register("health", message => {
    message.respond({ returnValue: true, apiVersion: 16, readOnly: false, xinputInitialization: true });
  });

  service.register("broker/status", message=>{
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"Broker status caller not authorized"});return;}
    const payload=message.payload||{};
    if(message.isSubscription||typeof payload!=="object"||Array.isArray(payload)||Object.keys(payload).some(key=>key!=="subscribe"||payload[key]!==false)){
      message.respond({returnValue:false,errorCode:1,errorText:"Unexpected broker status parameters"});return;
    }
    invoke(message,done=>sample(["--status"],done),"broker-status");
  });

  service.register("ds3/recoveryStatus", message=>{
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"DS3 diagnostic caller not authorized"});return;}
    const payload=message.payload||{};
    if(message.isSubscription||typeof payload!=="object"||Array.isArray(payload)||Object.keys(payload).some(key=>key!=="subscribe"||payload[key]!==false)){
      message.respond({returnValue:false,errorCode:1,errorText:"Unexpected DS3 diagnostic parameters"});return;
    }
    pending=undefined;
    invoke(message,done=>sample(["--ds3-bt-scan"],done),"ds3-recovery-status");
  });

  service.register("ds3/recovery", message=>{
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"DS3 recovery caller not authorized"});return;}
    const request=!message.isSubscription&&parseDs3RecoveryRequest(message.payload);
    if(!request){message.respond({returnValue:false,errorCode:1,errorText:"Invalid DS3 recovery request"});return;}
    pending=undefined;
    invoke(message,done=>sample(ds3RecoveryArguments(request),done),"ds3-recovery");
  });

  function invoke(message: InventoryMessage, operation: RunInventory, mode: "inventory" | "snapshot" | "ds3" | "ds3-recovery-status" | "ds3-recovery" | "capabilities" | "observe" | "motion" | "touch" | "xinput-inspect" | "xinput-activate" | "broker-status" | "capture" | "capture-start" | "capture-stop" | "feedback-start" | "feedback-read" | "feedback-stop" | "pilot", accepted?: (result: Record<string,unknown>)=>void, slots:number[]=[]): void {
    if (busy) {
      if(mode==="inventory"&&sharedInventory&&sharedInventory.length<maxInventoryWaiters){sharedInventory.push(message);return;}
      message.respond({ returnValue: false, errorCode: 2, errorText: "Inventory already running" });
      return;
    }
    busy = true;
    const current=(mode==="capture"||mode==="capture-stop")&&message.payload?.session===captureSession?.token?captureSession:undefined;
    function invalidateCapture(gone=false){
      if(current&&captureSession===current){
        if(gone)captureSession=undefined;
        else{current.readable=false;current.history=[];}
      }
    }
    const waiters=[message];
    if(mode==="inventory")sharedInventory=waiters;
    // Each caller has passed authorization and exact payload validation.
    // Share only the same in-flight inventory operation, never cached data
    // or an observation used for native recovery consent.
    function respond(response:Record<string,unknown>){
      for(const waiter of waiters){
        try{waiter.respond(response);}catch(_){/* cancelled LS2 recipient */}
      }
    }
    let completed = false;
    function finish(error: Error | null, output: string) {
      if (completed) return;
      completed = true;
      busy = false;
      sharedInventory=undefined;
      if (error) {
        invalidateCapture();
        respond({ returnValue: false, errorCode: 3, errorText: "Native inventory unavailable" });
        return;
      }
      let result: Record<string, unknown>;
      try {
        result = JSON.parse(output);
        if (mode !== "inventory" && result && result.returnValue === false &&
            isU16(result.errorCode) && result.errorCode >= 11 && result.errorCode <= 15 &&
            typeof result.errorText === "string" && result.errorText.length <= 128) {
          invalidateCapture(result.errorCode===12);
          respond({ returnValue: false, errorCode: result.errorCode, errorText: result.errorText });
          return;
        }
        if (!result || result.returnValue !== true) throw new Error("Invalid native result");
        if(mode==="inventory"){
          const devices=cleanInventory(result.devices);
          if(!devices)throw Error("Invalid inventory result");
          respond({returnValue:true,devices});return;
        }
        if(mode==="ds3-recovery-status"){
          const clean=parseDs3RecoveryStatus(result);
          if(!clean)throw Error("Invalid DS3 recovery status");
          respond({returnValue:true,...clean});return;
        }
        if(mode==="ds3-recovery"){
          const request=parseDs3RecoveryRequest(message.payload);
          const clean=request&&parseDs3RecoveryResult(result,request);
          if(!clean)throw Error("Invalid DS3 recovery result");
          respond({returnValue:true,...clean});return;
        }
        if(mode==="snapshot"){
          const state=cleanState(result);
          if(!state)throw Error("Invalid snapshot result");
          respond(state);return;
        }
        if(mode==="motion"||mode==="touch"){
          const observation=parseAuxiliaryObservation(result,mode);
          if(!observation)throw Error("Invalid auxiliary observation");
          respond({returnValue:true,...observation});return;
        }
        if(mode==="observe"){
          const state=cleanState(result.state);
          if(!state||!isU16(result.frames)||result.frames>1024||!isU16(result.changedFrames)||
             result.changedFrames>result.frames||!isU16(result.buttonTransitions)||result.buttonTransitions>result.changedFrames*36||
             !isU16(result.lost)||result.lost>1024)throw Error("Invalid observation result");
          const observation={returnValue:true,frames:result.frames,changedFrames:result.changedFrames,buttonTransitions:result.buttonTransitions,lost:result.lost,state};
          if(accepted)accepted(observation);
          respond(observation);return;
        }
        if(mode==="pilot"){
          const action=message.payload?.action,phase=result.phase;
          const validPhase=action==="prepare"?phase==="prepared":action==="arm"?phase==="armed":action==="fire"?phase==="observing"||phase==="closed":action==="cancel"?phase==="closed":phase==="armed"||phase==="observing"||phase==="closed";
          if(result.simulation!==true||result.physicalVerified!==false||!validPhase||typeof result.attempted!=="boolean"||typeof result.adapterAttempted!=="boolean"||
             (result.adapterAttempted&&!result.attempted)||!isU16(result.result)||result.result>6||
             (phase==="closed"?(!isU16(result.cleanup)||result.cleanup>6):result.cleanup!==null)||
             typeof result.quarantined!=="boolean"||typeof result.motorActive!=="boolean"||!isU16(result.ledMask)||result.ledMask>15||
             ((phase==="prepared"||phase==="armed")&&(result.attempted||result.motorActive||result.adapterAttempted))||
             (phase==="closed"&&result.motorActive))throw Error("Invalid synthetic pilot state");
          const key=action==="prepare"?"challenge":action==="arm"?"session":undefined;
          const issued=key?result[key]:undefined;
          if(key&&(typeof issued!=="string"||!/^[0-9a-f]{32}$/.test(issued)||(pilot&&pilot.token===issued)))throw Error("Invalid pilot token");
          if((key!=="challenge"&&result.challenge!==undefined)||(key!=="session"&&result.session!==undefined))throw Error("Unexpected pilot token");
          if(key)pilot={token:issued as string,phase:phase as string};
          else if(pilot)pilot.phase=phase as string;
          respond({returnValue:true,simulation:true,physicalVerified:false,phase,attempted:result.attempted,adapterAttempted:result.adapterAttempted,result:result.result,cleanup:result.cleanup,quarantined:result.quarantined,motorActive:result.motorActive,ledMask:result.ledMask,...(key?{[key]:issued}:{})});return;
        }
        if(mode.indexOf("feedback-")===0){
          if(result.simulation!==true)throw Error("Expected simulation-only response");
          if(mode==="feedback-start"){
            if(typeof result.session!=="string"||!/^[0-9a-f]{32}$/.test(result.session))throw Error("Invalid feedback session");
            feedbackToken=result.session;respond({returnValue:true,simulation:true,session:result.session});return;
          }
          if(mode==="feedback-stop"){
            feedbackToken=undefined;respond({returnValue:true,simulation:true});return;
          }
          if(!Array.isArray(result.players)||result.players.length!==4)throw Error("Invalid feedback players");
          const players=result.players.map((p,i)=>{
            if(!p||p.slot!==i+1||typeof p.connected!=="boolean"||p.ledSupported!==(i<2)||p.rumbleSupported!==(i<3)||!isU16(p.ledMask)||p.ledMask>15||typeof p.rumbleActive!=="boolean"||!isU16(p.strong)||!isU16(p.weak)||
              ((!p.connected||!p.ledSupported)&&p.ledMask!==0)||((!p.connected||!p.rumbleSupported)&&p.rumbleActive)||(!p.rumbleActive&&(p.strong!==0||p.weak!==0))||(p.rumbleActive&&!p.strong&&!p.weak))throw Error("Invalid feedback state");
            return {slot:p.slot,connected:p.connected,ledSupported:p.ledSupported,rumbleSupported:p.rumbleSupported,ledMask:p.ledMask,rumbleActive:p.rumbleActive,strong:p.strong,weak:p.weak};
          });
          respond({returnValue:true,simulation:true,players});return;
        }
        if(mode==="capture"){
          const compact=message.payload?.session!==undefined&&captureSession?.compact===true;
          if(compact?result.encoding!=="compact-v1":result.encoding!==undefined)throw Error("Invalid capture encoding");
          const players=capturePlayers(result.players,slots,compact);
          if(!players)throw new Error("Invalid capture result");
          if(current)current.history=nextCaptureHistory(current.history,players);
          respond({returnValue:true,players});return;
        }
        if(mode==="capture-start"){
          if(typeof result.session!=="string"||!/^[0-9a-f]{32}$/.test(result.session))throw Error("Invalid capture session");
          if(result.encoding!==undefined&&result.encoding!=="compact-v1")throw Error("Invalid capture encoding");
          captureSession={token:result.session,slots:slots.slice(),compact:result.encoding==="compact-v1",readable:true,history:[]};
          respond({returnValue:true,session:result.session});return;
        }
        if(mode==="capture-stop"){
          captureSession=undefined;respond({returnValue:true});return;
        }
        const address = (value: unknown) => typeof value === "string" && /^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(value);
        if (mode === "broker-status" ? (result.mode!=="absent" && ((result.mode!=="passive"&&result.mode!=="recovery"&&result.mode!=="feedback-simulation"&&result.mode!=="ds3-recovery")||result.protocolVersion!==2||typeof result.remainingMs!=="number"||!isFinite(result.remainingMs)||Math.floor(result.remainingMs)!==result.remainingMs||result.remainingMs<1||result.remainingMs>180000)) :
            mode === "xinput-inspect" ? !isInstance(result.instance) || typeof result.attempted !== "boolean" :
            mode === "xinput-activate" ? typeof result.status !== "string" ||
            ["transferred","already-attempted","uncertain"].indexOf(result.status)<0 :
            mode === "ds3" ?
            !address(result.controllerAddress) || result.controllerAddress === "00:00:00:00:00:00" ||
            result.controllerAddress === "FF:FF:FF:FF:FF:FF" ||
            !address(result.previousHost) || result.writeEnabled !== false : mode === "capabilities" ?
            typeof result.batteryPresent !== "boolean" ||
            !(result.capacity === null || (isU16(result.capacity) && result.capacity <= 100)) ||
            typeof result.charge !== "string" ||
            ["unknown", "charging", "discharging", "full", "not-charging"].indexOf(result.charge) < 0 ||
            (!result.batteryPresent && (result.capacity !== null || result.charge !== "unknown")) ||
            !isU16(result.ledCount) || result.ledCount > 256 ||
            (result.playerLedMask!==undefined&&(!isU16(result.playerLedMask)||result.playerLedMask>15||result.ledCount<4||message.payload?.vendor!==0x054c||message.payload?.product!==0x0268)) ||
            (result.lightbar!==undefined&&(!validLightbar(result.lightbar)||result.ledCount<4||result.playerLedMask!==undefined||message.payload?.vendor!==0x054c||(message.payload?.product!==0x05c4&&message.payload?.product!==0x09cc))) ||
            (result.dualsenseLeds!==undefined&&(!validDualsenseLeds(result.dualsenseLeds,result.ledCount)||result.lightbar!==undefined||result.playerLedMask!==undefined||message.payload?.vendor!==0x054c||(message.payload?.product!==0x0ce6&&message.payload?.product!==0x0df2))) ||
            (result.playstationVersions!==undefined&&(!validPlaystationVersions(result.playstationVersions)||message.payload?.vendor!==0x054c||[0x05c4,0x09cc,0x0ce6,0x0df2].indexOf(message.payload?.product as number)<0)) ||
            (result.auxiliary!==undefined&&(!validAuxiliary(result.auxiliary)||message.payload?.vendor!==0x054c||[0x05c4,0x09cc,0x0ce6,0x0df2].indexOf(message.payload?.product as number)<0||((result.auxiliary as Record<string,unknown>).touchpad==="integrated"&&[0x05c4,0x09cc].indexOf(message.payload?.product as number)<0))) ||
            typeof result.rumble !== "string" ||
            ["unknown", "not-reported", "advertised"].indexOf(result.rumble) < 0 ||
            !(result.effectSlots === null || (typeof result.effectSlots === "number" &&
              result.effectSlots >= 0 && result.effectSlots <= 2147483647 && Math.floor(result.effectSlots) === result.effectSlots)) ||
            (result.rumble === "unknown" && result.effectSlots !== null) || result.writeEnabled !== false :
            true)
          throw new Error("Invalid native result");
      } catch (_) {
        invalidateCapture();
        respond({ returnValue: false, errorCode: 4, errorText: "Invalid native inventory response" });
        return;
      }
      if (accepted) accepted(result);
      // Do not forward unsolicited native fields for the restricted operation.
      respond(mode === "capabilities" ? {returnValue:true,batteryPresent:result.batteryPresent,capacity:result.capacity,charge:result.charge,ledCount:result.ledCount,rumble:result.rumble,effectSlots:result.effectSlots,writeEnabled:false,...(result.playerLedMask===undefined?{}:{playerLedMask:result.playerLedMask}),...(result.lightbar===undefined?{}:{lightbar:result.lightbar}),...(result.dualsenseLeds===undefined?{}:{dualsenseLeds:result.dualsenseLeds}),...(result.playstationVersions===undefined?{}:{playstationVersions:result.playstationVersions}),...(result.auxiliary===undefined?{}:{auxiliary:result.auxiliary})} :
        mode === "broker-status" ? (result.mode==="absent"?{returnValue:true,mode:"absent"}:{returnValue:true,mode:result.mode,protocolVersion:result.protocolVersion,remainingMs:result.remainingMs}) :
        mode === "xinput-inspect" ? {returnValue:true,instance:result.instance,attempted:result.attempted} :
        mode === "xinput-activate" ? {returnValue:true,status:result.status} : {returnValue:true,controllerAddress:result.controllerAddress,previousHost:result.previousHost,writeEnabled:false});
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
    invoke(message, run, "inventory");
  });

  service.register("feedback/pilotSimulation",message=>{
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"Synthetic pilot caller not authorized"});return;}
    const p=message.payload;
    const invalid=()=>message.respond({returnValue:false,errorCode:1,errorText:"Invalid synthetic pilot request"});
    if(message.isSubscription||!p||typeof p!=="object"||Array.isArray(p)||typeof p.action!=="string"){invalid();return;}
    const fields:Record<string,string[]>={prepare:["feature","player"],arm:["token","confirmed"],fire:["token","confirmed"],status:["token"],cancel:["token"]};
    const action=p.action;
    if(!Object.prototype.hasOwnProperty.call(fields,action)||Object.keys(p).some(k=>k!=="action"&&!(k==="subscribe"&&p[k]===false)&&fields[action].indexOf(k)<0)){invalid();return;}
    const args=["--feedback-pilot-"+action];
    if(action==="prepare"){
      if(!((p.feature==="rumble"&&p.player===0)||(p.feature==="led"&&isU16(p.player)&&p.player>=1&&p.player<=4))){invalid();return;}
      args.push(p.feature,String(p.player));
    }else{
      if(!pilot||typeof p.token!=="string"||p.token!==pilot.token||
         (action==="arm"&&pilot.phase!=="prepared")||(action==="fire"&&pilot.phase!=="armed")||(action==="status"&&pilot.phase==="prepared")){invalid();return;}
      args.push(p.token);
      if(action==="arm"||action==="fire"){if(p.confirmed!==true){invalid();return;}args.push("confirmed");}
    }
    pending=undefined;
    invoke(message,done=>sample(args,done),"pilot");
  });

  service.register("feedback/simulation",message=>{
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"Feedback simulation caller not authorized"});return;}
    const p=message.payload;
    const invalid=()=>message.respond({returnValue:false,errorCode:1,errorText:"Invalid feedback simulation request"});
    if(message.isSubscription||!p||typeof p!=="object"||Array.isArray(p)||typeof p.action!=="string"){invalid();return;}
    const action=p.action;
    const keys:Record<string,string[]>={start:[],read:["session"],stop:["session"],disconnect:["session","slot"],player:["session","slot","player","confirmed"],pulse:["session","slot","strong","weak","duration","confirmed"]};
    if(!Object.prototype.hasOwnProperty.call(keys,action)||Object.keys(p).some(k=>k!=="action"&&!(k==="subscribe"&&p[k]===false)&&keys[action].indexOf(k)<0)){invalid();return;}
    const args=["--feedback-"+action];
    if(action!=="start"){
      if(typeof p.session!=="string"||!feedbackToken||p.session!==feedbackToken){invalid();return;}
      args.push(p.session);
    }
    if(action==="disconnect"||action==="player"||action==="pulse"){
      if(!isU16(p.slot)||p.slot<1||p.slot>4){invalid();return;}args.push(String(p.slot));
    }
    if(action==="player"){
      if(!isU16(p.player)||p.player>4||p.confirmed!==true){invalid();return;}args.push(String(p.player),"confirmed");
    }
    if(action==="pulse"){
      if(!isU16(p.strong)||p.strong>100||!isU16(p.weak)||p.weak>100||(!p.strong&&!p.weak)||!isU16(p.duration)||p.duration<100||p.duration>2000||p.confirmed!==true){invalid();return;}
      args.push(String(p.strong),String(p.weak),String(p.duration),"confirmed");
    }
    pending=undefined;
    invoke(message,done=>sample(args,done),action==="start"?"feedback-start":action==="stop"?"feedback-stop":"feedback-read");
  });

  function selectCapture(message:InventoryMessage,start:boolean){
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"Controller capture caller not authorized"});return;}
    const p=message.payload;
    const invalid=()=>message.respond({returnValue:false,errorCode:1,errorText:"Invalid capture selection"});
    if(message.isSubscription||!p||typeof p!=="object"||Array.isArray(p)||Object.keys(p).some(k=>k!=="players"&&!(k==="subscribe"&&p[k]===false))||!Array.isArray(p.players)||p.players.length<1||p.players.length>4){invalid();return;}
    const args=[start?"--capture-start":"--capture-window"],slots:number[]=[],events:string[]=[],paths:string[]=[];
    for(const entry of p.players){
      if(!entry||typeof entry!=="object"||Array.isArray(entry)||Object.keys(entry).some(k=>k!=="slot"&&k!=="input")||!isU16(entry.slot)||entry.slot<1||entry.slot>4||slots.indexOf(entry.slot)>=0){invalid();return;}
      const selection=snapshotArgs(entry.input);
      if(!selection||events.indexOf(selection[1])>=0||paths.indexOf(selection[9])>=0){invalid();return;}
      slots.push(entry.slot);events.push(selection[1]);paths.push(selection[9]);args.push(String(entry.slot),...selection.slice(1));
    }
    pending=undefined;
    invoke(message,done=>sample(args,done),start?"capture-start":"capture",undefined,slots);
  }
  service.register("input/capture",message=>selectCapture(message,false));
  service.register("capture/start",message=>selectCapture(message,true));
  function accessCapture(message:InventoryMessage,stop:boolean){
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"Controller capture caller not authorized"});return;}
    const p=message.payload;
    if(message.isSubscription||!p||typeof p!=="object"||Array.isArray(p)||Object.keys(p).some(k=>k!=="session"&&!(k==="subscribe"&&p[k]===false))||typeof p.session!=="string"||!captureSession||p.session!==captureSession.token){
      message.respond({returnValue:false,errorCode:1,errorText:"Invalid capture session"});return;
    }
    const current=captureSession;
    if(!stop&&!current.readable){message.respond({returnValue:false,errorCode:12,errorText:"Capture session invalid; stop or allow lease expiry"});return;}
    invoke(message,done=>sample([stop?"--capture-stop":current.compact?"--capture-read-compact":"--capture-read",current.token],done),stop?"capture-stop":"capture",undefined,current.slots);
  }
  service.register("capture/read",message=>accessCapture(message,false));
  service.register("capture/stop",message=>accessCapture(message,true));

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
    invoke(message, done => sample(args, done), "snapshot");
  });

  service.register("ds3/inspect", message => {
    if (message.sender !== APP_ID) {
      message.respond({ returnValue: false, errorCode: 6, errorText: "DS3 inspection caller not authorized" });
      return;
    }
    const args = !message.isSubscription && snapshotArgs(message.payload);
    if (!args || args[2] !== "3" || args[3] !== "1356" || args[4] !== "616") {
      message.respond({ returnValue: false, errorCode: 1, errorText: "Select a USB DualShock 3 candidate" });
      return;
    }
    args[0] = "--ds3-inspect";
    invoke(message, done => sample(args, done), "ds3");
  });
  service.register("input/capabilities", message => {
    if (message.sender !== APP_ID) {
      message.respond({ returnValue: false, errorCode: 6, errorText: "Controller capabilities caller not authorized" });
      return;
    }
    const args = !message.isSubscription && snapshotArgs(message.payload);
    if (!args) {
      message.respond({ returnValue: false, errorCode: 1, errorText: "Invalid controller selection" });
      return;
    }
    args[0] = "--capabilities";
    invoke(message, done => sample(args, done), "capabilities");
  });
  service.register("input/observe", message => {
    if (message.sender !== APP_ID) {
      message.respond({ returnValue: false, errorCode: 6, errorText: "Controller observer caller not authorized" });
      return;
    }
    const args = !message.isSubscription && snapshotArgs(message.payload);
    if (!args) {
      message.respond({ returnValue: false, errorCode: 1, errorText: "Invalid controller selection" });
      return;
    }
    args[0] = "--observe";
    const key=JSON.stringify(args.slice(1));
    // A failed observation cannot leave an older clean baseline usable.
    if(pending && pending.selection===key)pending.baselineAt=undefined;
    invoke(message, done => sample(args, done), "observe", result=>{
      if(pending && pending.selection===key){
        const state=result.state as {buttons:unknown[];axes:unknown[]};
        if(result.lost!==0||result.changedFrames!==0||result.buttonTransitions!==0||!state.buttons.length)
          pending=undefined;
        else pending.baselineAt=Date.now();
      }
    });
  });

  function observeAuxiliary(message:InventoryMessage,kind:"motion"|"touch"){
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"Auxiliary observer caller not authorized"});return;}
    const args=!message.isSubscription&&snapshotArgs(message.payload);
    if(!args||args[3]!=="1356"||["1476","2508","3302","3570"].indexOf(args[4])<0){
      message.respond({returnValue:false,errorCode:1,errorText:"Select a supported PlayStation candidate"});return;
    }
    args[0]="--observe-"+kind;
    pending=undefined;
    invoke(message,done=>sample(args,done),kind);
  }
  service.register("input/motion",message=>observeAuxiliary(message,"motion"));
  service.register("input/touch",message=>observeAuxiliary(message,"touch"));

  service.register("xinput/inspect", message=>{
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"XInput caller not authorized"});return;}
    const args=!message.isSubscription&&snapshotArgs(message.payload);
    if(!args||!isXInput(args)){message.respond({returnValue:false,errorCode:1,errorText:"Select a compatible USB XInput candidate"});return;}
    if(busy){message.respond({returnValue:false,errorCode:2,errorText:"Inventory already running"});return;}
    pending=undefined;
    args[0]="--xinput-inspect";
    invoke(message,done=>sample(args,done),"xinput-inspect",result=>{
      if(result.attempted===false&&isInstance(result.instance))
        pending={selection:JSON.stringify(args.slice(1)),instance:result.instance,issued:Date.now(),baselineAt:undefined};
    });
  });

  service.register("xinput/initialize", message=>{
    if(message.sender!==APP_ID){message.respond({returnValue:false,errorCode:6,errorText:"XInput caller not authorized"});return;}
    const payload=message.payload;
    if(message.isSubscription||!payload||typeof payload!=="object"||Array.isArray(payload)||
      payload.confirmed!==true||payload.baselineActuated!==true||!isInstance(payload.instance)){
      message.respond({returnValue:false,errorCode:1,errorText:"Explicit XInput confirmation required"});return;
    }
    const identity:Record<string,unknown>=Object.create(null);
    Object.keys(payload).forEach(key=>{if(["confirmed","baselineActuated","instance"].indexOf(key)<0)identity[key]=payload[key];});
    const args=snapshotArgs(identity);
    if(!args||!isXInput(args)){message.respond({returnValue:false,errorCode:1,errorText:"Invalid XInput selection"});return;}
    if(busy){message.respond({returnValue:false,errorCode:2,errorText:"Inventory already running"});return;}
    const now=Date.now();
    if(!pending||pending.instance!==payload.instance||pending.selection!==JSON.stringify(args.slice(1))||
      pending.baselineAt===undefined||now<pending.issued||now-pending.issued>consentLifetime||
      now<pending.baselineAt||now-pending.baselineAt>baselineLifetime){
      pending=undefined;
      message.respond({returnValue:false,errorCode:7,errorText:"Fresh XInput inspection and quiet observation required"});return;
    }
    // Consume before starting the subprocess, including spawn or timeout failure.
    pending=undefined;
    args[0]="--xinput-activate";
    args.push(payload.instance);
    invoke(message,done=>sample(args,done),"xinput-activate");
  });
}
