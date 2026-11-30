import {test,expect} from "@playwright/test";
import {directionalIndex} from "../app/src/lib/remote-navigation";
const rect=(x:number,y:number)=>({left:x,right:x+30,top:y,bottom:y+30});
test("directional navigation favors aligned candidates and stable ties",()=>{
  const origin=rect(100,100);
  const others=[rect(135,180),rect(170,100),rect(60,100),rect(100,50),rect(170,100)];
  expect(directionalIndex(origin,others,"right")).toBe(1);
  expect(directionalIndex(origin,others,"left")).toBe(2);
  expect(directionalIndex(origin,others,"up")).toBe(3);
  expect(directionalIndex(origin,[rect(80,100)],"right")).toBe(-1);
});
