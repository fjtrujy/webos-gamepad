import { defineConfig } from "@playwright/test";

export default defineConfig({
  testDir: ".",
  testMatch: ["management.spec.ts", "inventory-service.spec.ts"],
  reporter: "list",
});
