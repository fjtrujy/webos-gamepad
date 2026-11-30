import {controllerFamily} from "./controller-family";
import {assignNativeAxis,type AxisBinding} from "./controller-profile";
import {validSnapshot,type InputSnapshot} from "./input-state";
import {validBindings,type Action,type Binding} from "./button-mapping";
import type {NativeInput} from "./management";

// Linux's standardized gamepad button/axis vocabulary. Suggestions,
// never a claim about a particular retail webOS driver.
const standardButtons: [Action,number][] = [
  ["South",304],["East",305],["West",308],["North",307],
  ["L1",310],["R1",311],["L2",312],["R2",313],
  ["L3",317],["R3",318],["Start",315],["Select",314],
  ["Up",544],["Down",545],["Left",546],["Right",547]
];
// Linux v4.4 hid-sony.c sixaxis_rdesc + hid-input.c HID_UP_BUTTON
// (joystick usage 1..16 -> BTN_JOYSTICK + usage - 1). The retail USB
// capture matches this complete capability shape. Physical associations
// remain suggestions until individually verified; PS is outside the
// manager's current button vocabulary. Never infer pressure-axis roles.
const legacyDs3Buttons: [Action,number][] = [
  ["Select",288],["L3",289],["R3",290],["Start",291],
  ["Up",292],["Right",293],["Down",294],["Left",295],
  ["L2",296],["R2",297],["L1",298],["R1",299],
  ["North",300],["East",301],["South",302],["West",303]
];
const legacyAxes = [0,1,2,5,...Array.from({length:23},(_,i)=>40+i)];
function legacyDs3Shape(input:NativeInput,state:InputSnapshot):boolean {
  return input.bus===3 && controllerFamily(input).id==="ds3" &&
    state.buttons.length===legacyDs3Buttons.length &&
    legacyDs3Buttons.every(([,code])=>state.buttons.some(b=>b.code===code)) &&
    state.axes.length===legacyAxes.length && legacyAxes.every(code=>state.axes.some(a=>
      a.code===code && a.minimum===0 && a.maximum===(code>=59?1023:255)));
}
export interface MappingTemplate {label:string;buttons:Binding[];axes:AxisBinding[];}
export function suggestedMapping(input:NativeInput,state:InputSnapshot):MappingTemplate|undefined {
  if(!validSnapshot(state))return undefined;
  const family=controllerFamily(input);
  if(family.id==="generic")return undefined;
  const codes=state.buttons.map(b=>b.code);
  const legacy=legacyDs3Shape(input,state);
  // A mixed/incomplete DS3 legacy signature is ambiguous, not a standard pad.
  if(!legacy && ((family.id==="ds3" && codes.some(code=>code>=288&&code<=303)) ||
      ![304,305,307,308].every(code=>codes.includes(code))))return undefined;
  const buttons=(legacy?legacyDs3Buttons:standardButtons).filter(([,code])=>codes.includes(code)).map(([action,code])=>({action,code}));
  if(!validBindings(buttons,codes))return undefined;
  let axes:AxisBinding[]=[];
  // Only suggest complete stick pairs. Trigger roles are deliberately
  // left unassigned: USB/BT driver layouts can differ.
  for(const [role,x,y] of [[0,0,1],legacy?[2,2,5]:[2,3,4]]){
    const a=state.axes.find(axis=>axis.code===x),b=state.axes.find(axis=>axis.code===y);
    if(!a||!b||a.maximum-a.minimum<2||b.maximum-b.minimum<2)continue;
    axes=assignNativeAxis(axes,role,a);
    axes=assignNativeAxis(axes,role+1,b);
  }
  return {label:family.label+(legacy?" · legacy Linux USB layout":" · standard Linux layout"),buttons,axes};
}
