import {test,expect} from "@playwright/test";
import {runNative,type NativeExec} from "../services/web-input/src/native-transport";

const args=["--observe","event6","3","1118","654","272","Controller","","usb","/devices/test"];
const failed=(code:number|string)=>Object.assign(new Error("fixture"),{code});
async function fixture(request:string[],brokerError:Error|null,localError:Error|null=null) {
  const calls:{name:string,args:string[]}[]=[];
  const execute:NativeExec=(name,parameters,done)=>{
    calls.push({name,args:parameters.slice()});
    const broker=name==="gamepad-broker-client";
    done(broker?brokerError:localError,broker?"broker":"local");
  };
  const result=await new Promise<{error:Error|null,output:string}>(resolve=>runNative(execute,request,(error,output)=>resolve({error,output})));
  return {calls,result};
}
test("passive native operations use broker, but inventory and DS3 inspection remain local",async()=>{
  for(const op of ["--snapshot","--observe","--capabilities"]){
    const req=[op,...args.slice(1)];
    const f=await fixture(req,null);
    expect(f.calls).toEqual([{name:"gamepad-broker-client",args:req}]);
    expect(f.result).toEqual({error:null,output:"broker"});
  }
  for(const req of [[],["--ds3-inspect",...args.slice(1)]]){
    const f=await fixture(req,null);
    expect(f.calls).toEqual([{name:"gamepad-inventory",args:req}]);
  }
});
test("XInput recovery uses only the broker and never falls back",async()=>{
  for(const req of [["--xinput-inspect",...args.slice(1)],["--xinput-activate",...args.slice(1),"token"]]){
    const expected=req[0]==="--xinput-activate"?[...req,"confirmed","actuated"]:req;
    for(const error of [null,failed(3),failed(1)]){
      const f=await fixture(req,error);
      expect(f.calls).toEqual([{name:"gamepad-broker-client",args:expected}]);
    }
  }
  for(const req of [["--xinput-inspect"],["--xinput-activate",...args.slice(1)]]){
    const f=await fixture(req,null);
    expect(f.calls).toEqual([]);
    expect(f.result.error?.message).toBe("Invalid XInput request");
  }
});
test("Bluetooth DS3 diagnostic has one fixed broker-only command",async()=>{
  for(const error of [null,failed(3),failed(1)]){
    const f=await fixture(["--ds3-bt-scan"],error);
    expect(f.calls).toEqual([{name:"gamepad-broker-client",args:["--ds3-bt-scan"]}]);
    expect(f.result.error).toEqual(error);
  }
  expect((await fixture(["--ds3-bt-scan","extra"],null)).calls).toEqual([]);
});
test("only explicit missing-listener status falls back to local",async()=>{
  const f=await fixture(args,failed(3));
  expect(f.calls.map(c=>c.name)).toEqual(["gamepad-broker-client","gamepad-inventory"]);
  expect(f.result).toEqual({error:null,output:"local"});
  for(const code of [1,2,"3","ENOENT","EACCES","ETIMEDOUT"]){
    const g=await fixture(args,failed(code));
    expect(g.calls.map(c=>c.name)).toEqual(["gamepad-broker-client"]);
    expect(g.result.error).toMatchObject({code});
    expect(g.result.output).toBe("");
  }
});
test("fallback spawn failure is delivered without a second attempt",async()=>{
  const calls:string[]=[];
  const exec:NativeExec=(name,_,done)=>{
    calls.push(name);
    if(name==="gamepad-inventory")throw Error("spawn failure");
    done(failed(3),"");
  };
  const result=await new Promise<Error|null>(resolve=>runNative(exec,args,error=>resolve(error)));
  expect(result?.message).toBe("spawn failure");
  expect(calls).toEqual(["gamepad-broker-client","gamepad-inventory"]);
});

