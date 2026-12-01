import { test, expect } from "@playwright/test";
import { assignButton, buttonSignature, mappingKey, loadMappings, saveMapping, mappedButtons, MAPPING_KEY, exportButtonProfile } from "../app/src/lib/button-mapping";
import { readFileSync } from "node:fs";
import { axisProfileKey, loadAxisProfiles, saveAxisProfile, AXIS_PROFILE_KEY } from "../app/src/lib/axis-profiles";
import {importNativeProfile,importSessionProfile,exportSessionProfile} from "../app/src/lib/profile-import";
import {suggestedMapping} from "../app/src/lib/mapping-template";
import {startGuidedMapping,observeGuidedMapping,advanceGuidedMapping} from "../app/src/lib/guided-mapping";
import { candidates, initialPositions, assignPosition, readPositions,testMapping,testMappingMatches } from "../app/src/lib/multiplayer-test";
import { assignNativeAxis, exportControllerProfile, logicalAxisValue, mappedControlButtons, hatConflict } from "../app/src/lib/controller-profile";
import type { NativeInput } from "../app/src/lib/management";
import type { InputSnapshot } from "../app/src/lib/input-state";
import {stateChanged} from "../app/src/lib/input-state";
import {sameNativeInventory} from "../app/src/lib/controller-identity";

const input: NativeInput = { bus: 5, vendor: 0x054c, product: 0x0268, version: 1,
  name: "Controller", unique: "02:00:00:00:00:01", physical: "", sysfs: "/devices/mock/input/input1", event: "event1", joystick: "js1" };
const snapshot: InputSnapshot = { buttons: [{code: 304, pressed: true}, {code: 305, pressed: false}], axes: [] };

test("anonymous session profile matches C fixture and checks all capabilities, without address or player",()=>{
  const device={...input,bus:3,unique:"",joystick:"js9"};
  const state={...snapshot,axes:[{code:63,value:0,minimum:-2147483648,maximum:2147483647,flat:2147483647},
    {code:16,value:-1,minimum:-1,maximum:1,flat:0},{code:0,value:255,minimum:0,maximum:255,flat:4}]};
  const buttons=[{action:"South",code:304},{action:"East",code:305}] as const;
  const axes=[{role:0,code:0,minimum:0,maximum:255,center:128,deadzone:5,inverted:false},
    {role:6,code:16,minimum:-1,maximum:1,center:0,deadzone:0,inverted:true}];
  const text=exportSessionProfile(device,state,[...buttons],axes);
  expect(text).toBe(readFileSync("native/tests/fixtures/session-profile.txt","utf8"));
  expect(importSessionProfile(text,{...device,unique:"02:00:00:00:00:42",event:"event42"},state)).toEqual({buttons:[...buttons],axes});
  expect(()=>importSessionProfile(text,{...device,version:2},state)).toThrow();
  expect(()=>importSessionProfile(text,device,{...state,axes:state.axes.map(a=>a.code===63?{...a,flat:0}:a)})).toThrow();
  for(const bad of [text+"X",text.replace("K 304,305","K 304,304"),text.replace("S 16","S 00"),text.replace("B 1 305","B 1 304"),text.replace("A 0 0 0 255","A 0 0 0 254")])expect(()=>importSessionProfile(bad,device,state)).toThrow();
  expect(text).not.toContain(device.sysfs);
  const large={...snapshot,axes:Array.from({length:64},(_,code)=>({code,value:0,minimum:-2147483648,maximum:2147483647,flat:2147483647}))};
  const big=exportSessionProfile(device,large,[...buttons],[]);
  expect(big.length).toBeGreaterThan(1024);expect(importSessionProfile(big,device,large).buttons).toEqual([...buttons]);
});

