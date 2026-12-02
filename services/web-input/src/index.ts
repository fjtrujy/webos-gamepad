import Service from "webos-service";
import { execFile } from "child_process";
import { join } from "path";
import { registerInventoryService } from "./inventory-service";
import {runNative,type NativeDone} from "./native-transport";
import {registerDs3Helper,nodeHelperIo} from "./ds3-helper";

const service = new Service("com.fjtrujy.webosgamepad.service");
function execute(name:string,args: string[], done:NativeDone) {
  execFile(join(__dirname, name), args, {
    // The DS3 confirmation has multiple bounded Bluetooth status checks.
    // Leave time for the native client's 5-second deadline, not a retry.
    timeout: name==="gamepad-broker-client"&&args.length===4&&args[0]==="--ds3-bt-confirm"?5500:3000,
    maxBuffer: 256 * 1024,
    encoding: "utf8",
  }, (error, stdout) => done(error, stdout));
}
function run(args:string[],done:NativeDone){runNative(execute,args,done);}
registerInventoryService(service, done => run([], done), run);
registerDs3Helper(service, nodeHelperIo());
