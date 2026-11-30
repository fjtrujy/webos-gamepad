import {PROFILE_KEY,loadProfiles,type ProfileStorage} from "./profiles";
import {CALIBRATION_KEY,loadCalibrations} from "./calibration";
import {MAPPING_KEY,loadMappings} from "./button-mapping";
import {AXIS_PROFILE_KEY,loadAxisProfiles} from "./axis-profiles";

export const configKeys=[PROFILE_KEY,CALIBRATION_KEY,MAPPING_KEY,AXIS_PROFILE_KEY] as const;
export const MAX_BACKUP_LENGTH=256*1024;
type ConfigKey=typeof configKeys[number];
type RawConfig=Record<ConfigKey,string|null>;
export interface Backup {
  format:"webos-gamepad-settings";
  version:1;
  settings:RawConfig;
}
export interface RestoreStorage extends ProfileStorage {removeItem(key:string):void;}
export function readRawConfig(storage:ProfileStorage):RawConfig {
  const raw={} as RawConfig;
  for(const key of configKeys)raw[key]=storage.getItem(key);
  return raw;
}
function validate(raw:RawConfig):Backup {
  const reader:ProfileStorage={
    getItem:key=>raw[key as ConfigKey],
    setItem:()=>{throw new Error("Read-only validation");}
  };
  // Reuse the same validators as the live settings screens, then
  // serialize only recognized fields. Unknown data is never exported.
  return {format:"webos-gamepad-settings",version:1,settings:{
    [PROFILE_KEY]:JSON.stringify(loadProfiles(reader)),
    [CALIBRATION_KEY]:JSON.stringify(loadCalibrations(reader)),
    [MAPPING_KEY]:JSON.stringify({version:1,entries:loadMappings(reader)}),
    [AXIS_PROFILE_KEY]:JSON.stringify({version:1,entries:loadAxisProfiles(reader)})
  }};
}
export function exportConfiguration(storage:ProfileStorage):string {
  const text=JSON.stringify(validate(readRawConfig(storage)),null,2);
  if(text.length>MAX_BACKUP_LENGTH)throw new Error("Configuration backup too large");
  return text;
}
export function parseConfiguration(text:string):Backup {
  if(typeof text!=="string"||text.length>MAX_BACKUP_LENGTH)throw new Error("Configuration backup too large");
  const parsed=JSON.parse(text);
  if(!parsed||parsed.format!=="webos-gamepad-settings"||parsed.version!==1||
      !parsed.settings||typeof parsed.settings!=="object"||Array.isArray(parsed.settings)||
      Object.keys(parsed.settings).length!==configKeys.length||
      !configKeys.every(key=>Object.prototype.hasOwnProperty.call(parsed.settings,key)&&typeof parsed.settings[key]==="string"))
    throw new Error("Unsupported or incomplete configuration backup");
  return validate(parsed.settings);
}
export function backupCounts(backup:Backup):number[]{
  return configKeys.map(key=>JSON.parse(backup.settings[key]!).entries.length);
}
// localStorage has no multi-key transaction. On a synchronous failure,
// roll back every attempted key. A process crash or failed rollback
// cannot be made atomic; the caller must retain the previous export.
export function restoreConfiguration(storage:RestoreStorage,text:string,expected:RawConfig):void {
  const backup=parseConfiguration(text);
  const before=readRawConfig(storage);
  if(configKeys.some(key=>before[key]!==expected[key]))throw new Error("Settings changed; validate the backup again");
  // Refuse to replace corrupt current settings without a valid recovery copy.
  exportConfiguration(storage);
  const attempted:ConfigKey[]=[];
  try{
    for(const key of configKeys){
      attempted.push(key);
      storage.setItem(key,backup.settings[key]!);
    }
  }catch(_){
    let restored=true;
    for(const key of attempted.reverse()){
      try{
        if(before[key]===null)storage.removeItem(key);
        else storage.setItem(key,before[key]!);
      }catch(_){restored=false;}
    }
    if(!restored)throw new Error("Restore and rollback failed; settings may be partially replaced. Keep the previous backup.");
    throw new Error("Restore failed; previous settings restored");
  }
}
