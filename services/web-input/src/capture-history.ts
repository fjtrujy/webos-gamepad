/* Shared ES5-compatible validation for native capture consumers.
 * Transport-specific snapshot parsing happens before this module. */
export interface CaptureState {
  buttons:{code:number;pressed:boolean}[];
  axes:{code:number;value:number;minimum:number;maximum:number;flat:number}[];
}
export interface CaptureRow {
  slot:number;status:string;frames:number;changedFrames:number;buttonTransitions:number;
  lost:number;saturated:boolean;state:CaptureState|null;
}
export interface CaptureHistory {
  last:CaptureRow;
  baseline:CaptureState|null;
}
const MAX=0xffffffff;
const counter=(n:number)=>typeof n==="number"&&isFinite(n)&&Math.floor(n)===n&&n>=0&&n<=MAX;

export function validCaptureCounts(row:CaptureRow,buttonCount=row.state?row.state.buttons.length:36):boolean {
  return counter(row.slot)&&row.slot>=1&&row.slot<=4&&["ready","lost","disconnected"].indexOf(row.status)>=0&&
    (row.status==="ready"?!!row.state:row.state===null)&&
    counter(row.frames)&&counter(row.changedFrames)&&counter(row.buttonTransitions)&&counter(row.lost)&&
    row.changedFrames<=row.frames&&row.buttonTransitions<=row.changedFrames*buttonCount&&
    typeof row.saturated==="boolean"&&(!row.saturated||[row.frames,row.changedFrames,row.buttonTransitions,row.lost].indexOf(MAX)>=0)&&
    (row.status!=="lost"||row.lost>0);
}
function sameSchema(a:CaptureState,b:CaptureState):boolean {
  return a.buttons.length===b.buttons.length&&a.axes.length===b.axes.length&&
    a.buttons.every((v,i)=>v.code===b.buttons[i].code)&&
    a.axes.every((v,i)=>{const n=b.axes[i];return v.code===n.code&&v.minimum===n.minimum&&v.maximum===n.maximum&&v.flat===n.flat;});
}

/* No synthesized or cached response: keep a private baseline only for
 * validating the next complete response. A saturated counter is unknown
 * above MAX, but it does not exempt other counters from validation. */
export function nextCaptureHistory(previous:CaptureHistory[],rows:CaptureRow[]):CaptureHistory[] {
  if(rows.length<1||rows.length>4||rows.some((r,i)=>rows.slice(0,i).some(x=>x.slot===r.slot))||
     (previous.length&& (previous.length!==rows.length||previous.some(h=>!rows.some(r=>r.slot===h.last.slot)))))
    throw Error("Invalid capture slot history");
  return rows.map(row=>{
    const old=previous.filter(h=>h.last.slot===row.slot)[0];
    const baseline=row.state||(old?old.baseline:null);
    const buttons=baseline?baseline.buttons.length:36;
    if(!validCaptureCounts(row,buttons))throw Error("Invalid capture counters");
    if(old){
      const p=old.last;
      const df=row.frames-p.frames,dc=row.changedFrames-p.changedFrames,dt=row.buttonTransitions-p.buttonTransitions,dl=row.lost-p.lost;
      if(df<0||dc<0||dt<0||dl<0||(p.saturated&&!row.saturated)||
        (p.status==="disconnected"&&(row.status!=="disconnected"||df||dc||dt||dl||row.saturated!==p.saturated)))
        throw Error("Invalid capture history");
      const unknown=(n:number)=>row.saturated&&n===MAX;
      if((!unknown(row.frames)&&dc>df)||(!unknown(row.changedFrames)&&dt>dc*buttons)||
        (p.status==="ready"&&row.status==="lost"&&!dl&&!unknown(row.lost)))throw Error("Invalid capture counter deltas");
      if(old.baseline&&row.state){
        const a=old.baseline,b=row.state;
        if(!sameSchema(a,b))throw Error("Capture capabilities changed");
        if(p.status==="ready"&&!dl&&!unknown(row.lost)){
          const flips=a.buttons.filter((v,i)=>v.pressed!==b.buttons[i].pressed).length;
          const axisChanged=a.axes.some((v,i)=>v.value!==b.axes[i].value);
          if((!dc&&!unknown(row.changedFrames)&&(flips||axisChanged))||
            (!unknown(row.buttonTransitions)&&(flips>dt||(dt-flips)%2!==0)))throw Error("Unaccounted capture state change");
        }
      }
    }
    return {last:row,baseline};
  });
}