test("guided mapping requires release, single new control and explicit confirmation",()=>{
  const sample=(...held:number[]):InputSnapshot=>({buttons:[304,305,307,308].map(code=>({code,pressed:held.includes(code)})),axes:[]});
  let w=startGuidedMapping(input,sample(304),0);
  expect(w.phase).toBe("release");
  w=observeGuidedMapping(w,input,sample(),0);expect(w.phase).toBe("press");
  w=advanceGuidedMapping(w,input,sample(304),0,true);expect(w.phase).toBe("candidate");expect(w.bindings).toEqual([]);
  w=observeGuidedMapping(w,input,sample(304,305),0);expect(w.problem).toBe("multiple");
  w=observeGuidedMapping(w,input,sample(),0);w=observeGuidedMapping(w,input,sample(304),0);
  w=advanceGuidedMapping(w,input,sample(),0,true);expect(w.index).toBe(1);expect(w.bindings).toEqual([{action:"South",code:304}]);
  w=observeGuidedMapping(w,input,sample(304),0);expect(w.problem).toBe("used");
  w=observeGuidedMapping(w,input,sample(),0);w=observeGuidedMapping(w,input,sample(305),0);
  w=advanceGuidedMapping(w,input,sample(305),0,true);expect(w.phase).toBe("release");expect(w.index).toBe(2);
  for(let i=2;i<16;i++)w=advanceGuidedMapping(w,input,sample(),0,false);
  expect(w.phase).toBe("complete");expect(w.bindings).toEqual([{action:"South",code:304},{action:"East",code:305}]);
  expect(observeGuidedMapping(w,input,sample(),1)).toMatchObject({phase:"invalid",bindings:[]});
  expect(observeGuidedMapping(w,{...input,event:"event9"},sample(),0).phase).toBe("invalid");
  expect(observeGuidedMapping(w,input,{...sample(),axes:[{code:0,value:0,minimum:0,maximum:255,flat:0}]},0).phase).toBe("invalid");
});

test("unchanged polls preserve identity but detect every relevant state or inventory change",()=>{
  const state={...snapshot,axes:[{code:0,value:128,minimum:0,maximum:255,flat:4}]};
  expect(stateChanged(state,JSON.parse(JSON.stringify(state)))).toBe(false);
  for(const field of ["code","value","minimum","maximum","flat"] as const){
    expect(stateChanged(state,{...state,axes:[{...state.axes[0],[field]:state.axes[0][field]+1}]})).toBe(true);
  }
  expect(stateChanged(state,{...state,buttons:[{...state.buttons[0],pressed:false},state.buttons[1]]})).toBe(true);
  expect(stateChanged(state,{...state,buttons:state.buttons.slice().reverse()})).toBe(true);
  expect(sameNativeInventory([input],[{...input}])).toBe(true);
  for(const field of ["name","unique","physical","sysfs","event","joystick"] as const)
    expect(sameNativeInventory([input],[{...input,[field]:input[field]+"x"}])).toBe(false);
  for(const field of ["bus","vendor","product","version"] as const)
    expect(sameNativeInventory([input],[{...input,[field]:input[field]+1}])).toBe(false);
  expect(sameNativeInventory([input],[])).toBe(false);
});

test("suggested Linux layout requires known family and complete face cluster, and never guesses trigger axes",()=>{
  const state={buttons:[304,305,307,308,310,315,544,546].map(code=>({code,pressed:false})),
    axes:[0,1,2,3,4,5].map(code=>({code,value:128,minimum:0,maximum:255,flat:0}))};
  const suggestion=suggestedMapping(input,state)!;
  expect(suggestion.buttons).toHaveLength(8);
  expect(suggestion.buttons).toContainEqual({action:"North",code:307});
  expect(suggestion.axes.map(a=>[a.role,a.code])).toEqual([[0,0],[1,1],[2,3],[3,4]]);
  expect(suggestedMapping(input,snapshot)).toBeUndefined();
  expect(suggestedMapping({...input,vendor:0x1234},state)).toBeUndefined();
  expect(suggestedMapping(input,{...state,buttons:[...state.buttons,state.buttons[0]]})).toBeUndefined();
  expect(suggestedMapping(input,{...state,axes:state.axes.filter(a=>a.code!==4)})?.axes.map(a=>a.role)).toEqual([0,1]);
});

