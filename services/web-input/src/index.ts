import Service from "webos-service";
import { execFile } from "child_process";
import { join } from "path";
import { registerInventoryService } from "./inventory-service";

const service = new Service("com.fjtrujy.webosgamepad.service");
registerInventoryService(service, done => {
  execFile(join(__dirname, "gamepad-inventory"), [], {
    timeout: 3000,
    maxBuffer: 256 * 1024,
    encoding: "utf8",
  }, (error, stdout) => done(error, stdout));
});
