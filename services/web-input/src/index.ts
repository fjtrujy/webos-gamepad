import Service from "webos-service";
import { execFile } from "child_process";
import { join } from "path";
import { registerInventoryService } from "./inventory-service";
import {runNative,type NativeDone} from "./native-transport";

const service = new Service("com.fjtrujy.webosgamepad.service");
function execute(name:string,args: string[], done:NativeDone) {
  execFile(join(__dirname, name), args, {
    timeout: 3000,
    maxBuffer: 256 * 1024,
    encoding: "utf8",
  }, (error, stdout) => done(error, stdout));
}
function run(args:string[],done:NativeDone){runNative(execute,args,done);}
registerInventoryService(service, done => run([], done), run);
