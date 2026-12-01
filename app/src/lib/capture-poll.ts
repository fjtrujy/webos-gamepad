import {stateChanged} from "./input-state";
import type {CaptureReading} from "./management";
import type {TestReading} from "./multiplayer-test";
import {nextCaptureHistory,sameButtonEdges,type CaptureHistory} from "../../../services/web-input/src/capture-history";

export const CAPTURE_ACTIVE_MS=200;
export const CAPTURE_IDLE_MS=800;
export interface CapturePoll {readings:TestReading[];history:CaptureHistory[];quiet:number;delay:number;}

/* A complete capture response is still required on every read. Stable
 * snapshots retain their references; only the diagnostic polling cadence
 * changes. The broker continues capturing every event independently. */
export function updateCapturePoll(previous:CapturePoll,rows:CaptureReading[]):CapturePoll {
  const history=nextCaptureHistory(previous.history,rows);
  let activity=previous.readings.length!==rows.length;
  const readings=rows.slice().sort((a,b)=>a.slot-b.slot).map(row=>{
    const old=previous.readings.find(r=>r.slot===row.slot);
    const before=old?.capture;
    const sameState=old?.state&&row.state?!stateChanged(old.state,row.state):!old?.state&&!row.state;
    const sameEdges=sameButtonEdges(before?.buttonEdges,row.buttonEdges);
    if(!before||before.status!==row.status||before.changedFrames!==row.changedFrames||before.buttonTransitions!==row.buttonTransitions||before.lost!==row.lost||before.saturated!==row.saturated||!sameState||!sameEdges||row.status==="lost")activity=true;
    if(before&&sameState&&sameEdges&&before.status===row.status&&before.frames===row.frames&&before.changedFrames===row.changedFrames&&before.buttonTransitions===row.buttonTransitions&&before.lost===row.lost&&before.saturated===row.saturated)return old!;
    const state=sameState?old?.state:row.state||undefined;
    return {slot:row.slot,state,capture:{...row,state:state||null},error:row.status==="ready"?undefined:row.status==="lost"?"Event loss detected; transition counts may be incomplete.":"Controller changed, disconnected or ambiguous"};
  });
  const quiet=activity?0:Math.min(previous.quiet+1,6);
  return {readings:readings.length===previous.readings.length&&readings.every((r,i)=>r===previous.readings[i])?previous.readings:readings,history,quiet,delay:quiet>=6?CAPTURE_IDLE_MS:quiet>=3?400:CAPTURE_ACTIVE_MS};
}
export function initialCapturePoll():CapturePoll{return {readings:[],history:[],quiet:0,delay:CAPTURE_ACTIVE_MS};}
