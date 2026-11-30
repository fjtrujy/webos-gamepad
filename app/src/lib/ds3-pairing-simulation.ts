// Fixture-only model of the native DS3 transaction. No hardware transport.
import { canonicalAddress } from "./controller-identity";
export type PairingOutcome = "verified" | "unchanged" | "cancelled" | "changed" |
  "backup-failed" | "write-uncertain" | "verify-failed" | "invalid";
export type PairingFault = "none" | "backup-failed" | "changed-after-backup" | "unplug-after-write" | "verify-failed";
export interface PairingPlan { controller:string; previous:string; target:string; }
const valid = (a:string) => canonicalAddress(a) === a;
const equal = (a:PairingPlan,b:PairingPlan) =>
  a.controller===b.controller && a.previous===b.previous && a.target===b.target;

export class Ds3PairingSimulation {
  private controller = "02:00:00:00:00:01";
  private host = "02:00:00:00:FF:01";
  private readonly target = "02:00:00:00:FF:02";
  private connected = true;
  private plan?:PairingPlan;
  private backups:PairingPlan[]=[];
  private writes=0;
  snapshot(){
    return {controller:this.controller,host:this.host,target:this.target,connected:this.connected,
      writes:this.writes,backups:this.backups.map(b=>({...b})),plan:this.plan&&{...this.plan}};
  }
  preparePair():boolean {return this.prepare(this.target);}
  private prepare(target:string):boolean {
    this.plan=undefined;
    if(!this.connected||!valid(this.controller)||!valid(target)||target===this.controller)return false;
    this.plan={controller:this.controller,previous:this.host,target};
    return true;
  }
  prepareRestore(index:number):boolean {
    this.plan=undefined;
    const b=this.backups[index];
    if(!b||!this.connected||b.controller!==this.controller||
       !valid(b.previous)||b.previous===this.controller||
       (this.host!==b.target&&this.host!==b.previous))return false;
    return this.prepare(b.previous);
  }
  cancel(){this.plan=undefined;}
  setConnected(connected:boolean){this.cancel();this.connected=connected;}
  changeHost(){this.cancel();this.host="02:00:00:00:FF:03";}
  commit(confirmed:boolean,fault:PairingFault="none"):PairingOutcome {
    const p=this.plan;
    if(!p)return "invalid";
    if(!confirmed){this.cancel();return "cancelled";}
    this.cancel();
    if(!this.connected||p.controller!==this.controller||p.previous!==this.host)return "changed";
    if(p.previous===p.target)return "unchanged";
    if(fault==="backup-failed"||this.backups.length>=16||this.backups.some(b=>equal(b,p)))return "backup-failed";
    this.backups.push({...p});
    if(fault==="changed-after-backup"){this.changeHost();return "changed";}
    this.writes++;
    if(fault==="verify-failed")return "verify-failed";
    this.host=p.target;
    if(fault==="unplug-after-write"){this.connected=false;return "write-uncertain";}
    return "verified";
  }
}
