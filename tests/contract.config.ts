import { defineConfig } from "@playwright/test";

export default defineConfig({
  testDir: ".",
  testMatch: ["management.spec.ts", "inventory-service.spec.ts", "native-transport.spec.ts", "controller-identity.spec.ts", "profiles.spec.ts", "calibration.spec.ts", "ds3-activation.spec.ts", "xinput-initialization.spec.ts", "discovery.spec.ts", "button-mapping.spec.ts", "pairing-owner.spec.ts", "reconnect-policy.spec.ts", "capability-monitor.spec.ts", "capture-poll.spec.ts", "feedback-simulation.spec.ts", "remote-navigation.spec.ts", "ds3-pairing-simulation.spec.ts", "configuration-backup.spec.ts", "diagnostic-report.spec.ts", "localization.spec.ts", "ds3-helper.spec.ts"],
  reporter: "list",
});
