/* Shared ES5-compatible validation for native capture consumers.
 * Transport-specific snapshot parsing happens before this module. */
export interface CaptureState {
  buttons:{code:number;pressed:boolean}[];
  axes:{code:number;value:number;minimum:number;maximum:number;flat:number}[];
}
export interface CaptureRow {
  slot:number;status:string;frames:number;changedFrames:number;buttonTransitions:number;
  lost:number;saturated:boolean;state:CaptureState|null;
  buttonEdges?:ButtonEdges[];
}
export type ButtonEdges=[number,number,number]; // code, presses, releases
export interface CaptureHistory {
  last:CaptureRow;
  baseline:CaptureState|null;
}
const MAX=0xffffffff;
const counter=(n:number)=>typeof n==="number"&&isFinite(n)&&Math.floor(n)===n&&n>=0&&n<=MAX;

/* Optional additive extension: older brokers omit it entirely. Never
 * manufacture zero counts for them, or accept a partial button schema. */
export function validButtonEdges(row:CaptureRow):boolean {
  const edges=row.buttonEdges;
  if(edges===undefined)return true;
  if(!Array.isArray(edges)||edges.length>36)return false;
  if(row.state&&(edges.length!==row.state.buttons.length||edges.some((e,i)=>!Array.isArray(e)||e[0]!==row.state!.buttons[i].code)))return false;
  let total=0,last=-1;
  for(const e of edges){
    if(!Array.isArray(e)||e.length!==3||!counter(e[0])||e[0]<=last||!((e[0]>=0x120&&e[0]<=0x13f)||(e[0]>=0x220&&e[0]<=0x223))||!counter(e[1])||!counter(e[2]))return false;
    const sum=e[1]+e[2];
    if(!(row.saturated&&row.changedFrames===MAX)&&sum>row.changedFrames)return false;
    if(row.lost===0&&!(row.saturated&&(e[1]===MAX||e[2]===MAX))){
      const diff=e[1]-e[2];
      if(Math.abs(diff)>1||row.state&&(row.state.buttons[edges.indexOf(e)].pressed?diff<0:diff>0))return false;
    }
    total+=sum;last=e[0];
  }
  return Math.min(MAX,total)===row.buttonTransitions&&(total<=MAX||row.saturated);
}
export function sameButtonEdges(a:ButtonEdges[]|undefined,b:ButtonEdges[]|undefined):boolean {
  return a===b||!!a&&!!b&&a.length===b.length&&a.every((e,i)=>e[0]===b[i][0]&&e[1]===b[i][1]&&e[2]===b[i][2]);
}

export function validCaptureCounts(row:CaptureRow,buttonCount=row.state?row.state.buttons.length:36):boolean {
  return counter(row.slot)&&row.slot>=1&&row.slot<=4&&["ready","lost","disconnected"].indexOf(row.status)>=0&&
    (row.status==="ready"?!!row.state:row.state===null)&&
    counter(row.frames)&&counter(row.changedFrames)&&counter(row.buttonTransitions)&&counter(row.lost)&&
    row.changedFrames<=row.frames&&row.buttonTransitions<=row.changedFrames*buttonCount&&
    typeof row.saturated==="boolean"&&(!row.saturated||[row.frames,row.changedFrames,row.buttonTransitions,row.lost].indexOf(MAX)>=0)&&
    (row.status!=="lost"||row.lost>0)&&validButtonEdges(row);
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
    const buttons=baseline?baseline.buttons.length:row.buttonEdges?row.buttonEdges.length:36;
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
      if((p.buttonEdges===undefined)!==(row.buttonEdges===undefined))throw Error("Capture edge support changed");
      if(p.buttonEdges&&row.buttonEdges){
        const a=p.buttonEdges,b=row.buttonEdges;
        if(a.length!==b.length||a.some((e,i)=>e[0]!==b[i][0]))throw Error("Capture button edge schema changed");
        if(p.status==="disconnected"&&!sameButtonEdges(a,b))throw Error("Disconnected edge counters changed");
        let total=0;
        for(let i=0;i<b.length;i++){
          const dp=b[i][1]-a[i][1],dr=b[i][2]-a[i][2];
          if(dp<0||dr<0||(!unknown(row.changedFrames)&&dp+dr>dc))throw Error("Invalid button edge deltas");
          total+=dp+dr;
          if(p.status==="ready"&&row.status==="ready"&&!dl&&!unknown(row.lost)&&!unknown(b[i][1])&&!unknown(b[i][2])&&
            dp-dr!==Number(row.state!.buttons[i].pressed)-Number(p.state!.buttons[i].pressed))throw Error("Unaccounted button edge change");
        }
        if(!unknown(row.buttonTransitions)&&total!==dt)throw Error("Invalid button edge total delta");
      }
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
