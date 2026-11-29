import { defineConfig } from "@playwright/test";

const port = 4175;
const baseURL = "http://127.0.0.1:" + port;
export default defineConfig({
  testDir: ".",
  testMatch: "browser.spec.ts",
  reporter: "list",
  use: {
    baseURL,
    channel: process.env.PLAYWRIGHT_CHROME_CHANNEL || "chrome",
    viewport: { width: 1280, height: 720 },
  },
  webServer: {
    command: "npm run dev:mock -- --host 127.0.0.1 --port " + port + " --strictPort",
    url: baseURL,
    reuseExistingServer: false,
    timeout: 30000,
  },
});
