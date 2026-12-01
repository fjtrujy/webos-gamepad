import {test,expect} from "@playwright/test";
import {initialCapturePoll,updateCapturePoll} from "../app/src/lib/capture-poll";
import type {CaptureReading} from "../app/src/lib/management";
const row:CaptureReading={slot:1,status:"ready",frames:4,changedFrames:2,buttonTransitions:2,lost:0,saturated:false,state:{buttons:[{code:304,pressed:false}],axes:[]}};
test("quiet persistent capture backs off without losing counters or replacing an unchanged snapshot",()=>{
  let poll=updateCapturePoll(initialCapturePoll(),[row]);
  const state=poll.readings[0].state;
  expect(poll.delay).toBe(200);
  for(let n=1;n<=6;n++){
    poll=updateCapturePoll(poll,[{...row,frames:4+n,state:{buttons:[{code:304,pressed:false}],axes:[]}}]);
    expect(poll.readings[0].state).toBe(state);
    expect(poll.readings[0].capture?.frames).toBe(4+n);
    expect(poll.delay).toBe(n>=6?800:n>=3?400:200);
  }
  const old=poll.readings;
  poll=updateCapturePoll(poll,[{...row,frames:10}]);expect(poll.readings).toBe(old);
  // Brief press/release between polls is still activity, even if the
  // final button state has not changed.
  poll=updateCapturePoll(poll,[{...row,frames:12,changedFrames:4,buttonTransitions:4}]);
  expect(poll.delay).toBe(200);expect(poll.readings[0].state).toBe(state);
});
test("loss, terminal disconnect and invalid histories never retain a ready snapshot",()=>{
  let poll=updateCapturePoll(initialCapturePoll(),[row]);
  expect(()=>updateCapturePoll(poll,[{...row,frames:3}])).toThrow();
  poll=updateCapturePoll(poll,[{...row,status:"lost",lost:1,state:null}]);
  expect(poll.readings[0].state).toBeUndefined();expect(poll.delay).toBe(200);
  for(let n=0;n<8;n++)poll=updateCapturePoll(poll,[{...row,status:"lost",lost:1,state:null}]);
  expect(poll.delay).toBe(200);
  poll=updateCapturePoll(poll,[{...row,status:"disconnected",lost:1,state:null}]);
  expect(()=>updateCapturePoll(poll,[{...row,lost:1}])).toThrow();
});
test("capture history rejects impossible counts, slot changes and unaccounted button edges",()=>{
  const poll=updateCapturePoll(initialCapturePoll(),[row]);
  const pressed={buttons:[{code:304,pressed:true}],axes:[]};
  for(const candidate of [
    {...row,slot:2}, {...row,frames:5,changedFrames:4},
    {...row,frames:5,changedFrames:3,buttonTransitions:4},
    {...row,frames:5,changedFrames:3,buttonTransitions:3},
    {...row,frames:5,changedFrames:3,state:pressed},
    {...row,status:"lost" as const,state:null},
    {...row,saturated:true}
  ])expect(()=>updateCapturePoll(poll,[candidate])).toThrow();
  expect(()=>updateCapturePoll(poll,[])).toThrow();
  expect(()=>updateCapturePoll(poll,[row,row])).toThrow();
  expect(updateCapturePoll(poll,[{...row,frames:5,changedFrames:3,buttonTransitions:3,state:pressed}]).readings[0].state).toEqual(pressed);
  const lost=updateCapturePoll(poll,[{...row,status:"lost",lost:1,state:null}]);
  expect(()=>updateCapturePoll(lost,[{...row,lost:1,state:{buttons:[{code:305,pressed:false}],axes:[]}}])).toThrow();
  expect(updateCapturePoll(lost,[{...row,lost:1,state:pressed}]).readings[0].state).toEqual(pressed);
  const gone=updateCapturePoll(lost,[{...row,status:"disconnected",lost:1,state:null}]);
  expect(()=>updateCapturePoll(gone,[{...row,status:"disconnected",lost:1,frames:5,state:null}])).toThrow();
});
test("a saturated loss counter does not exempt other counters from validation",()=>{
  const max=0xffffffff;
  const saturated={...row,saturated:true,lost:max};
  const poll=updateCapturePoll(initialCapturePoll(),[saturated]);
  expect(()=>updateCapturePoll(poll,[{...saturated,changedFrames:3}])).toThrow();
  expect(()=>updateCapturePoll(poll,[{...saturated,saturated:false}])).toThrow();
  const next=updateCapturePoll(poll,[{...saturated,status:"lost",state:null}]);
  expect(next.readings[0].state).toBeUndefined();
  const full=updateCapturePoll(initialCapturePoll(),[{...row,frames:max,changedFrames:max,buttonTransitions:max,saturated:true}]);
  expect(updateCapturePoll(full,[{...row,frames:max,changedFrames:max,buttonTransitions:max,saturated:true,state:{buttons:[{code:304,pressed:true}],axes:[]}}]).readings[0].state?.buttons[0].pressed).toBe(true);
});
test("per-button counters account for short pulses, pin schema and reject direction errors",()=>{
  const withEdges:CaptureReading={...row,buttonEdges:[[304,1,1]]};
  const poll=updateCapturePoll(initialCapturePoll(),[withEdges]);
  const next=updateCapturePoll(poll,[{...withEdges,frames:6,changedFrames:4,buttonTransitions:4,buttonEdges:[[304,2,2]]}]);
  expect(next.readings[0].capture?.buttonEdges).toEqual([[304,2,2]]);
  for(const candidate of [
    {...row}, {...withEdges,buttonEdges:[[305,1,1]]}, {...withEdges,buttonEdges:[[304,2,1]]},
    {...withEdges,frames:6,changedFrames:4,buttonTransitions:4,buttonEdges:[[304,3,1]]},
    {...withEdges,frames:6,changedFrames:4,buttonTransitions:4,buttonEdges:[[304,0,4]],lost:1},
    {...withEdges,frames:5,changedFrames:3,buttonTransitions:3,buttonEdges:[[304,1,2]],state:{buttons:[{code:304,pressed:true}],axes:[]}}
  ])expect(()=>updateCapturePoll(poll,[candidate as CaptureReading])).toThrow();
  const lost=updateCapturePoll(next,[{...withEdges,frames:6,changedFrames:4,buttonTransitions:4,buttonEdges:[[304,2,2]],status:"lost",lost:1,state:null}]);
  expect(lost.readings[0].state).toBeUndefined();
  expect(()=>updateCapturePoll(lost,[{...withEdges,frames:6,changedFrames:4,buttonTransitions:4,buttonEdges:[[305,2,2]],status:"lost",lost:1,state:null}])).toThrow();
  const recovered=updateCapturePoll(lost,[{...withEdges,frames:6,changedFrames:4,buttonTransitions:4,buttonEdges:[[304,2,2]],lost:1,state:{buttons:[{code:304,pressed:true}],axes:[]}}]);
  expect(recovered.readings[0].state?.buttons[0].pressed).toBe(true);
});
