export type PilotRequest =
  {action:"prepare";feature:"rumble"|"led";player:number} |
  {action:"arm"|"fire";token:string;confirmed:true} |
  {action:"status"|"cancel";token:string};
export interface PilotResponse {
  simulation:true;physicalVerified:false;phase:"prepared"|"armed"|"observing"|"closed";
  attempted:boolean;adapterAttempted:boolean;result:number;cleanup:number|null;
  quarantined:boolean;motorActive:boolean;ledMask:number;challenge?:string;session?:string;
}
export function parsePilotResponse(value:unknown,request:PilotRequest):PilotResponse {
  const p=value as PilotResponse & {returnValue:boolean};
  const action=request.action;
  if(!p||p.returnValue!==true||p.simulation!==true||p.physicalVerified!==false||
     !(action==="prepare"?p.phase==="prepared":action==="arm"?p.phase==="armed":action==="fire"?p.phase==="observing"||p.phase==="closed":action==="cancel"?p.phase==="closed":["armed","observing","closed"].indexOf(p.phase)>=0)||
     typeof p.attempted!=="boolean"||typeof p.adapterAttempted!=="boolean"||(p.adapterAttempted&&!p.attempted)||
     !Number.isInteger(p.result)||p.result<0||p.result>6||
     (p.phase==="closed"?typeof p.cleanup!=="number"||!Number.isInteger(p.cleanup)||p.cleanup<0||p.cleanup>6:p.cleanup!==null)||
     typeof p.quarantined!=="boolean"||typeof p.motorActive!=="boolean"||!Number.isInteger(p.ledMask)||p.ledMask<0||p.ledMask>15||
     ((p.phase==="prepared"||p.phase==="armed")&&(p.attempted||p.adapterAttempted||p.motorActive))||(p.phase==="closed"&&p.motorActive))throw Error("Invalid synthetic pilot response");
  const valid=(v:unknown)=>typeof v==="string"&&/^[0-9a-f]{32}$/.test(v);
  if(action==="prepare"?(!valid(p.challenge)||p.session!==undefined):action==="arm"?(!valid(p.session)||p.session===request.token||p.challenge!==undefined):p.challenge!==undefined||p.session!==undefined)throw Error("Invalid synthetic pilot token");
  return {simulation:true,physicalVerified:false,phase:p.phase,attempted:p.attempted,adapterAttempted:p.adapterAttempted,result:p.result,cleanup:p.cleanup,quarantined:p.quarantined,motorActive:p.motorActive,ledMask:p.ledMask,...(p.challenge?{challenge:p.challenge}:{}),...(p.session?{session:p.session}:{})};
}
