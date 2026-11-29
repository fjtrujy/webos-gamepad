import { defineConfig } from "@playwright/test";

export default defineConfig({
  testDir: ".",
  testMatch: ["management.spec.ts", "inventory-service.spec.ts", "controller-identity.spec.ts", "profiles.spec.ts", "calibration.spec.ts"],
  reporter: "list",
});
