import { test, expect } from "@playwright/test";

test("discover, pair, connect, disconnect and forget a controller", async ({ page }) => {
  const errors: string[] = [];
  page.on("pageerror", error => errors.push(error.message));
  await page.goto("/");
  await expect(page.getByText("Simulation mode: default")).toBeVisible();
  await expect(page.getByRole("group", { name: /^DualShock 3 02:/ })).toHaveCount(2);
  await page.getByRole("group", { name: "Add controller" }).click();
  await page.getByRole("button", { name: "DualSense", exact: true }).click();
  await expect(page.getByText("Successfully paired DualSense!")).toBeVisible();
  await page.getByRole("button", { name: "Back to devices" }).click();
  const card = page.getByRole("group", { name: /DualSense/ });
  await expect(card).toContainText("Bluetooth connected");
  await card.click();
  await card.getByRole("button", { name: "Disconnect" }).click();
  await expect(card.getByRole("button", { name: "Connect", exact: true })).toBeVisible();
  await card.getByRole("button", { name: "Connect", exact: true }).click();
  await expect(card.getByRole("button", { name: "Disconnect" })).toBeVisible();
  await card.getByRole("button", { name: "Unpair" }).click();
  await expect(card).toHaveCount(0);
  expect(errors).toEqual([]);
});

test("passkey confirmation and cancellation", async ({ page }) => {
  await page.goto("/?scenario=confirm");
  await page.getByRole("group", { name: "Add controller" }).click();
  await page.getByRole("button", { name: "DualSense", exact: true }).click();
  await expect(page.getByText("123456")).toBeVisible();
  await page.getByRole("button", { name: "Cancel" }).click();
  await page.getByRole("button", { name: "DualSense", exact: true }).click();
  await page.getByRole("button", { name: "Confirm", exact: true }).click();
  await expect(page.getByText("Successfully paired DualSense!")).toBeVisible();
});

test("failure and empty state are explicit", async ({ page }) => {
  await page.goto("/?scenario=pair-error");
  await page.getByRole("group", { name: "Add controller" }).click();
  await page.getByRole("button", { name: "DualSense", exact: true }).click();
  await expect(page.getByText("Could not pair DualSense")).toBeVisible();
  await expect(page.getByText("Pairing rejected or failed")).toBeVisible();
  await page.goto("/?scenario=empty");
  await expect(page.getByText("No known gamepads.")).toBeVisible();
  await page.goto("/?scenario=unavailable");
  await expect(page.getByRole("alert")).toContainText("Bluetooth adapter unavailable");
});

test("four-controller dashboard and keyboard navigation", async ({ page }) => {
  await page.goto("/?scenario=four");
  await expect(page.getByRole("group", { name: /02:00:00:00:00:/ })).toHaveCount(4);
  const add = page.getByRole("group", { name: "Add controller" });
  await add.focus();
  await page.keyboard.press("Enter");
  await expect(page.getByText("Pick a new device to sync with")).toBeVisible();
  await page.keyboard.press("Escape");
  await expect(page.getByText("Pick a new device to sync with")).toHaveCount(0);
});

test("native inventory identifies a USB controller and a Bluetooth cache miss", async ({ page }) => {
  await page.goto("/?scenario=usb");
  await expect(page.getByRole("group", { name: "Native USB DualShock 3" })).toBeVisible();
  await page.getByRole("button", { name: "Native input inventory" }).click();
  const inventory = page.getByRole("region", { name: "Native input inventory" });
  await expect(inventory.getByText("USB DualShock 3")).toBeVisible();
  await expect(page.getByText("USB | 054c:0268")).toBeVisible();
  await page.getByRole("button", { name: "Refresh", exact: true }).click();
  await expect(inventory.getByText("USB DualShock 3")).toBeVisible();
  await page.keyboard.press("Escape");
  await expect(page.getByRole("region", { name: "Native input inventory" })).toHaveCount(0);
  await page.goto("/?scenario=stale-cache");
  await page.getByRole("button", { name: "Native input inventory" }).click();
  await expect(inventory.getByText("Legacy Bluetooth DualShock 3")).toBeVisible();
  await expect(page.getByText("Bluetooth | 054c:0268")).toBeVisible();
  await page.goto("/?scenario=native-error");
  await page.getByRole("button", { name: "Native input inventory" }).click();
  await expect(page.getByRole("alert")).toContainText("Native inventory unavailable");
});

test("native-only controller tester samples independent controls and closes", async ({ page }) => {
  await page.goto("/?scenario=usb");
  const card = page.getByRole("group", { name: "Native USB DualShock 3" });
  await card.getByRole("button", { name: "Test input" }).click();
  const tester = page.getByRole("region", { name: "Controller input tester" });
  await expect(tester.getByText("Simulated input sequence", { exact: false })).toBeVisible();
  await expect(tester.getByRole("status")).toContainText("Control changes observed");
  await expect(tester.getByRole("meter", { name: "X", exact: true })).toBeVisible();
  await page.keyboard.press("Escape");
  await expect(tester).toHaveCount(0);
});
