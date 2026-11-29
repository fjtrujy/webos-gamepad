import { defineConfig } from "@playwright/test";

export default defineConfig({
  testDir: ".",
  testMatch: "management.spec.ts",
  reporter: "list",
});