test("legacy retail USB DS3 template is capability gated and excludes auxiliary axes",()=>{
  const usb={...input,bus:3,unique:"",version:0x0111};
  const state:InputSnapshot={buttons:Array.from({length:16},(_,i)=>({code:288+i,pressed:false})),
    axes:[0,1,2,5,...Array.from({length:23},(_,i)=>40+i)].map(code=>({
      code,value:128,minimum:0,maximum:code>=59?1023:255,flat:0}))};
  const result=suggestedMapping(usb,state)!;
  expect(result.label).toContain("legacy Linux USB layout");
  expect(result.buttons).toHaveLength(16);
  expect(result.buttons).toEqual([
    {action:"Select",code:288},{action:"L3",code:289},{action:"R3",code:290},{action:"Start",code:291},
    {action:"Up",code:292},{action:"Right",code:293},{action:"Down",code:294},{action:"Left",code:295},
    {action:"L2",code:296},{action:"R2",code:297},{action:"L1",code:298},{action:"R1",code:299},
    {action:"North",code:300},{action:"East",code:301},{action:"South",code:302},{action:"West",code:303}]);
  expect(result.axes.map(a=>[a.role,a.code])).toEqual([[0,0],[1,1],[2,2],[3,5]]);
  expect(suggestedMapping(usb,{buttons:state.buttons.slice().reverse(),axes:state.axes.slice().reverse()})).toEqual(result);
  expect(suggestedMapping({...usb,bus:5},state)).toBeUndefined();
  expect(suggestedMapping({...usb,product:0x05c4},state)).toBeUndefined();
  expect(suggestedMapping(usb,{...state,buttons:state.buttons.slice(1)})).toBeUndefined();
  expect(suggestedMapping(usb,{...state,axes:state.axes.slice(1)})).toBeUndefined();
  expect(suggestedMapping(usb,{...state,axes:state.axes.map(a=>a.code===59?{...a,maximum:255}:a)})).toBeUndefined();
  expect(suggestedMapping(usb,{...state,buttons:[...state.buttons,...[304,305,307,308].map(code=>({code,pressed:false}))]})).toBeUndefined();
  expect(mappingKey(usb,undefined,state,[usb])).toBeUndefined();
});

test("retail MTK Bluetooth template is provisional and requires the complete observed signature",()=>{
  const bt={...input,version:0x0100,name:"MTK HID"};
  const state:InputSnapshot={buttons:Array.from({length:16},(_,i)=>({code:288+i,pressed:false})),
    axes:[0,1,2,5,...Array.from({length:24},(_,i)=>40+i)].map(code=>({code,value:128,minimum:0,maximum:255,flat:15}))};
  const result=suggestedMapping(bt,state)!;
  expect(result.label).toContain("provisional MTK Bluetooth layout");
  expect(result.buttons).toHaveLength(16);
  expect(result.buttons).toContainEqual({action:"South",code:302});
  expect(result.axes.map(a=>[a.role,a.code])).toEqual([[0,0],[1,1],[2,2],[3,5]]);
  expect(suggestedMapping(bt,{buttons:state.buttons.slice().reverse(),axes:state.axes.slice().reverse()})).toEqual(result);
  for(const changed of [{...bt,version:0x0101},{...bt,name:"Other HID"},{...bt,bus:3},{...bt,product:0x05c4}])expect(suggestedMapping(changed,state)).toBeUndefined();
  expect(suggestedMapping(bt,{...state,axes:state.axes.slice(0,-1)})).toBeUndefined();
  expect(suggestedMapping(bt,{...state,axes:state.axes.map(a=>a.code===63?{...a,flat:0}:a)})).toBeUndefined();
  expect(suggestedMapping(bt,{...state,buttons:state.buttons.slice(1)})).toBeUndefined();
  const text=exportSessionProfile(bt,state,result.buttons,result.axes);
  const imported=importSessionProfile(text,bt,state);
  expect(imported.buttons).toHaveLength(result.buttons.length);
  expect(imported.buttons).toEqual(expect.arrayContaining(result.buttons));
  expect(imported.axes).toEqual(result.axes);
  expect(exportSessionProfile(bt,state,imported.buttons,imported.axes!)).toBe(text);
});

