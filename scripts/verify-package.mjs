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
const commands=["broker/status", "capture/read", "capture/start", "capture/stop", "ds3/helperLink", "ds3/helperStatus", "ds3/inspect", "ds3/recovery", "ds3/recoveryStatus", "feedback/pilotSimulation", "feedback/simulation", "health", "input/capabilities", "input/capture", "input/list", "input/motion", "input/observe", "input/snapshot", "input/touch", "xinput/initialize", "xinput/inspect"];
check(JSON.stringify(service.services[0].commands.map(command=>command.name).sort())===JSON.stringify(commands),"Unexpected LS2 command manifest");
check(commands.every(name=>/^(?:[A-Za-z0-9_]+\/)*[A-Za-z0-9_]+$/.test(name)),"LS2 method name incompatible with retail webOS 4");
check(!files.some(name => name.includes("com.superd22.bluetoothhid")), "Package would overwrite upstream");
const html = extract(appDir + "index.html").toString();
check(html.includes("vite-legacy-entry") && !/<script[^>]+type=["']module/.test(html),
  "Legacy browser entry missing");
const legacy = files.filter(name => name.startsWith(appDir + "assets/") && /-legacy\..*\.js$/.test(name));
check(legacy.length === 2, "Expected legacy entry and polyfills");
for (const name of legacy) {
  const code = extract(name).toString();
  parse(code, { ecmaVersion: 2016 });
  check(!/Simulation mode|Pairing rejected or failed|02:00:00:00:00:0|Simulate unplug and PS|Simulated feature reports|ds3-reconnect|DS3 activation simulation|Simulated activation result uncertain|Simulate DS3 activation|ds3-inactive|ds3-recovery-pilot|Reconnect policy simulation|Simulate reconnect policy|Run reconnect simulation|Feedback simulation lab|Simulate controller feedback|Start simulated rumble|DS3 host transaction simulation|Simulate DS3 host transaction|Fixture XInput clone|xinput-inactive|Simulate XInput initialization/.test(code),
    "Mock data leaked into production");
}
const serviceFiles = ["index.js", "inventory-service.js", "native-transport.js", "auxiliary-observation.js", "capture-history.js", "ds3-recovery-status.js", "ds3-helper.js", "package.json", "services.json"];
const packagedServiceJs=files.filter(name=>name.startsWith(serviceDir)&&/^[^/]+\.js$/.test(name.slice(serviceDir.length))).map(name=>name.slice(serviceDir.length)).sort();
check(JSON.stringify(packagedServiceJs)===JSON.stringify(serviceFiles.filter(name=>name.endsWith(".js")).sort()),
  "Unexpected top-level service JavaScript module set");
for (const name of serviceFiles.filter(name => name.endsWith(".js"))) {
  const code = extract(serviceDir + name).toString();
  parse(code, { ecmaVersion: 5 });
  check(!/rm -rf|chmod 0660|["']input\/(registerWeb|ensure|init)["']|["']web\/keydown["']/.test(code),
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
const clientPath = serviceDir + "gamepad-broker-client";
const client = extract(clientPath);
check(client.length >= 52 && client.readUInt32BE(0) === 0x7f454c46 &&
  client[4] === 1 && client[5] === 1 && client.readUInt16LE(18) === 40 &&
  (client.readUInt32LE(36) & 0xff000600) === 0x05000200,
  "Packaged broker client is not ARM EABI5 soft-float");
check(verbose.some(line => line.endsWith(clientPath) && /^-rwx/.test(line)),
  "Packaged broker client is not executable");
check(!files.some(name => /(^|\/)(gamepad-broker|gamepad-ds3-bt-broker|gamepad-ds3-bt-pilot)$/.test(name)), "Privileged broker leaked into application IPK");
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
  writeFileSync(fixture, `#!/bin/sh
case "$1" in
  --ds3-inspect)
    [ "$#" = 10 ] && [ "$2" = event7 ] && [ "$3" = 3 ] && [ "$4" = 1356 ] && [ "$5" = 616 ] || exit 1
    echo '{"returnValue":true,"controllerAddress":"02:00:00:00:00:07","previousHost":"00:00:00:00:00:00","writeEnabled":false}' ;;
  --observe)
    [ "$2" = event6 ] && [ "$3" = 3 ] && [ "$4" = 1118 ] && [ "$5" = 654 ] && [ "$6" = 272 ] || exit 1
    case "$1" in
      --observe) [ "$#" = 10 ] || exit 1; echo '{"returnValue":true,"frames":0,"changedFrames":0,"buttonTransitions":0,"lost":0,"state":{"returnValue":true,"buttons":[{"code":304,"pressed":false}],"axes":[]}}' ;;
    esac ;;
  '') echo '{"returnValue":true,"devices":[{"name":"Fixture gamepad","bus":3,"vendor":1118,"product":654,"version":272,"unique":"","physical":"usb-fixture","sysfs":"/devices/fixture/input/input6","event":"event6","joystick":"js0"}]}' ;;
  *) exit 1 ;;
esac
`);
  chmodSync(fixture, 0o755);
  // The broker transport is tested with a separate executable. With no
  // listener (exit 3), the previous unprivileged helper remains usable.
  const brokerFixture=join(smokeDir,"gamepad-broker-client");
  writeFileSync(brokerFixture,`#!/bin/sh
case "$1" in
  --snapshot)
    [ "$#" = 10 ] && [ "$2" = event6 ] && [ "$3" = 3 ] && [ "$4" = 1118 ] && [ "$5" = 654 ] || exit 1
    echo '{"returnValue":true,"buttons":[{"code":304,"pressed":true}],"axes":[]}' ;;
  --observe-motion)
    [ "$#" = 10 ] && [ "$2" = event9 ] && [ "$3" = 5 ] && [ "$4" = 1356 ] && [ "$5" = 3302 ] || exit 1
    echo '{"returnValue":true,"kind":"motion","frames":2,"changedFrames":1,"lost":0,"resyncs":0,"state":{"axes":[{"code":0,"value":10,"minimum":-100,"maximum":100,"resolution":10},{"code":1,"value":20,"minimum":-100,"maximum":100,"resolution":10},{"code":2,"value":30,"minimum":-100,"maximum":100,"resolution":10}]}}' ;;
  --observe-touch) exit 3 ;;
  --capabilities) exit 1 ;;
  --capture-window)
    [ "$#" = 11 ] && [ "$2" = 1 ] && [ "$3" = event6 ] && [ "$4" = 3 ] && [ "$5" = 1118 ] || exit 1
    echo '{"returnValue":true,"players":[{"slot":1,"status":"ready","frames":4,"changedFrames":2,"buttonTransitions":2,"lost":0,"saturated":false,"state":{"returnValue":true,"buttons":[{"code":304,"pressed":false}],"axes":[]}}]}' ;;
  --capture-start)
    [ "$#" = 11 ] && [ "$2" = 1 ] && [ "$3" = event6 ] || exit 1
    echo '{"returnValue":true,"session":"0123456789abcdef0123456789abcdef","encoding":"compact-v1"}' ;;
  --capture-read-compact)
    [ "$#" = 2 ] && [ "$2" = 0123456789abcdef0123456789abcdef ] || exit 1
    echo '{"returnValue":true,"encoding":"compact-v1","players":[{"slot":1,"status":"ready","frames":8,"changedFrames":4,"buttonTransitions":4,"lost":0,"saturated":false,"state":{"buttons":[[304,0]],"axes":[]},"buttonEdges":[[304,2,2]]}]}' ;;
  --capture-stop)
    [ "$#" = 2 ] && [ "$2" = 0123456789abcdef0123456789abcdef ] || exit 1
    echo '{"returnValue":true}' ;;
  --status) [ "$#" = 1 ] || exit 1; echo '{"returnValue":true,"mode":"passive","protocolVersion":2,"remainingMs":30000}' ;;
  --ds3-bt-scan) [ "$#" = 1 ] || exit 1; echo '{"returnValue":true,"writeEnabled":false,"candidates":[{"instance":"0005:054C:0268.0002","address":"02:11:22:33:44:55","driver":"unbound","inode":42}]}' ;;
  --ds3-bt-prepare) [ "$#" = 3 ] && [ "$2" = 02:11:22:33:44:55 ] && [ "$3" = 0005:054C:0268.0002 ] || exit 1; echo '{"returnValue":false,"errorCode":14,"errorText":"Recovery not armed"}' ;;
  --feedback-start) [ "$#" = 1 ] || exit 1; echo '{"returnValue":true,"simulation":true,"session":"0123456789abcdef0123456789abcdef"}' ;;
  --feedback-stop) [ "$#" = 2 ] && [ "$2" = 0123456789abcdef0123456789abcdef ] || exit 1; echo '{"returnValue":true,"simulation":true}' ;;
  --feedback-pilot-prepare) [ "$#" = 3 ] && [ "$2" = led ] && [ "$3" = 2 ] || exit 1; echo '{"returnValue":true,"simulation":true,"physicalVerified":false,"phase":"prepared","attempted":false,"adapterAttempted":false,"result":0,"cleanup":null,"quarantined":false,"motorActive":false,"ledMask":1,"challenge":"0123456789abcdef0123456789abcdef"}' ;;
  --feedback-pilot-arm) [ "$#" = 3 ] && [ "$2" = 0123456789abcdef0123456789abcdef ] && [ "$3" = confirmed ] || exit 1; echo '{"returnValue":true,"simulation":true,"physicalVerified":false,"phase":"armed","attempted":false,"adapterAttempted":false,"result":0,"cleanup":null,"quarantined":false,"motorActive":false,"ledMask":1,"session":"abcdef0123456789abcdef0123456789"}' ;;
  --feedback-pilot-fire) [ "$#" = 3 ] && [ "$2" = abcdef0123456789abcdef0123456789 ] && [ "$3" = confirmed ] || exit 1; echo '{"returnValue":true,"simulation":true,"physicalVerified":false,"phase":"observing","attempted":true,"adapterAttempted":true,"result":0,"cleanup":null,"quarantined":false,"motorActive":false,"ledMask":2}' ;;
  --feedback-pilot-cancel) [ "$#" = 2 ] && [ "$2" = abcdef0123456789abcdef0123456789 ] || exit 1; echo '{"returnValue":true,"simulation":true,"physicalVerified":false,"phase":"closed","attempted":true,"adapterAttempted":true,"result":0,"cleanup":0,"quarantined":false,"motorActive":false,"ledMask":1}' ;;
  --observe) exit 3 ;;
  --xinput-inspect)
    [ "$#" = 10 ] && [ "$2" = event6 ] && [ "$3" = 3 ] && [ "$4" = 1118 ] && [ "$5" = 654 ] && [ "$6" = 272 ] || exit 1
    echo '{"returnValue":true,"instance":"00000000-0000-0000-0000-000000000001:3:7:1:99","attempted":false}' ;;
  --xinput-activate)
    [ "$#" = 13 ] && [ "$2" = event6 ] && [ "$3" = 3 ] && [ "$4" = 1118 ] && [ "$5" = 654 ] && [ "$6" = 272 ] && [ "\u0024{11}" = '00000000-0000-0000-0000-000000000001:3:7:1:99' ] && [ "\u0024{12}" = confirmed ] && [ "\u0024{13}" = actuated ] || exit 1
    echo '{"returnValue":true,"status":"transferred"}' ;;
  *) exit 2 ;;
esac
`);
  chmodSync(brokerFixture,0o755);
  execFileSync(process.execPath, ["-e", `
    const assert = require("node:assert/strict");
    require("./index.js");
    const service = global.testService;
    assert.equal(service.id, "com.fjtrujy.webosgamepad.service");
    assert.deepEqual(Object.keys(service.handlers).sort(), ${JSON.stringify(commands)});
    service.handlers["input/snapshot"]({ sender: "unrelated.application", payload: {}, respond(result) {
      assert.equal(result.errorCode, 6);
    } });
    let responses = 0;
    process.on("exit", () => assert.equal(responses, 32));
    service.handlers["input/list"]({ sender: "com.fjtrujy.webosgamepad", payload: {}, respond(result) {
      assert.deepEqual(result, { returnValue: true, devices: [{name:"Fixture gamepad",bus:3,vendor:1118,product:654,version:272,unique:"",physical:"usb-fixture",sysfs:"/devices/fixture/input/input6",event:"event6",joystick:"js0"}] });
      responses++;
      console.log("Extracted service executed its adjacent helper successfully");
      service.handlers["ds3/inspect"]({ sender: "com.fjtrujy.webosgamepad", payload: {
        event: "event7", bus: 3, vendor: 1356, product: 616, version: 1,
        name: "Fixture DS3", unique: "", physical: "", sysfs: "/devices/fixture/input/input7"
      }, respond(inspected) {
        assert.deepEqual(inspected, {returnValue:true,controllerAddress:"02:00:00:00:00:07",previousHost:"00:00:00:00:00:00",writeEnabled:false});
        responses++;
        console.log("Extracted service verified read-only DS3 inspection arguments");
        const selected={event:"event6",bus:3,vendor:1118,product:654,version:272,name:"Controller",unique:"",physical:"usb-fixture",sysfs:"/devices/fixture/input/input9"};
        const instance="00000000-0000-0000-0000-000000000001:3:7:1:99";
        const consent={...selected,instance,confirmed:true,baselineActuated:true};
        const request=(method,payload)=>new Promise(resolve=>service.handlers[method]({sender:"com.fjtrujy.webosgamepad",payload,respond:resolve}));
        (async()=>{
          assert.equal((await request("xinput/initialize",consent)).errorCode,7);responses++;
          assert.deepEqual(await request("xinput/inspect",selected),{returnValue:true,instance,attempted:false});responses++;
          assert.equal((await request("input/observe",selected)).changedFrames,0);responses++;
          assert.deepEqual(await request("xinput/initialize",consent),{returnValue:true,status:"transferred"});responses++;
          assert.equal((await request("xinput/initialize",consent)).errorCode,7);responses++;
          console.log("Extracted service verified XInput consent, fixed arguments and replay rejection");
          assert.deepEqual(await request("input/snapshot",selected),{returnValue:true,buttons:[{code:304,pressed:true}],axes:[]});responses++;
          assert.equal((await request("input/capabilities",selected)).errorCode,3);responses++;
          const motion={...selected,event:"event9",bus:5,vendor:1356,product:3302};
          assert.equal((await request("input/motion",motion)).state.axes[2].value,30);responses++;
          assert.equal((await request("input/touch",motion)).errorCode,3);responses++;
          assert.equal((await request("input/motion",{...motion,child:"event10"})).errorCode,1);responses++;
          assert.deepEqual(await request("broker/status",{}),{returnValue:true,mode:"passive",protocolVersion:2,remainingMs:30000});responses++;
          assert.deepEqual(await request("ds3/recoveryStatus",{}),{returnValue:true,writeEnabled:false,candidates:[{instance:"0005:054C:0268.0002",address:"02:11:22:33:44:55",driver:"unbound"}]});responses++;
          assert.equal((await request("ds3/recoveryStatus",{path:"/sys"})).errorCode,1);responses++;
          assert.equal((await request("ds3/recovery",{action:"prepare",address:"02:11:22:33:44:55",instance:"0005:054C:0268.0002"})).errorCode,14);responses++;
          assert.equal((await request("ds3/recovery",{action:"confirm",token:"0123456789abcdef0123456789abcdef",confirmed:true,scopeAcknowledged:false})).errorCode,1);responses++;
          assert.deepEqual(await request("input/capture",{players:[{slot:1,input:selected}]}),{returnValue:true,players:[{slot:1,status:"ready",frames:4,changedFrames:2,buttonTransitions:2,lost:0,saturated:false,state:{returnValue:true,buttons:[{code:304,pressed:false}],axes:[]}}]});responses++;
          const started=await request("capture/start",{players:[{slot:1,input:selected}]});
          assert.deepEqual(started,{returnValue:true,session:"0123456789abcdef0123456789abcdef"});responses++;
          assert.deepEqual(await request("capture/read",{session:started.session}),{returnValue:true,players:[{slot:1,status:"ready",frames:8,changedFrames:4,buttonTransitions:4,lost:0,saturated:false,state:{returnValue:true,buttons:[{code:304,pressed:false}],axes:[]},buttonEdges:[[304,2,2]]}]});responses++;
          assert.deepEqual(await request("capture/stop",{session:started.session}),{returnValue:true});responses++;
          assert.equal((await request("capture/read",{session:started.session})).errorCode,1);responses++;
          const lab=await request("feedback/simulation",{action:"start"});
          assert.deepEqual(lab,{returnValue:true,simulation:true,session:"0123456789abcdef0123456789abcdef"});responses++;
          assert.equal((await request("feedback/simulation",{action:"pulse",session:lab.session,slot:1,strong:50,weak:25,duration:500,confirmed:false})).errorCode,1);responses++;
          assert.deepEqual(await request("feedback/simulation",{action:"stop",session:lab.session}),{returnValue:true,simulation:true});responses++;
          assert.equal((await request("feedback/simulation",{action:"read",session:lab.session})).errorCode,1);responses++;
          const prepared=await request("feedback/pilotSimulation",{action:"prepare",feature:"led",player:2});
          assert.equal(prepared.phase,"prepared");responses++;
          assert.equal((await request("feedback/pilotSimulation",{action:"arm",token:prepared.challenge,confirmed:false})).errorCode,1);responses++;
          const armed=await request("feedback/pilotSimulation",{action:"arm",token:prepared.challenge,confirmed:true});
          assert.equal(armed.phase,"armed");responses++;
          assert.equal((await request("feedback/pilotSimulation",{action:"fire",token:armed.session,confirmed:true})).ledMask,2);responses++;
          assert.equal((await request("feedback/pilotSimulation",{action:"fire",token:armed.session,confirmed:true})).errorCode,1);responses++;
          const closed=await request("feedback/pilotSimulation",{action:"cancel",token:armed.session});
          assert.equal(closed.cleanup,0);assert.equal(closed.ledMask,1);assert.equal(closed.physicalVerified,false);responses++;
          console.log("Extracted service verified broker success, missing-listener fallback and fail-closed errors");
        })().catch(error=>{console.error(error);process.exitCode=1;});
      } });
    } });
  `], { cwd: smokeDir, stdio: "inherit", timeout: 10000 });
} finally {
  rmSync(smokeDir, { recursive: true, force: true });
}
console.log("Verified development IPK: isolated namespace, legacy JS, restricted service, ARM helper and executable mode");
