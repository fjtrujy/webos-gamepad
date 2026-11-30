import { spawnSync } from "node:child_process";
import { chmodSync, copyFileSync, readFileSync } from "node:fs";
import { resolve } from "node:path";

function run(command, args) {
  const result = spawnSync(command, args, { stdio: "inherit" });
  if (result.error) throw result.error;
  if (result.status !== 0) throw new Error(command + " failed: " + result.status);
}

if (!process.env.WEBOS_NATIVE_BINARY) {
  run("sh", ["scripts/build-webos-native.sh"]);
}
const helper = resolve(process.env.WEBOS_NATIVE_BINARY || "build/webos/gamepad-inventory");
const binary = readFileSync(helper);
if (binary.length < 52 || binary.readUInt32BE(0) !== 0x7f454c46 ||
    binary[4] !== 1 || binary[5] !== 1 || binary.readUInt16LE(18) !== 40 ||
    (binary.readUInt32LE(36) & 0xff000600) !== 0x05000200) {
  throw new Error("Native helper is not a little-endian ARM EABI5 soft-float ELF");
}

const destination = "dist/services/web-input/gamepad-inventory";
copyFileSync(helper, destination);
chmodSync(destination, 0o755);
const brokerClient = resolve(process.env.WEBOS_BROKER_CLIENT_BINARY || "build/webos/gamepad-broker-client");
const client = readFileSync(brokerClient);
if (client.length < 52 || client.readUInt32BE(0) !== 0x7f454c46 ||
    client[4] !== 1 || client[5] !== 1 || client.readUInt16LE(18) !== 40 ||
    (client.readUInt32LE(36) & 0xff000600) !== 0x05000200) {
  throw new Error("Broker client is not an ARM EABI5 soft-float ELF");
}
copyFileSync(brokerClient, "dist/services/web-input/gamepad-broker-client");
chmodSync("dist/services/web-input/gamepad-broker-client", 0o755);
run("npx", ["--no-install", "ares-package", "./dist/app", "./dist/services/web-input", "-o", "dist/"]);
const app = JSON.parse(readFileSync("dist/app/appinfo.json", "utf8"));
run(process.execPath, ["scripts/verify-package.mjs", "dist/" + app.id + "_" + app.version + "_all.ipk"]);
