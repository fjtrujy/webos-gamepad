/* ES5 / Node 0.12 compatible. The client never launches a privileged
 * process; the root pilot must be started separately by the operator. */
export type NativeDone = (error: Error | null, output: string) => void;
export type NativeExec = (name:string, args:string[], done:NativeDone) => void;
const passive = ["--snapshot","--observe","--capabilities"];

export function runNative(exec:NativeExec,args:string[],done:NativeDone):void {
  if(args[0]==="--ds3-bt-scan"){
    if(args.length!==1){done(new Error("Invalid DS3 diagnostic request"),"");return;}
    exec("gamepad-broker-client",args,done);return;
  }
  if(args[0]&&args[0].indexOf("--ds3-bt-")===0){
    const op=args[0],token=/^[0-9a-f]{32}$/;
    const valid=op==="--ds3-bt-prepare"?args.length===3&&/^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(args[1])&&/^0005:054C:0268\.[0-9A-Fa-f]{4,8}$/.test(args[2]):
      op==="--ds3-bt-confirm"?args.length===4&&token.test(args[1])&&args[2]==="confirmed"&&args[3]==="scope-acknowledged":
      (op==="--ds3-bt-verify"||op==="--ds3-bt-cancel")&&args.length===2&&token.test(args[1]);
    if(!valid){done(new Error("Invalid DS3 recovery command"),"");return;}
    exec("gamepad-broker-client",args,done);return;
  }
  if(args[0]&&args[0].indexOf("--feedback-pilot-")===0){
    const op=args[0],token=/^[0-9a-f]{32}$/;
    const valid=op==="--feedback-pilot-prepare"?args.length===3&&((args[1]==="rumble"&&args[2]==="0")||(args[1]==="led"&&/^[1-4]$/.test(args[2]))):
      (op==="--feedback-pilot-arm"||op==="--feedback-pilot-fire")?args.length===3&&token.test(args[1])&&args[2]==="confirmed":
      (op==="--feedback-pilot-status"||op==="--feedback-pilot-cancel")&&args.length===2&&token.test(args[1]);
    if(!valid){done(new Error("Invalid synthetic pilot command"),"");return;}
    exec("gamepad-broker-client",args,done);return;
  }
  if(args[0]&&args[0].indexOf("--feedback-")===0){
    const sizes:Record<string,number>={"--feedback-start":1,"--feedback-read":2,"--feedback-stop":2,"--feedback-disconnect":3,"--feedback-player":5,"--feedback-pulse":7};
    if(!Object.prototype.hasOwnProperty.call(sizes,args[0])||args.length!==sizes[args[0]]||(args.length>1&&!/^[0-9a-f]{32}$/.test(args[1]))){done(new Error("Invalid feedback simulation request"),"");return;}
    exec("gamepad-broker-client",args,done);return;
  }
  if(args[0]==="--capture-window"||args[0]==="--capture-start"){
    if(args.length<11||args.length>41||(args.length-1)%10!==0){done(new Error("Invalid capture request"),"");return;}
    exec("gamepad-broker-client",args,done);return;
  }
  if(args[0]==="--capture-read"||args[0]==="--capture-read-compact"||args[0]==="--capture-stop"){
    if(args.length!==2||!/^[0-9a-f]{32}$/.test(args[1])){done(new Error("Invalid capture session"),"");return;}
    exec("gamepad-broker-client",args,done);return;
  }
  if(args.length===1&&args[0]==="--status"){
    exec("gamepad-broker-client",args,(error,output)=>{
      if(error&&(error as Error & {code?:number|string}).code===3)
        done(null,'{"returnValue":true,"mode":"absent"}');
      else done(error,output);
    });
    return;
  }
  // The registrar independently validates the two confirmation flags
  // before requesting activation. The broker owns its own native consent
  // and observation history, and must be explicitly recovery-enabled.
  if(args[0]==="--xinput-inspect"||args[0]==="--xinput-activate"){
    if(args.length!==(args[0]==="--xinput-inspect"?10:11)){
      done(new Error("Invalid XInput request"),"");return;
    }
    const request=args[0]==="--xinput-activate"?args.concat(["confirmed","actuated"]):args;
    exec("gamepad-broker-client",request,done);
    return; // Never fall back for USB recovery, even when no listener exists.
  }
  if(args[0]==="--observe-motion"||args[0]==="--observe-touch"){
    if(args.length!==10){done(new Error("Invalid auxiliary observation"),"");return;}
    exec("gamepad-broker-client",args,done);
    return; // Scope verification and bounded capture belong to the authenticated broker.
  }
  // Inventory and DS3 inspection retain the unprivileged local path.
  if(args.length!==10 || passive.indexOf(args[0])<0){
    exec("gamepad-inventory",args,done);
    return;
  }
  exec("gamepad-broker-client",args,(error,output)=>{
    if(!error){done(null,output);return;}
    // Only absence of a listening socket permits the existing unprivileged
    // path. Authentication, timeout and malformed-response errors must
    // never silently switch transport. No retries on the broker.
    if((error as Error & {code?:number|string}).code===3){
      try { exec("gamepad-inventory",args,done); }
      catch(failure){done(failure as Error,"");}
      return;
    }
    done(error,"");
  });
}
