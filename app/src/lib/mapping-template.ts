import {controllerFamily} from "./controller-family";
import {assignNativeAxis,type AxisBinding} from "./controller-profile";
import {validSnapshot,type InputSnapshot} from "./input-state";
import {validBindings,type Action,type Binding} from "./button-mapping";
import type {NativeInput} from "./management";

// Linux's standardized gamepad button/axis vocabulary. Suggestions,
// never a claim about a particular retail webOS driver. No guesses for
// legacy joystick button codes or ambiguous analog trigger layouts.
const standardButtons: [Action,number][] = [
  ["South",304],["East",305],["West",308],["North",307],
  ["L1",310],["R1",311],["L2",312],["R2",313],
  ["L3",317],["R3",318],["Start",315],["Select",314],
  ["Up",544],["Down",545],["Left",546],["Right",547]
];
export interface MappingTemplate {label:string;buttons:Binding[];axes:AxisBinding[];}
export function suggestedMapping(input:NativeInput,state:InputSnapshot):MappingTemplate|undefined {
  if(!validSnapshot(state))return undefined;
  const family=controllerFamily(input);
  if(family.id==="generic")return undefined;
  const codes=state.buttons.map(b=>b.code);
  // Require the standard face-button cluster before offering a layout.
  if(![304,305,307,308].every(code=>codes.includes(code)))return undefined;
  const buttons=standardButtons.filter(([,code])=>codes.includes(code)).map(([action,code])=>({action,code}));
  if(!validBindings(buttons,codes))return undefined;
  let axes:AxisBinding[]=[];
  // Only suggest complete stick pairs. Trigger roles are deliberately
  // left unassigned: USB/BT driver layouts can differ.
  for(const [role,x,y] of [[0,0,1],[2,3,4]]){
    const a=state.axes.find(axis=>axis.code===x),b=state.axes.find(axis=>axis.code===y);
    if(!a||!b||a.maximum-a.minimum<2||b.maximum-b.minimum<2)continue;
    axes=assignNativeAxis(axes,role,a);
    axes=assignNativeAxis(axes,role+1,b);
  }
  return {label:family.label+" · standard Linux layout",buttons,axes};
}
