import {controllerFamily} from "./controller-family";
import {assignNativeAxis,DPAD_X,DPAD_Y,isDigitalHat,type AxisBinding} from "./controller-profile";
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
function legacyMtkBluetoothShape(input:NativeInput,state:InputSnapshot):boolean {
  return input.bus===5&&controllerFamily(input).id==="ds3"&&input.version===0x0100&&input.name==="MTK HID"&&
    state.buttons.length===16&&legacyDs3Buttons.every(([,code])=>state.buttons.some(b=>b.code===code))&&
    state.axes.length===28&&[...legacyAxes,63].every(code=>state.axes.some(a=>a.code===code&&a.minimum===0&&a.maximum===255&&a.flat===15));
}
export interface MappingTemplate {label:string;buttons:Binding[];axes:AxisBinding[];}
export function suggestedMapping(input:NativeInput,state:InputSnapshot):MappingTemplate|undefined {
  if(!validSnapshot(state))return undefined;
  const family=controllerFamily(input);
  if(family.id==="generic")return undefined;
  const codes=state.buttons.map(b=>b.code);
  const bluetoothLegacy=legacyMtkBluetoothShape(input,state);
  const legacy=legacyDs3Shape(input,state)||bluetoothLegacy;
  // A mixed/incomplete DS3 legacy signature is ambiguous, not a standard pad.
  if(!legacy && ((family.id==="ds3" && codes.some(code=>code>=288&&code<=303)) ||
      ![304,305,307,308].every(code=>codes.includes(code))))return undefined;
  const buttons=(legacy?legacyDs3Buttons:standardButtons).filter(([,code])=>codes.includes(code)).map(([action,code])=>({action,code}));
  if(!validBindings(buttons,codes))return undefined;
  let axes:AxisBinding[]=[];
  // Only suggest complete stick pairs. Trigger roles require the exact
  // modern PlayStation driver convention and capability signature.
  for(const [role,x,y] of [[0,0,1],legacy?[2,2,5]:[2,3,4]]){
    const a=state.axes.find(axis=>axis.code===x),b=state.axes.find(axis=>axis.code===y);
    if(!a||!b||a.maximum-a.minimum<2||b.maximum-b.minimum<2)continue;
    axes=assignNativeAxis(axes,role,a);
    axes=assignNativeAxis(axes,role+1,b);
  }
  if(!legacy){
    for(const [role,code,negative,positive] of [[DPAD_X,16,"Left","Right"],[DPAD_Y,17,"Up","Down"]] as const){
      const axis=state.axes.find(a=>a.code===code);
      if(axis&&isDigitalHat(axis)&&!buttons.some(b=>b.action===negative||b.action===positive))
        axes=assignNativeAxis(axes,role,axis);
    }
    const modern=(family.id==="ds4"||family.id==="dualsense")&&(input.version&0x8000)!==0 &&
      codes.length===13&&[304,305,307,308,310,311,312,313,314,315,316,317,318].every(c=>codes.includes(c))&&
      state.axes.length===8&&[0,1,2,3,4,5].every(code=>state.axes.some(a=>a.code===code&&a.minimum===0&&a.maximum===255&&a.flat===0))&&
      [16,17].every(code=>state.axes.some(a=>a.code===code&&isDigitalHat(a)));
    if(modern)for(const [role,code] of [[4,2],[5,5]])axes=assignNativeAxis(axes,role,state.axes.find(a=>a.code===code)!);
  }
  return {label:family.label+(bluetoothLegacy?" · provisional MTK Bluetooth layout":legacy?" · legacy Linux USB layout":" · standard Linux layout"),buttons,axes};
}
