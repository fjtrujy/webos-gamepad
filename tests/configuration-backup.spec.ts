import {test,expect} from "@playwright/test";
import {configKeys,exportConfiguration,parseConfiguration,restoreConfiguration,readRawConfig,backupCounts} from "../app/src/lib/configuration-backup";
import {PROFILE_KEY,storeProfiles,loadProfiles} from "../app/src/lib/profiles";
import {MAPPING_KEY,saveMapping} from "../app/src/lib/button-mapping";
import {saveCalibration} from "../app/src/lib/calibration";
import {saveAxisProfile} from "../app/src/lib/axis-profiles";
function storage(){
  const data=new Map<string,string>();
  return {getItem:(key:string)=>data.get(key)??null,setItem:(key:string,value:string)=>{data.set(key,value);},
    removeItem:(key:string)=>{data.delete(key);}};
}
const addr="02:00:00:00:00:01",key=addr+"/5/1356/616/1/304,305";
function populated(){
  const s=storage();
  storeProfiles(s,{version:1,entries:[{address:addr,slot:2}]});
  saveMapping(s,key,[{action:"South",code:304}]);
  const calibration={minimum:0,maximum:255,center:128,deadzone:5,inverted:false};
  saveCalibration(s,addr+"/5/1356/616/1/0",calibration);
  saveAxisProfile(s,key+"/0:0:255:0",[{...calibration,role:0,code:0}]);
  return s;
}
test("configuration backup round trips all four known categories, not unrelated settings",()=>{
  const source=populated();source.setItem("other","private");
  const text=exportConfiguration(source), target=storage();
  expect(text).not.toContain("private");
  expect(backupCounts(parseConfiguration(text))).toEqual([1,1,1,1]);
  target.setItem("other","keep");
  restoreConfiguration(target,text,readRawConfig(target));
  expect(exportConfiguration(target)).toBe(text);
  expect(target.getItem("other")).toBe("keep");
  expect(loadProfiles(target).entries[0].slot).toBe(2);
});
test("configuration restoration rejects malformed categories and stale baseline without writing",()=>{
  const s=populated(), before=readRawConfig(s),text=exportConfiguration(s);
  const invalid=JSON.parse(text);invalid.settings[MAPPING_KEY]="{}";
  expect(()=>restoreConfiguration(s,JSON.stringify(invalid),before)).toThrow();
  expect(readRawConfig(s)).toEqual(before);
  storeProfiles(s,{version:1,entries:[]});
  expect(()=>restoreConfiguration(s,text,before)).toThrow("Settings changed");
  expect(loadProfiles(s).entries).toEqual([]);
  expect(()=>parseConfiguration(text.replace('"version": 1','"version": 2'))).toThrow();
  const extra=JSON.parse(text);extra.settings.other="{}";
  expect(()=>parseConfiguration(JSON.stringify(extra))).toThrow();
});
test("configuration restoration rolls back synchronous write failure, including absent keys",()=>{
  const target=storage();target.setItem(PROFILE_KEY,'{"version":1,"entries":[]}');
  const before=readRawConfig(target),text=exportConfiguration(populated());
  let writes=0;
  const failing={...target,setItem:(key:string,value:string)=>{
    if(++writes===3)throw new Error("quota");
    target.setItem(key,value);
  }};
  expect(()=>restoreConfiguration(failing,text,before)).toThrow("previous settings restored");
  expect(readRawConfig(target)).toEqual(before);
  expect(configKeys.filter(k=>target.getItem(k)!==null)).toEqual([PROFILE_KEY]);
});
test("configuration refuses corrupt current storage and reports rollback failures",()=>{
  const target=storage(),text=exportConfiguration(populated());
  target.setItem(MAPPING_KEY,"corrupt");
  const before=readRawConfig(target);
  expect(()=>restoreConfiguration(target,text,before)).toThrow();
  expect(readRawConfig(target)).toEqual(before);
  target.removeItem(MAPPING_KEY);
  const failing={...target,setItem:()=>{throw new Error("write denied");},removeItem:()=>{throw new Error("rollback denied");}};
  expect(()=>restoreConfiguration(failing,text,readRawConfig(target))).toThrow("rollback failed");
});
