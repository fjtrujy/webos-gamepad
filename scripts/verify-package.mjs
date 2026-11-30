import { execFileSync } from "node:child_process";
import { chmodSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { parse } from "acorn";

const file = process.argv[2];
if (!file) throw new Error("Usage: node scripts/verify-package.mjs <ipk>");
const appId = "com.fjtrujy.webosgamepad";
const serviceId = appId + ".service";
const appDir = "usr/palm/applications/" + appId + "/";
const serviceDir = "usr/palm/services/" + serviceId + "/";
const data = execFileSync("ar", ["-p", file, "data.tar.gz"], { maxBuffer: 32 * 1024 * 1024 });
function tar(args) {
  return execFileSync("tar", args, { input: data, maxBuffer: 32 * 1024 * 1024 });
}
const files = tar(["-tzf", "-"]).toString().trim().split("\n");
function check(condition, message) {
  if (!condition) throw new Error(message);
}
function extract(name) {
  check(files.includes(name), "Missing packaged file: " + name);
  return tar(["-xOzf", "-", name]);
}
const app = JSON.parse(extract(appDir + "appinfo.json"));
const service = JSON.parse(extract(serviceDir + "services.json"));
const servicePackage = JSON.parse(extract(serviceDir + "package.json"));
check(app.id === appId && service.id === serviceId && servicePackage.name === serviceId,
  "Package namespace mismatch");
check(!files.some(name => name.includes("com.superd22.bluetoothhid")), "Package would overwrite upstream");
const html = extract(appDir + "index.html").toString();
check(html.includes("vite-legacy-entry") && !/<script[^>]+type=["']module/.test(html),
  "Legacy browser entry missing");
const legacy = files.filter(name => name.startsWith(appDir + "assets/") && /-legacy\..*\.js$/.test(name));
check(legacy.length === 2, "Expected legacy entry and polyfills");
for (const name of legacy) {
  const code = extract(name).toString();
  parse(code, { ecmaVersion: 2016 });
  check(!/Simulation mode|Pairing rejected or failed|02:00:00:00:00:0|Simulate unplug and PS|Simulated feature reports|ds3-reconnect|DS3 activation simulation|Simulated activation result uncertain|Simulate DS3 activation|ds3-inactive|Reconnect policy simulation|Simulate reconnect policy|Run reconnect simulation|Feedback simulation lab|Simulate controller feedback|Start simulated rumble|DS3 host transaction simulation|Simulate DS3 host transaction/.test(code),
    "Mock data leaked into production");
}
const serviceFiles = ["index.js", "inventory-service.js", "package.json", "services.json"];
for (const name of serviceFiles.filter(name => name.endsWith(".js"))) {
  const code = extract(serviceDir + name).toString();
  parse(code, { ecmaVersion: 5 });
  check(!/rm -rf|chmod 0660|input\/registerWeb|input\/ensure|input\/init|web\/keydown/.test(code),
    "Unsafe legacy service endpoint present");
}
const nativePath = serviceDir + "gamepad-inventory";
const native = extract(nativePath);
check(native.length >= 52 && native.readUInt32BE(0) === 0x7f454c46 &&
  native[4] === 1 && native[5] === 1 && native.readUInt16LE(18) === 40 &&
  (native.readUInt32LE(36) & 0xff000600) === 0x05000200,
  "Packaged helper is not ARM EABI5 soft-float");
const verbose = tar(["-tvzf", "-"]).toString().split("\n");
check(verbose.some(line => line.endsWith(nativePath) && /^-rwx/.test(line)),
  "Packaged native helper is not executable");
check(readFileSync(file).length > 0, "Empty IPK");

// Execute the extracted service using a fake LS2 registrar and a host-side
// helper fixture. This verifies real Node module paths and execFile behavior
// without executing the ARM binary or touching input devices.
const smokeDir = mkdtempSync(join(tmpdir(), "webos-gamepad-service-"));
try {
  for (const name of serviceFiles) writeFileSync(join(smokeDir, name), extract(serviceDir + name));
  const fakeModule = join(smokeDir, "node_modules/webos-service");
  mkdirSync(fakeModule, { recursive: true });
  writeFileSync(join(fakeModule, "index.js"), `
    module.exports = function (id) {
      global.testService = { id: id, handlers: {} };
      this.register = function (name, handler) { global.testService.handlers[name] = handler; };
    };
  `);
  const fixture = join(smokeDir, "gamepad-inventory");
  writeFileSync(fixture, '#!/bin/sh\nif [ "$1" = "--ds3-inspect" ]; then\n  [ "$#" = 10 ] && [ "$2" = "event7" ] && [ "$3" = "3" ] && [ "$4" = "1356" ] && [ "$5" = "616" ] || exit 1\n  printf \'%s\\n\' \'{"returnValue":true,"controllerAddress":"02:00:00:00:00:07","previousHost":"00:00:00:00:00:00","writeEnabled":false}\'\nelse\n  printf \'%s\\n\' \'{"returnValue":true,"devices":[{"name":"Fixture gamepad"}]}\'\nfi\n');
  chmodSync(fixture, 0o755);
  execFileSync(process.execPath, ["-e", `
    const assert = require("node:assert/strict");
    require("./index.js");
    const service = global.testService;
    assert.equal(service.id, "com.fjtrujy.webosgamepad.service");
    assert.deepEqual(Object.keys(service.handlers).sort(), ["ds3/inspect", "health", "input/capabilities", "input/list", "input/observe", "input/snapshot"]);
    service.handlers["input/snapshot"]({ sender: "unrelated.application", payload: {}, respond(result) {
      assert.equal(result.errorCode, 6);
    } });
    let responses = 0;
    process.on("exit", () => assert.equal(responses, 2));
    service.handlers["input/list"]({ sender: "com.fjtrujy.webosgamepad", payload: {}, respond(result) {
      assert.deepEqual(result, { returnValue: true, devices: [{ name: "Fixture gamepad" }] });
      responses++;
      console.log("Extracted service executed its adjacent helper successfully");
      service.handlers["ds3/inspect"]({ sender: "com.fjtrujy.webosgamepad", payload: {
        event: "event7", bus: 3, vendor: 1356, product: 616, version: 1,
        name: "Fixture DS3", unique: "", physical: "", sysfs: "/devices/fixture/input/input7"
      }, respond(inspected) {
        assert.deepEqual(inspected, {returnValue:true,controllerAddress:"02:00:00:00:00:07",previousHost:"00:00:00:00:00:00",writeEnabled:false});
        responses++;
        console.log("Extracted service verified read-only DS3 inspection arguments");
      } });
    } });
  `], { cwd: smokeDir, stdio: "inherit", timeout: 10000 });
} finally {
  rmSync(smokeDir, { recursive: true, force: true });
}
console.log("Verified development IPK: isolated namespace, legacy JS, read-only service, ARM helper and executable mode");