test("status distinguishes absent listener from other errors without fallback",async()=>{
  const absent=await fixture(["--status"],failed(3));
  expect(absent.calls).toEqual([{name:"gamepad-broker-client",args:["--status"]}]);
  expect(JSON.parse(absent.result.output)).toEqual({returnValue:true,mode:"absent"});
  for(const code of [1,2,"ENOENT","EACCES","ETIMEDOUT"]){
    const f=await fixture(["--status"],failed(code));
    expect(f.calls).toHaveLength(1);expect(f.result.error).toMatchObject({code});
  }
});

test("simultaneous capture never falls back to sequential snapshots",async()=>{
  const request=["--capture-window","1",...args.slice(1)];
  for(const error of [null,failed(3),failed(1)]){
    const f=await fixture(request,error);
    expect(f.calls).toEqual([{name:"gamepad-broker-client",args:request}]);
  }
  expect((await fixture(["--capture-window"],null)).calls).toEqual([]);
});

test("persistent capture requests are broker-only and reject malformed sessions",async()=>{
  const token="0123456789abcdef0123456789abcdef";
  for(const request of [["--capture-start","1",...args.slice(1)],["--capture-read",token],["--capture-read-compact",token],["--capture-stop",token]]){
    const f=await fixture(request,failed(3));expect(f.calls).toEqual([{name:"gamepad-broker-client",args:request}]);
  }
  expect((await fixture(["--capture-read","bad"],null)).calls).toEqual([]);
});

test("feedback simulation only uses broker with no fallback",async()=>{
  const token="0123456789abcdef0123456789abcdef";
  for(const req of [["--feedback-start"],["--feedback-read",token],["--feedback-pulse",token,"1","50","25","500","confirmed"]]){
    const f=await fixture(req,failed(3));
    expect(f.calls).toEqual([{name:"gamepad-broker-client",args:req}]);
  }
  expect((await fixture(["--feedback-unknown",token],null)).calls).toEqual([]);
});

test("one-shot synthetic pilot has exact broker-only transport",async()=>{
  const token="0123456789abcdef0123456789abcdef";
  for(const req of [["--feedback-pilot-prepare","rumble","0"],["--feedback-pilot-prepare","led","2"],["--feedback-pilot-arm",token,"confirmed"],["--feedback-pilot-fire",token,"confirmed"],["--feedback-pilot-status",token],["--feedback-pilot-cancel",token]]){
    const f=await fixture(req,failed(3));expect(f.calls).toEqual([{name:"gamepad-broker-client",args:req}]);
  }
  for(const req of [["--feedback-pilot-prepare","rumble","1"],["--feedback-pilot-fire",token,"false"],["--feedback-physical-fire",token,"confirmed"]])
    expect((await fixture(req,null)).calls).toEqual([]);
});

test("auxiliary windows are broker-only and reject additional arguments",async()=>{
  for(const op of ["--observe-motion","--observe-touch"]){
    const req=[op,...args.slice(1)];
    for(const error of [null,failed(1),failed(3)]){
      const f=await fixture(req,error);
      expect(f.calls).toEqual([{name:"gamepad-broker-client",args:req}]);
    }
    const f=await fixture([...req,"event10"],null);
    expect(f.calls).toHaveLength(0);
    expect(f.result.error?.message).toBe("Invalid auxiliary observation");
  }
});

test("DS3 recovery commands are broker-only and reject unsupported arguments",async()=>{
  const token="0123456789abcdef0123456789abcdef";
  for(const args of [["--ds3-bt-prepare","02:11:22:33:44:55","0005:054C:0268.0002"],["--ds3-bt-confirm",token,"confirmed","scope-acknowledged"],["--ds3-bt-verify",token],["--ds3-bt-cancel",token]]){
    for(const error of [null,failed(3),failed(1)]){
      const f=await fixture(args,error);expect(f.calls).toEqual([{name:"gamepad-broker-client",args}]);expect(f.result.error).toEqual(error);
    }
  }
  for(const args of [["--ds3-bt-confirm",token,"confirmed"],["--ds3-bt-verify","bad"],["--ds3-bt-bind","/sys"]])expect((await fixture(args,null)).calls).toEqual([]);
});