function storage() {
  const data = new Map<string, string>();
  return { getItem: (key: string) => data.get(key) ?? null, setItem: (key: string, value: string) => { data.set(key, value); } };
}

test("button mapping is one-to-one and previews actual current button state", () => {
  let bindings = assignButton([], "South", 304, [304, 305]);
  expect(() => assignButton(bindings, "East", 304, [304, 305])).toThrow("already assigned");
  expect(() => assignButton(bindings, "East", 306, [304, 305])).toThrow("not available");
  bindings = assignButton(bindings, "East", 305, [304, 305]);
  expect(mappedButtons(snapshot, bindings)).toEqual([{ action: "South", pressed: true }, { action: "East", pressed: false }]);
  expect(mappedButtons({ ...snapshot, buttons: [snapshot.buttons[1]] }, bindings)).toEqual([]);
  expect(assignButton(bindings, "South", undefined, [304, 305])).toEqual([{action: "East", code: 305}]);
});

test("mapping persistence is scoped to identity, model, transport and button capabilities", () => {
  const key = mappingKey(input, input.unique, snapshot, [input])!;
  expect(buttonSignature(snapshot)).toBe("304,305");
  expect(mappingKey(input, input.unique, { ...snapshot, buttons: snapshot.buttons.slice().reverse() }, [input])).toBe(key);
  expect(mappingKey(input, undefined, snapshot, [input])).toBeUndefined();
  expect(mappingKey(input, input.unique, snapshot, [input, { ...input, event: "event2" }])).toBeUndefined();
  expect(mappingKey(input, input.unique, { ...snapshot, buttons: [snapshot.buttons[0]] }, [input])).not.toBe(key);
  expect(mappingKey({ ...input, bus: 3 }, input.unique, snapshot, [])).not.toBe(key);
  const store = storage();
  saveMapping(store, key, [{action:"South", code:304}]);
  expect(loadMappings(store)).toEqual([{ key, bindings: [{action:"South", code:304}] }]);
  saveMapping(store, key, []);
  expect(loadMappings(store)).toEqual([]);
});

test("corrupt or conflicting mappings cannot be silently overwritten", () => {
  const store = storage(), key = mappingKey(input, input.unique, snapshot, [input])!;
  const corrupt = JSON.stringify({version:1, entries:[{key, bindings:[{action:"South", code:304}, {action:"East", code:304}]}]});
  store.setItem(MAPPING_KEY, corrupt);
  expect(() => loadMappings(store)).toThrow();
  expect(() => saveMapping(store, key, [])).toThrow();
  expect(store.getItem(MAPPING_KEY)).toBe(corrupt);
});

test("native profile export matches the exact shared C fixture", () => {
  const key = mappingKey(input, input.unique, snapshot, [input])!;
  expect(exportButtonProfile(key, [{action:"East", code:305}, {action:"South", code:304}]))
    .toBe(readFileSync("native/tests/fixtures/button-profile.txt", "utf8"));
  expect(() => exportButtonProfile(key, [{action:"East", code:305}, {action:"South", code:305}])).toThrow();
  expect(() => exportButtonProfile("invalid", [])).toThrow();
});

