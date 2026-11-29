import { spawnSync } from "node:child_process";
import { copyFileSync, mkdirSync, rmSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { join } from "node:path";

const root = fileURLToPath(new URL("../", import.meta.url));
const output = join(root, "dist/services/web-input");
// Only clear the generated service directory, never the source or app.
rmSync(output, { recursive: true, force: true });
mkdirSync(output, { recursive: true });
const result = spawnSync(process.execPath, [
  join(root, "node_modules/typescript/bin/tsc"),
  "-p", join(root, "services/web-input/tsconfig.json")
], { cwd: root, stdio: "inherit" });
if (result.error) throw result.error;
if (result.status !== 0) throw new Error("Service compilation failed");
for (const name of ["package.json", "services.json"]) {
  copyFileSync(join(root, "services/web-input", name), join(output, name));
}
