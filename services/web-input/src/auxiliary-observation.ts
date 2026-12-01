/* Shared wire validator, usable by the ES5 service and app. No device I/O. */
export type AuxiliaryKind = "motion"|"touch";
export type MotionAxis = {code:number;value:number;minimum:number;maximum:number;resolution:number};
export type TouchContact = {slot:number;active:false}|{slot:number;active:true;x:number;y:number};
type Counts={frames:number;changedFrames:number;lost:number;resyncs:number};
export type AuxiliaryObservation=Counts&({kind:"motion";state:{axes:MotionAxis[]}}|
  {kind:"touch";state:{xmin:number;xmax:number;ymin:number;ymax:number;clicked:boolean;contacts:TouchContact[]}});

const record=(v:unknown):v is Record<string,unknown>=>!!v&&typeof v==="object"&&!Array.isArray(v);
const integer=(v:unknown,min:number,max:number):v is number=>typeof v==="number"&&isFinite(v)&&Math.floor(v)===v&&v>=min&&v<=max;
const i32=(v:unknown):v is number=>integer(v,-2147483648,2147483647);
export function parseAuxiliaryObservation(v:unknown,kind:AuxiliaryKind):AuxiliaryObservation|undefined {
  if(!record(v)||v.returnValue!==true||v.kind!==kind||!integer(v.frames,0,1024)||!integer(v.changedFrames,0,v.frames)||
     !integer(v.lost,0,1024)||!integer(v.resyncs,0,v.lost)||(v.lost!==0&&v.resyncs===0)||!record(v.state))return;
  const counts={frames:v.frames,changedFrames:v.changedFrames,lost:v.lost,resyncs:v.resyncs},s=v.state;
  if(kind==="motion"){
    if(!Array.isArray(s.axes)||(s.axes.length!==3&&s.axes.length!==6))return;
    const axes:MotionAxis[]=[];let mask=0,last=-1;
    for(const a of s.axes){
      if(!record(a)||!integer(a.code,0,5)||a.code<=last||!i32(a.value)||!i32(a.minimum)||!i32(a.maximum)||
         a.minimum>=a.maximum||!integer(a.resolution,0,2147483647))return;
      mask|=1<<a.code;last=a.code;
      axes.push({code:a.code,value:a.value,minimum:a.minimum,maximum:a.maximum,resolution:a.resolution});
    }
    if(mask!==7&&mask!==56&&mask!==63)return;
    return {...counts,kind,state:{axes}};
  }
  if(kind==="touch"){
    if(!i32(s.xmin)||!i32(s.xmax)||!i32(s.ymin)||!i32(s.ymax)||s.xmin>=s.xmax||s.ymin>=s.ymax||
       typeof s.clicked!=="boolean"||!Array.isArray(s.contacts)||s.contacts.length<1||s.contacts.length>2)return;
    const contacts:TouchContact[]=[];
    for(let i=0;i<s.contacts.length;i++){
      const c=s.contacts[i];
      if(!record(c)||c.slot!==i||typeof c.active!=="boolean")return;
      if(c.active){
        if(!integer(c.x,s.xmin,s.xmax)||!integer(c.y,s.ymin,s.ymax))return;
        contacts.push({slot:i,active:true,x:c.x,y:c.y});
      }else contacts.push({slot:i,active:false});
    }
    return {...counts,kind,state:{xmin:s.xmin,xmax:s.xmax,ymin:s.ymin,ymax:s.ymax,clicked:s.clicked,contacts}};
  }
}