test("complete native profile shares exact calibrated axis and player fixture with C", () => {
  const state = {...snapshot, axes:[
    {code:0,value:0,minimum:-32768,maximum:32767,flat:0},
    {code:2,value:0,minimum:0,maximum:255,flat:0}
  ]};
  const key = mappingKey(input,input.unique,state,[input])!;
  let axes = assignNativeAxis([],0,state.axes[0],{minimum:-32768,maximum:32767,center:-12,deadzone:5,inverted:true});
  expect(() => assignNativeAxis(axes,1,state.axes[0])).toThrow("already assigned");
  axes = assignNativeAxis(axes,4,state.axes[1]);
  const buttons = [{action:"South" as const,code:304},{action:"East" as const,code:305}];
  expect(exportControllerProfile(key,buttons,axes,2,state)).toBe(readFileSync("native/tests/fixtures/controller-profile.txt","utf8"));
  expect(() => exportControllerProfile(key,buttons,axes,5,state)).toThrow();
  expect(() => exportControllerProfile(key,buttons,axes,2,{...state,axes:[{...state.axes[0],maximum:10},state.axes[1]]})).toThrow();
});

test("logical preview distinguishes missing axes from neutral and respects calibration", () => {
  const state = {...snapshot, axes:[
    {code:0,value:-100,minimum:-100,maximum:100,flat:0},
    {code:2,value:128,minimum:0,maximum:255,flat:0}
  ]};
  let axes = assignNativeAxis([],0,state.axes[0],{minimum:-100,maximum:100,center:0,deadzone:5,inverted:true});
  axes = assignNativeAxis(axes,4,state.axes[1]);
  expect(logicalAxisValue(state,axes,0)).toBe(1);
  expect(logicalAxisValue(state,axes,4)).toBeCloseTo(128/255);
  expect(logicalAxisValue(state,axes,1)).toBeUndefined();
  expect(logicalAxisValue({...state,axes:[{...state.axes[0],value:0},state.axes[1]]},axes,0)).toBe(0);
  expect(logicalAxisValue({...state,axes:[{...state.axes[0],maximum:101},state.axes[1]]},axes,0)).toBeUndefined();
});

test("native profile import matches C fixtures and rejects malformed or incompatible records",()=>{
  const state={...snapshot,axes:[{code:0,value:0,minimum:-32768,maximum:32767,flat:0},
    {code:2,value:0,minimum:0,maximum:255,flat:0}]};
  const key=mappingKey(input,input.unique,state,[input])!;
  const text=readFileSync("native/tests/fixtures/controller-profile.txt","utf8");
  const profile=importNativeProfile(text,key,state);
  expect(profile.player).toBe(2);
  expect(exportControllerProfile(key,profile.buttons,profile.axes!,profile.player!,state)).toBe(text);
  const buttonText=readFileSync("native/tests/fixtures/button-profile.txt","utf8");
  expect(importNativeProfile(buttonText,key,state).axes).toBeUndefined();
  for(const invalid of [text.slice(0,-1),text.replace("P 2","P 5"),text.replace("B 1 305","B 1 304"),
    text.replace("A 4 2","A 0 2"),text.replace("-32768","-32767"),text.replace(" 5 1"," 05 1"),
    text.replace("02:00:00:00:00:01","02:00:00:00:00:02"),text.replace(/\n/g,"\r\n"),text+"END\n","x".repeat(1025)])
    expect(()=>importNativeProfile(invalid,key,state)).toThrow();
});

