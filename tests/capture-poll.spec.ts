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
