/* ES5 / Node 0.12 compatible. The client never launches a privileged
 * process; the root pilot must be started separately by the operator. */
export type NativeDone = (error: Error | null, output: string) => void;
export type NativeExec = (name:string, args:string[], done:NativeDone) => void;
const passive = ["--snapshot","--observe","--capabilities"];

export function runNative(exec:NativeExec,args:string[],done:NativeDone):void {
  // Inventory is visible inside the service jail. USB commands retain
  // their existing explicitly guarded local-only behavior; the pilot
  // cannot forward them to root.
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