test("axis assignments persist only for exact identity and complete capabilities", () => {
  const state = {...snapshot, axes:[{code:0,value:0,minimum:-100,maximum:100,flat:0},
    {code:2,value:0,minimum:0,maximum:255,flat:0}]};
  const key = axisProfileKey(input,input.unique,state,[input])!;
  const store = storage();
  const bindings = assignNativeAxis([],0,state.axes[0]);
  saveAxisProfile(store,key,bindings);
  expect(loadAxisProfiles(store)).toEqual([{key,bindings}]);
  expect(axisProfileKey(input,input.unique,{...state,axes:state.axes.slice().reverse()},[input])).toBe(key);
  expect(axisProfileKey(input,input.unique,{...state,axes:[{...state.axes[0],flat:1},state.axes[1]]},[input])).not.toBe(key);
  expect(axisProfileKey(input,input.unique,state,[input,{...input,event:"event99"}])).toBeUndefined();
  expect(axisProfileKey(input,undefined,state,[input])).toBeUndefined();
  expect(() => saveAxisProfile(store,key,[...bindings,{...bindings[0],role:1}])).toThrow();
  saveAxisProfile(store,key,[]);
  expect(loadAxisProfiles(store)).toEqual([]);
  const corrupt = JSON.stringify({version:1,entries:[{key,bindings:[{...bindings[0],center:100}]}]});
  store.setItem(AXIS_PROFILE_KEY,corrupt);
  expect(() => saveAxisProfile(store,key,[])).toThrow();
  expect(store.getItem(AXIS_PROFILE_KEY)).toBe(corrupt);
});

test("four-player sweep is serialized, rotates, rejects reused instances and ignores cancelled reads", async () => {
  const inputs=Array.from({length:4},(_,i)=>({...input,unique:"02:00:00:00:00:0"+(i+1),event:"event"+(i+1),sysfs:"/devices/pad"+i+"/input/input"+i}));
  const profiles={version:1 as const,entries:inputs.map((p,i)=>({address:p.unique,slot:i+1}))};
  const positions=initialPositions(inputs,profiles);
  expect(positions.map(p=>p.input?.event)).toEqual(["event1","event2","event3","event4"]);
  expect(()=>assignPosition(positions,2,candidates(inputs).find(c=>c.address===inputs[0].unique))).toThrow("already assigned");
  const changed=[...inputs.slice(0,2),{...inputs[2],sysfs:"/devices/new/input/input3"},inputs[3]];
  let busy=false;
  const order:string[]=[];
  const readings:any[]=[];
  await readPositions(positions,1,{listNativeInputs:async()=>changed,sampleInput:async p=>{
    expect(busy).toBe(false);busy=true;order.push(p.event);await Promise.resolve();busy=false;
    return snapshot;
  }},()=>true,r=>readings.push(r));
  expect(order).toEqual(["event2","event4","event1"]);
  expect(readings.find(r=>r.slot===3).error).toContain("changed");
  let active=true;
  await readPositions(positions,0,{listNativeInputs:async()=>inputs,sampleInput:async()=>{active=false;return snapshot;}},()=>active,()=>{throw new Error("late publication");});
});

test("temporary player mapping is exact-slot and complete-schema scoped",()=>{
  const p={slot:1,input:{...input,unique:""}},state={...snapshot,axes:[{code:0,value:100,minimum:0,maximum:255,flat:4}]};
  const text=exportSessionProfile(p.input,state,[{action:"South",code:304}],[]);
  const map=testMapping(p,{slot:1,state},text);
  expect(map.source).toBe("imported");
  expect(testMappingMatches(map,p,{slot:1,state:{...state,buttons:[...state.buttons].reverse(),axes:[{...state.axes[0],value:250}]}})).toBe(true);
  expect(testMappingMatches(map,{...p,slot:2},{slot:2,state})).toBe(false);
  expect(testMappingMatches(map,{...p,input:{...p.input,event:"event9"}},{slot:1,state})).toBe(false);
  expect(testMappingMatches(map,p,{slot:1,state:{...state,axes:[{...state.axes[0],flat:0}]}})).toBe(false);
  expect(testMappingMatches(map,p,{slot:1,error:"Input unavailable"})).toBe(false);
  const capture={slot:1,status:"ready" as const,frames:3,changedFrames:2,buttonTransitions:2,lost:0,saturated:false,state};
  expect(testMappingMatches(map,p,{slot:1,state,capture})).toBe(true);
  for(const uncertain of [{...capture,lost:1},{...capture,saturated:true},{...capture,status:"lost" as const}]){
    expect(testMappingMatches(map,p,{slot:1,state,capture:uncertain})).toBe(false);
    expect(()=>testMapping(p,{slot:1,state,capture:uncertain},text)).toThrow("Awaiting fresh input");
  }
  expect(()=>testMapping(p,{slot:2,state},text)).toThrow();
  expect(()=>testMapping(p,{slot:1,state,error:"Input unavailable"},text)).toThrow();
  expect(()=>testMapping(p,{slot:1,state})).toThrow("No supported mapping suggestion");
  const full={...state,buttons:[304,305,307,308].map(code=>({code,pressed:false}))};
  expect(testMapping(p,{slot:1,state:full}).source).toBe("suggested");
});


