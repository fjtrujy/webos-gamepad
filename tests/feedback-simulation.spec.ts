import {test,expect} from "@playwright/test";
import {FeedbackSimulation} from "../app/src/lib/feedback-simulation";
function fixture(){return new FeedbackSimulation([
  {id:"a",name:"A",playerLeds:true,rumble:true},
  {id:"b",name:"B",playerLeds:true,rumble:true},
  {id:"c",name:"C",playerLeds:false,rumble:true},
  {id:"d",name:"D",playerLeds:false,rumble:false}
]);}
test("LED reservations are isolated and cannot steal a player's assignment",()=>{
  const f=fixture();f.setPlayer("a",1);f.setPlayer("b",2);
  expect(()=>f.setPlayer("b",1)).toThrow("already assigned");
  expect(()=>f.setPlayer("c",3)).toThrow("unavailable");
  expect(f.snapshot().map(s=>s.player)).toEqual([1,2,0,0]);
  f.setConnected("a",false);f.setPlayer("b",1);
  expect(f.snapshot().map(s=>s.player)).toEqual([0,1,0,0]);
});
test("rumble is bounded, independent and expires without extending an active pulse",()=>{
  const f=fixture();f.pulse("a",25,50,500,1000);f.pulse("b",100,0,1000,1000);
  expect(()=>f.pulse("a",50,50,500,1100)).toThrow("Stop the current pulse");
  f.tick(1500);
  expect(f.snapshot().map(s=>s.low)).toEqual([0,100,0,0]);
  f.tick(2000);expect(f.snapshot().every(s=>!s.until)).toBe(true);
  for(const [low,high,duration] of [[-1,0,500],[0,101,500],[0,0,500],[50,50,2001],[50,50,0]])
    expect(()=>f.pulse("a",low,high,duration,2000)).toThrow();
  expect(()=>f.pulse("d",50,50,500,2000)).toThrow();
});
test("disconnect, stop and reset clear feedback state and snapshots cannot mutate it",()=>{
  const f=fixture();f.setPlayer("a",1);f.pulse("a",50,50,1000,0);f.pulse("c",20,10,1000,0);
  f.snapshot()[0].player=4;expect(f.snapshot()[0].player).toBe(1);
  f.setConnected("a",false);
  expect(f.snapshot()[0]).toMatchObject({connected:false,player:0,low:0,high:0,until:0});
  expect(()=>f.pulse("a",50,50,500,0)).toThrow();
  f.setConnected("a",true);expect(f.snapshot()[0].player).toBe(0);
  f.stop("c");f.setPlayer("b",2);f.reset();
  expect(f.snapshot().every(s=>!s.player&&!s.low&&!s.high&&!s.until)).toBe(true);
});
