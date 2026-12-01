import {candidates} from "./multiplayer-test";
import {sameInput} from "./controller-identity";
import {readFreshCapabilities,currentCapabilities,type CapabilityReading,type CapabilityIO} from "./capability-monitor";
import {playerSlot,type Profiles} from "./profiles";
import type {NativeInput} from "./management";

export const MAX_BATTERY_CONTROLLERS=4;
export interface BatteryRow {input:NativeInput;name:string;player?:number;reading:CapabilityReading;}
export interface BatteryOverview {rows:BatteryRow[];omitted:number;}

// Select only unambiguous single-interface controllers. Reserve a bounded
// number of sequential native operations and prioritize saved player order.
export async function readBatteryOverview(io:CapabilityIO,profiles:Profiles,active:()=>boolean,clock:()=>number):Promise<BatteryOverview|undefined> {
  if(!active())return undefined;
  const inputs=await io.listNativeInputs();
  if(!active())return undefined;
  const available=candidates(inputs).map(c=>({input:c.native[0],name:c.name,player:playerSlot(profiles,c)}));
  available.sort((a,b)=>(a.player??5)-(b.player??5));
  const rows:BatteryRow[]=[];
  for(const entry of available.slice(0,MAX_BATTERY_CONTROLLERS)){
    if(!active())return undefined;
    const reading=await readFreshCapabilities(entry.input,io,active,clock);
    if(!active())return undefined;
    rows.push({...entry,reading});
  }
  // A later controller read may have outlasted an earlier device instance.
  // Do not publish any sample until the final inventory is checked.
  const current=candidates(await io.listNativeInputs());
  if(!active())return undefined;
  const now=clock();
  return {rows:rows.map(row=>({...row,reading:current.some(c=>sameInput(row.input,c.native[0]))?
    currentCapabilities(row.reading,now):{state:"changed"}})),omitted:inputs.length-rows.length};
}

export function expireBatteryOverview(overview:BatteryOverview,now:number):BatteryOverview {
  let changed=false;
  const rows=overview.rows.map(row=>{
    const reading=currentCapabilities(row.reading,now);
    if(reading===row.reading)return row;
    changed=true;return {...row,reading};
  });
  return changed?{...overview,rows}:overview;
}