test("digital HAT profiles round-trip and map diagonal directions without analog channels",()=>{
  const state={...snapshot,axes:[{code:16,value:-1,minimum:-1,maximum:1,flat:0},{code:17,value:-1,minimum:-1,maximum:1,flat:0}]};
  const key=mappingKey(input,input.unique,state,[input])!;
  const text=readFileSync("native/tests/fixtures/controller-profile-hat.txt","utf8");
  const imported=importNativeProfile(text,key,state);
  expect(exportControllerProfile(key,imported.buttons,imported.axes!,imported.player!,state)).toBe(text);
  expect(mappedControlButtons(state,imported.buttons,imported.axes!).filter(b=>b.pressed).map(b=>b.action)).toEqual(["South","Left","Down"]);
  expect(logicalAxisValue(state,imported.axes!,6)).toBeUndefined();
  expect(mappedControlButtons({...state,axes:state.axes.map(a=>({...a,value:0}))},[],imported.axes!).every(b=>!b.pressed)).toBe(true);
  expect(mappedControlButtons({...state,axes:[{...state.axes[0],value:2},state.axes[1]]},[],imported.axes!).map(b=>b.action)).toEqual(["Up","Down"]);
  expect(hatConflict([{action:"Left",code:304}],imported.axes!)).toBe(true);
  expect(()=>exportControllerProfile(key,[{action:"Left",code:304}],imported.axes!,2,state)).toThrow();
  for(const invalid of [text.replace("WGP-PAD-2","WGP-PAD-1"),text.replace("A 7 17","A 6 17"),text.replace("A 7 17","A 7 16"),text.replace("A 6 16 -1 1 0 0 0","A 6 16 -1 1 0 1 0")])
    expect(()=>importNativeProfile(invalid,key,state)).toThrow();
  const store=storage(),axisKey=axisProfileKey(input,input.unique,state,[input])!;
  saveAxisProfile(store,axisKey,imported.axes!);
  expect(loadAxisProfiles(store)[0].bindings).toEqual(imported.axes);
});

test("modern PlayStation trigger suggestions require exact driver convention and signature",()=>{
  const modern={...input,product:0x0ce6,version:0x8001};
  const state={buttons:[304,305,307,308,310,311,312,313,314,315,316,317,318].map(code=>({code,pressed:false})),
    axes:[0,1,2,3,4,5,16,17].map(code=>({code,value:code<16?128:0,minimum:code<16?0:-1,maximum:code<16?255:1,flat:0}))};
  expect(suggestedMapping(modern,state)!.axes.map(a=>[a.role,a.code])).toEqual([[0,0],[1,1],[2,3],[3,4],[4,2],[5,5],[6,16],[7,17]]);
  const suggestion=suggestedMapping(modern,state)!;
  expect(exportControllerProfile(mappingKey(modern,modern.unique,state,[modern])!,suggestion.buttons,suggestion.axes,0,state))
    .toBe(readFileSync("native/tests/fixtures/mapping-template-modern.txt","utf8"));
  expect(suggestedMapping({...modern,version:1},state)!.axes.map(a=>a.role)).toEqual([0,1,2,3,6,7]);
  expect(suggestedMapping(modern,{...state,buttons:[...state.buttons,{code:544,pressed:false}]})!.axes.map(a=>a.role)).toEqual([0,1,2,3,6]);
});
