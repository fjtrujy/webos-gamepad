import {stateChanged} from "./input-state";
import type {CaptureReading} from "./management";
import type {TestReading} from "./multiplayer-test";

export const CAPTURE_ACTIVE_MS=200;
export const CAPTURE_IDLE_MS=800;
export interface CapturePoll {readings:TestReading[];quiet:number;delay:number;}

/* A complete capture response is still required on every read. Stable
 * snapshots retain their references; only the diagnostic polling cadence
 * changes. The broker continues capturing every event independently. */
export function updateCapturePoll(previous:CapturePoll,rows:CaptureReading[]):CapturePoll {
  let activity=previous.readings.length!==rows.length;
  const readings=rows.slice().sort((a,b)=>a.slot-b.slot).map(row=>{
    const old=previous.readings.find(r=>r.slot===row.slot);
    const before=old?.capture;
    if(before){
      if(row.frames<before.frames||row.changedFrames<before.changedFrames||row.buttonTransitions<before.buttonTransitions||row.lost<before.lost||
        (before.saturated&&!row.saturated)||(before.status==="disconnected"&&row.status!=="disconnected"))throw Error("Invalid persistent capture history");
    }
    const sameState=old?.state&&row.state?!stateChanged(old.state,row.state):!old?.state&&!row.state;
    if(!before||before.status!==row.status||before.changedFrames!==row.changedFrames||before.buttonTransitions!==row.buttonTransitions||before.lost!==row.lost||before.saturated!==row.saturated||!sameState||row.status==="lost")activity=true;
    if(before&&sameState&&before.status===row.status&&before.frames===row.frames&&before.changedFrames===row.changedFrames&&before.buttonTransitions===row.buttonTransitions&&before.lost===row.lost&&before.saturated===row.saturated)return old!;
    const state=sameState?old?.state:row.state||undefined;
    return {slot:row.slot,state,capture:{...row,state:state||null},error:row.status==="ready"?undefined:row.status==="lost"?"Event loss detected; transition counts may be incomplete.":"Controller changed, disconnected or ambiguous"};
  });
  const quiet=activity?0:Math.min(previous.quiet+1,6);
  return {readings:readings.length===previous.readings.length&&readings.every((r,i)=>r===previous.readings[i])?previous.readings:readings,quiet,delay:quiet>=6?CAPTURE_IDLE_MS:quiet>=3?400:CAPTURE_ACTIVE_MS};
}
export function initialCapturePoll():CapturePoll{return {readings:[],quiet:0,delay:CAPTURE_ACTIVE_MS};}
