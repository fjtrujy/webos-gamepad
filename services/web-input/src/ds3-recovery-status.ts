// Shared by the legacy service and the manager. Passive diagnostic and
// operator-armed recovery schemas; no raw unique address, path or report bytes.
export type Ds3RecoveryDriver = "unbound" | "generic" | "sony" | "other";
export interface Ds3RecoveryCandidate {instance:string;address:string;driver:Ds3RecoveryDriver;}
export interface Ds3RecoveryStatus {writeEnabled:false;candidates:Ds3RecoveryCandidate[];recoveryAvailable?:true;activationTarget?:string;}
const validAddress=(value:unknown):value is string=>typeof value==="string"&&/^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(value)&&value!=="00:00:00:00:00:00"&&value!=="FF:FF:FF:FF:FF:FF";
const validInstance=(value:unknown):value is string=>typeof value==="string"&&/^0005:054C:0268\.[0-9A-Fa-f]{4,8}$/.test(value);
const validToken=(value:unknown):value is string=>typeof value==="string"&&/^[0-9a-f]{32}$/.test(value);

export function parseDs3RecoveryStatus(value:unknown):Ds3RecoveryStatus|undefined {
  if(!value||typeof value!=="object"||Array.isArray(value))return;
  const raw=value as Record<string,unknown>;
  if(raw.returnValue!==true||raw.writeEnabled!==false||!Array.isArray(raw.candidates)||raw.candidates.length>8)return;
  const candidates:Ds3RecoveryCandidate[]=[];
  for(const candidate of raw.candidates){
    if(!candidate||typeof candidate!=="object"||Array.isArray(candidate)||
      !validInstance(candidate.instance)||!validAddress(candidate.address)||
      ["unbound","generic","sony","other"].indexOf(candidate.driver)<0||
      candidates.some(c=>c.instance.toUpperCase()===candidate.instance.toUpperCase()))return;
    candidates.push({instance:candidate.instance,address:candidate.address,driver:candidate.driver});
  }
  if(raw.recoveryAvailable!==undefined&&raw.recoveryAvailable!==false&&raw.recoveryAvailable!==true)return;
  if(raw.activationTarget!==undefined){
    if(raw.recoveryAvailable!==true||!validInstance(raw.activationTarget)||
      !candidates.some(c=>c.instance===raw.activationTarget&&c.driver==="generic")||
      candidates.some((c,i)=>candidates.some((d,j)=>i!==j&&c.address===d.address)))return;
    return {writeEnabled:false,candidates,recoveryAvailable:true,activationTarget:raw.activationTarget};
  }
  if(raw.recoveryAvailable===true){
    if(candidates.length!==1||candidates[0].driver!=="unbound")return;
    return {writeEnabled:false,candidates,recoveryAvailable:true};
  }
  return {writeEnabled:false,candidates};
}

export type Ds3RecoveryRequest={action:"prepare";address:string;instance:string}|
  {action:"confirm";token:string;confirmed:true;scopeAcknowledged:true}|{action:"verify"|"cancel";token:string};
export type Ds3RecoveryPhase="prepared"|"cancelled"|"changed"|"attempt-denied"|"bind-uncertain"|"activation-uncertain"|"await-input"|"input-unverified"|"ready";
export interface Ds3RecoveryResult {phase:Ds3RecoveryPhase;token:string;bindAttempted:boolean;activationAttempted:boolean;physicalVerified:boolean;activationOnly?:true;}

export function parseDs3RecoveryRequest(value:unknown):Ds3RecoveryRequest|undefined {
  if(!value||typeof value!=="object"||Array.isArray(value))return;
  const raw=value as Record<string,unknown>;
  const keys=(allowed:string[])=>Object.keys(raw).every(key=>key==="subscribe"?raw[key]===false:allowed.indexOf(key)>=0);
  if(raw.action==="prepare"&&keys(["action","address","instance"])&&validAddress(raw.address)&&validInstance(raw.instance))
    return {action:"prepare",address:raw.address,instance:raw.instance};
  if(!validToken(raw.token))return;
  if(raw.action==="confirm"&&keys(["action","token","confirmed","scopeAcknowledged"])&&raw.confirmed===true&&raw.scopeAcknowledged===true)
    return {action:"confirm",token:raw.token,confirmed:true,scopeAcknowledged:true};
  if((raw.action==="verify"||raw.action==="cancel")&&keys(["action","token"]))return {action:raw.action,token:raw.token};
}
export function ds3RecoveryArguments(request:Ds3RecoveryRequest):string[] {
  return request.action==="prepare"?["--ds3-bt-prepare",request.address,request.instance]:request.action==="confirm"?
    ["--ds3-bt-confirm",request.token,"confirmed","scope-acknowledged"]:["--ds3-bt-"+request.action,request.token];
}
export function parseDs3RecoveryResult(value:unknown,request:Ds3RecoveryRequest):Ds3RecoveryResult|undefined {
  if(!value||typeof value!=="object"||Array.isArray(value))return;
  const raw=value as Record<string,unknown>,phase=raw.phase;
  const activationOnly=raw.activationOnly===true;
  const phases=request.action==="prepare"?["prepared"]:request.action==="confirm"?
    ["await-input","cancelled","changed","attempt-denied","bind-uncertain","activation-uncertain"]:
    request.action==="verify"?["await-input","ready","input-unverified","cancelled","changed"]:["cancelled"];
  if(raw.returnValue!==true||typeof phase!=="string"||phases.indexOf(phase)<0||!validToken(raw.token)||
     (request.action!=="prepare"&&request.token!==raw.token)||typeof raw.bindAttempted!=="boolean"||
     typeof raw.activationAttempted!=="boolean"||raw.physicalVerified!==(phase==="ready")||
     (raw.activationOnly!==undefined&&!activationOnly)||
     (activationOnly?raw.bindAttempted:(raw.activationAttempted&&!raw.bindAttempted)))return;
  if((phase==="prepared"||phase==="attempt-denied")&&(raw.bindAttempted||raw.activationAttempted))return;
  if(phase==="bind-uncertain"&&(!raw.bindAttempted||raw.activationAttempted))return;
  if((request.action==="verify"||["await-input","ready","input-unverified","activation-uncertain"].indexOf(phase)>=0)&&
     ((!activationOnly&&!raw.bindAttempted)||!raw.activationAttempted))return;
  return {phase:phase as Ds3RecoveryPhase,token:raw.token,bindAttempted:raw.bindAttempted,
    activationAttempted:raw.activationAttempted,physicalVerified:raw.physicalVerified as boolean,
    ...(activationOnly?{activationOnly:true as const}:{})};
}
