// Shared by the legacy service and the manager. Only the passive diagnostic
// schema is accepted; no raw unique address, path, inode or command payload.
export type Ds3RecoveryDriver = "unbound" | "generic" | "sony" | "other";
export interface Ds3RecoveryCandidate {instance:string;address:string;driver:Ds3RecoveryDriver;}
export interface Ds3RecoveryStatus {writeEnabled:false;candidates:Ds3RecoveryCandidate[];}

export function parseDs3RecoveryStatus(value:unknown):Ds3RecoveryStatus|undefined {
  if(!value||typeof value!=="object"||Array.isArray(value))return;
  const raw=value as Record<string,unknown>;
  if(raw.returnValue!==true||raw.writeEnabled!==false||!Array.isArray(raw.candidates)||raw.candidates.length>8)return;
  const candidates:Ds3RecoveryCandidate[]=[];
  for(const candidate of raw.candidates){
    if(!candidate||typeof candidate!=="object"||Array.isArray(candidate)||
      typeof candidate.instance!=="string"||!/^0005:054C:0268\.[0-9A-Fa-f]{4,8}$/.test(candidate.instance)||
      typeof candidate.address!=="string"||!/^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(candidate.address)||
      candidate.address==="00:00:00:00:00:00"||candidate.address==="FF:FF:FF:FF:FF:FF"||
      ["unbound","generic","sony","other"].indexOf(candidate.driver)<0||
      candidates.some(c=>c.instance.toUpperCase()===candidate.instance.toUpperCase()))return;
    candidates.push({instance:candidate.instance,address:candidate.address,driver:candidate.driver});
  }
  return {writeEnabled:false,candidates};
}
