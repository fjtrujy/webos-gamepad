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
  await expect(add).toBeFocused();
});

test("remote arrows, modal focus confinement and opener restoration", async ({page})=>{
  await page.goto("/?scenario=four");
  const opener=page.getByRole("button",{name:"Native input inventory"});
  const next=page.getByRole("button",{name:"Four-player tester"});
  await opener.focus();
  await page.keyboard.press("ArrowRight");
  await expect(next).toBeFocused();
  await page.keyboard.press("Enter");
  const modal=page.getByRole("region",{name:"Four-player input tester"});
  await expect(modal.getByRole("button",{name:"Back to devices"})).toBeFocused();
  for(let i=0;i<12;i++){
    await page.keyboard.press("Tab");
    expect(await modal.evaluate(el=>el.contains(document.activeElement))).toBe(true);
  }
  await page.keyboard.press("Escape");
  await expect(modal).toHaveCount(0);
  await expect(next).toBeFocused();
});

test("native profile import validates identity and only replaces an explicit preview",async({page})=>{
  await page.goto("/?scenario=four");
  const card=page.getByRole("group",{name:"DualShock 3 02:00:00:00:00:01"});
  const tester=page.getByRole("region",{name:"Controller input tester"});
  const mapping=tester.getByRole("region",{name:"Button mapping preview"});
  async function open(){
    await expect(card).toContainText("Native input present");
    await card.click();
    await card.getByRole("button",{name:"Test input"}).click();
    await tester.getByRole("button",{name:"Map buttons"}).click();
  }
  await open();
  await mapping.getByRole("button",{name:"Map button 304"}).click();
  await mapping.getByRole("button",{name:"Save button mapping"}).click();
  await mapping.getByRole("button",{name:"Export native button profile"}).click();
  const original=await mapping.getByRole("textbox",{name:"Native button profile"}).inputValue();
  const key=original.split("\n")[1];
  const text="WGP-PAD-1\n"+key+"\nP 3\nB 1 305\nA 0 0 0 255 128 5 1\nEND\n";
  await mapping.getByRole("button",{name:"Import native profile"}).click();
  const importer=mapping.getByRole("region",{name:"Native profile import"});
  const field=importer.getByRole("textbox");
  await field.fill(text.replace("02:00:00:00:00:01","02:00:00:00:00:02"));
  await importer.getByRole("button",{name:"Validate profile"}).click();
  await expect(importer.getByRole("alert")).toContainText("does not match");
  await field.fill(text);
  await field.press("ArrowLeft");
  await expect(field).toBeFocused();
  await importer.getByRole("button",{name:"Validate profile"}).click();
  await expect(importer).toContainText("Suggested player: 3 (not applied)");
  await expect(mapping.getByRole("button",{name:"South · 304"})).toBeVisible();
  await importer.getByRole("button",{name:"Replace unsaved preview"}).click();
  await expect(mapping.getByRole("button",{name:"East · 305"})).toBeVisible();
  await expect(mapping.getByRole("button",{name:"South",exact:true})).toBeVisible();
  await page.reload();
  await open();
  await expect(mapping.getByRole("button",{name:"South · 304"})).toBeVisible();
  await expect(mapping.getByRole("button",{name:"East",exact:true})).toBeVisible();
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

test("Bluetooth DS3 diagnostic exposes an unbound instance without native input",async({page})=>{
  await page.goto("/?scenario=ds3-unbound");
  await page.getByRole("button",{name:"Native input inventory"}).click();
  const inventory=page.getByRole("region",{name:"Native input inventory"});
  await expect(inventory.getByText("No native gamepad candidates found.")).toBeVisible();
  await inventory.getByRole("button",{name:"Inspect Bluetooth DS3"}).click();
  const diagnostic=inventory.getByRole("region",{name:"Bluetooth DS3 diagnostic"});
  await expect(diagnostic.getByText("Driver not bound")).toBeVisible();
  await expect(diagnostic.getByText("02:00:00:00:00:07")).toBeVisible();
  await expect(diagnostic.getByText("Read-only HID binding status. A bound driver does not prove that controls work.")).toBeVisible();
  await expect(diagnostic.getByText("The Bluetooth HID instance exists, but no driver is bound. Recovery is not currently available. Re-pairing is not indicated by this finding alone.")).toBeVisible();
  await expect(diagnostic.getByRole("button",{name:"Prepare controller recovery"})).toHaveCount(0);
  await inventory.getByRole("button",{name:"Refresh",exact:true}).click();
  await expect(diagnostic).toHaveCount(0);
  await page.goto("/?scenario=empty");
  await page.getByRole("button",{name:"Native input inventory"}).click();
  await expect(inventory.getByText("No native gamepad candidates found.")).toBeVisible();
  await inventory.getByRole("button",{name:"Inspect Bluetooth DS3"}).click();
  await expect(inventory.getByRole("alert")).toContainText("Bluetooth DS3 diagnostic unavailable");
  await expect(inventory.getByText("The native input broker is not running. Bluetooth driver status cannot be checked here. This does not mean that pairing failed.")).toBeVisible();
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

test("logical player reservations persist across reloads and can be released", async ({ page }) => {
  await page.goto("/?scenario=four");
  await expect(page.getByRole("group", { name: /02:00:00:00:00:/ })).toHaveCount(4);
  await page.getByRole("button", { name: "Player profiles" }).click();
  const modal = page.getByRole("region", { name: "Player profiles" });
  await modal.getByRole("button", { name: /DualShock 3 · 02:00:00:00:00:01/ }).click();
  await modal.getByRole("button", { name: "Assign player 1" }).click();
  await modal.getByRole("button", { name: /DualShock 3 · 02:00:00:00:00:02/ }).click();
  await expect(modal.getByRole("button", { name: "Assign player 1" })).toHaveCount(0);
  await modal.getByRole("button", { name: "Assign player 2" }).click();
  await modal.getByRole("button", { name: "Back to devices" }).click();
  await expect(page.getByRole("group", { name: "DualShock 3 02:00:00:00:00:01" })).toContainText("Logical player 1");
  await page.reload();
  await expect(page.getByRole("group", { name: "DualShock 3 02:00:00:00:00:02" })).toContainText("Logical player 2");
  await page.goto("/?scenario=empty");
  await page.getByRole("button", { name: "Player profiles" }).click();
  await expect(modal.getByRole("group", { name: "Player 1" })).toContainText("Reserved · offline");
  await modal.getByRole("button", { name: "Release player 1" }).click();
  await expect(modal.getByRole("group", { name: "Player 1" })).toContainText("Available");
});

test("corrupt profile storage requires an explicit confirmed reset", async ({ page }) => {
  await page.goto("/?scenario=four");
  await page.evaluate(() => localStorage.setItem("webos-gamepad.profiles.v1", "invalid"));
  await page.reload();
  await page.getByRole("button", { name: "Player profiles" }).click();
  const modal = page.getByRole("region", { name: "Player profiles" });
  await expect(modal.getByText("Stored profiles could not be loaded", { exact: false })).toBeVisible();
  await modal.getByRole("button", { name: "Reset stored profiles" }).click();
  await modal.getByRole("button", { name: "Cancel reset" }).click();
  expect(await page.evaluate(() => localStorage.getItem("webos-gamepad.profiles.v1"))).toBe("invalid");
  await modal.getByRole("button", { name: "Reset stored profiles" }).click();
  await modal.getByRole("button", { name: "Confirm reset of stored profiles" }).click();
  await expect(modal.getByRole("group", { name: "Player 1" })).toContainText("Available");
});

test("logical player swaps preserve both reservations and stale editors cannot overwrite storage",async({page})=>{
  await page.goto("/?scenario=four");
  await expect(page.getByRole("group",{name:/02:00:00:00:00:/})).toHaveCount(4);
  const key="webos-gamepad.profiles.v1";
  const a="02:00:00:00:00:01",b="02:00:00:00:00:02";
  await page.evaluate(({key,a,b})=>localStorage.setItem(key,JSON.stringify({version:1,entries:[{address:a,slot:1},{address:b,slot:2}]})),{key,a,b});
  await page.reload();
  await page.getByRole("button",{name:"Player profiles"}).click();
  const modal=page.getByRole("region",{name:"Player profiles"});
  await modal.getByRole("button",{name:/DualShock 3 · 02:00:00:00:00:01/}).click();
  await modal.getByRole("button",{name:"Swap player 1 with player 2"}).click();
  await expect(modal.getByRole("group",{name:"Player 2"})).toContainText(a);
  await expect(modal.getByRole("group",{name:"Player 1"})).toContainText(b);
  await page.evaluate(({key,a})=>localStorage.setItem(key,JSON.stringify({version:1,entries:[{address:a,slot:4}]})),{key,a});
  await modal.getByRole("button",{name:"Release player 1"}).click();
  await expect(modal.getByRole("alert")).toContainText("Stored profiles changed");
  await modal.getByRole("button",{name:"Reload saved profiles"}).click();
  await expect(modal.getByRole("group",{name:"Player 4"})).toContainText(a);
  await expect(modal.getByRole("group",{name:"Player 1"})).toContainText("Available");
});

test("USB DS3 inspection is explicitly read-only", async ({ page }) => {
  await page.goto("/?scenario=usb");
  const card = page.getByRole("group", { name: "Native USB DualShock 3" });
  await card.getByRole("button", { name: "Inspect USB pairing" }).click();
  const modal = page.getByRole("region", { name: "USB DualShock 3 inspection" });
  await expect(modal.getByText("02:00:00:00:00:07")).toBeVisible();
  await expect(modal.getByText("02:00:00:00:FF:01")).toBeVisible();
  await expect(modal.getByText(/The stored host differs/)).toBeVisible();
  await expect(modal.getByRole("button", { name: "Observe Bluetooth connection" })).toHaveAttribute("aria-disabled", "true");
  await expect(modal.getByRole("status")).toContainText("Host-address writes are disabled");
  await expect(modal.getByRole("button", { name: /write|pair now|confirm/i })).toHaveCount(0);
  await modal.getByRole("button", { name: "Read again" }).click();
  await expect(modal.getByRole("status")).toContainText("Read complete");
  await page.keyboard.press("Escape");
  await expect(modal).toHaveCount(0);
});

test("guided DS3 reconnect observes a native-only candidate without pairing or discovery", async ({ page }) => {
  await page.goto("/?scenario=ds3-reconnect");
  await page.getByRole("group", { name: "Native USB DualShock 3" }).getByRole("button", { name: "Inspect USB pairing" }).click();
  const modal = page.getByRole("region", { name: "USB DualShock 3 inspection" });
  await expect(modal.getByText(/The stored host matches/)).toBeVisible();
  await modal.getByRole("button", { name: "Observe Bluetooth connection" }).click();
  await expect(modal.getByText("Selected USB controller is still present.")).toBeVisible();
  await modal.getByRole("button", { name: "Cancel observation" }).click();
  await modal.getByRole("button", { name: "Observe Bluetooth connection" }).click();
  await modal.getByRole("button", { name: "Simulate unplug and PS" }).click();
  await expect(modal.getByText("Matching Bluetooth input candidate observed.", { exact: false })).toBeVisible();
  await modal.getByRole("button", { name: "Back to devices" }).click();
  const card = page.getByRole("group", { name: "Native Reconnected DualShock 3" });
  await expect(card).toBeVisible();
  await card.getByRole("button", { name: "Test input" }).click();
  await expect(page.getByRole("region", { name: "Controller input tester" }).getByRole("status")).toContainText("Control changes observed");
});

test("axis calibration previews and saves only the selected identified controller", async ({ page }) => {
  await page.goto("/?scenario=four");
  const card = page.getByRole("group", { name: "DualShock 3 02:00:00:00:00:01" });
  await expect(card).toContainText("Native input present");
  await card.click();
  await card.getByRole("button", { name: "Test input" }).click();
  const tester = page.getByRole("region", { name: "Controller input tester" });
  await tester.getByRole("button", { name: "Calibrate X", exact: true }).click();
  const preview = tester.getByRole("region", { name: "Axis calibration preview" });
  await preview.getByRole("button", { name: "Increase deadzone" }).click();
  await preview.getByRole("button", { name: "Invert axis" }).click();
  await preview.getByRole("button", { name: "Save calibration" }).click();
  await expect(preview.getByText("Calibration saved")).toBeVisible();
  await page.reload();
  await expect(card).toContainText("Native input present");
  await card.click();
  await card.getByRole("button", { name: "Test input" }).click();
  await tester.getByRole("button", { name: "Calibrate X", exact: true }).click();
  await expect(preview.getByText("Saved calibration loaded")).toBeVisible();
  await expect(preview.getByRole("button", { name: "Invert axis" })).toHaveAttribute("aria-pressed", "true");
  await expect(preview.getByText(/Deadzone: 5%/)).toBeVisible();
  await preview.getByRole("button", { name: "Remove saved calibration" }).click();
  await expect(preview.getByText("Saved calibration removed")).toBeVisible();
  await page.goto("/?scenario=usb");
  await page.getByRole("group", { name: "Native USB DualShock 3" }).getByRole("button", { name: "Test input" }).click();
  await tester.getByRole("button", { name: "Calibrate X", exact: true }).click();
  await expect(preview.getByText(/Session preview only/)).toBeVisible();
  await expect(preview.getByRole("button", { name: "Save calibration" })).toHaveCount(0);
});

test("rest measurement uses fresh snapshots and changes only the preview on confirmation",async({page})=>{
  await page.goto("/?scenario=four");
  const card=page.getByRole("group",{name:"DualShock 3 02:00:00:00:00:01"});
  await card.click();await card.getByRole("button",{name:"Test input"}).click();
  const tester=page.getByRole("region",{name:"Controller input tester"});
  await tester.getByRole("button",{name:"Calibrate RX",exact:true}).click();
  const preview=tester.getByRole("region",{name:"Axis calibration preview"});
  await preview.getByRole("button",{name:"Measure resting axis"}).click();
  const measurement=preview.getByLabel("Rest measurement");
  await expect(measurement).toContainText("Measured resting range: 128–128",{timeout:10000});
  await expect(preview.getByText(/Normalized value.*Deadzone: 0%/)).toBeVisible();
  await measurement.getByRole("button",{name:"Apply measured calibration to preview"}).click();
  await expect(preview.getByText(/Normalized value.*Deadzone: 2%/)).toBeVisible();
  await expect(preview.getByText("Unsaved preview")).toBeVisible();
  expect(await page.evaluate(()=>localStorage.getItem("webos-gamepad.calibration.v1"))).toBeNull();
  await preview.getByRole("button",{name:"Measure resting axis"}).click();
  await measurement.getByRole("button",{name:"Cancel rest measurement"}).click();
  await expect(measurement).toHaveCount(0);
  await tester.getByRole("button",{name:"Observe event windows"}).click();
  await tester.getByRole("button",{name:"Calibrate RX",exact:true}).click();
  await expect(preview.getByRole("button",{name:"Measure resting axis"})).toBeDisabled();
});

test("mixed native controller families are visible and independently testable", async ({ page }) => {
  await page.goto("/?scenario=mixed");
  await expect(page.getByRole("group", { name: /^Native Fixture/ })).toHaveCount(4);
  await page.getByRole("button", { name: "Native input inventory" }).click();
  const inventory = page.getByRole("region", { name: "Native input inventory" });
  for (const family of ["DualShock 4 family", "DualSense family", "Xbox-compatible USB family", "Switch Pro family"])
    await expect(inventory.getByText("Reported family: " + family)).toBeVisible();
  await inventory.getByRole("button", { name: "Back to devices" }).click();
  const xpad = page.getByRole("group", { name: "Native Fixture XInput USB" });
  await xpad.getByRole("button", { name: "Test input" }).click();
  const tester = page.getByRole("region", { name: "Controller input tester" });
  await expect(tester.getByText(/USB identification does not imply Bluetooth support/)).toBeVisible();
  await expect(tester.getByRole("status")).toContainText("Control changes observed");
});

test("PIN keypad and six-digit passkey entry complete standard pairing", async ({ page }) => {
  await page.goto("/?scenario=enter-pin");
  await page.getByRole("group", { name: "Add controller" }).click();
  await page.getByRole("button", { name: "DualSense", exact: true }).click();
  await expect(page.getByText("Enter the controller PIN")).toBeVisible();
  for (const digit of "0123") await page.getByRole("button", { name: "Digit " + digit }).click();
  await expect(page.getByRole("textbox", { name: "Pairing code" })).toHaveValue("0123");
  await page.getByRole("button", { name: "Submit code" }).click();
  await expect(page.getByText("Successfully paired DualSense!")).toBeVisible();
  await page.goto("/?scenario=enter-passkey");
  await page.getByRole("group", { name: "Add controller" }).click();
  await page.getByRole("button", { name: "DualSense", exact: true }).click();
  await expect(page.getByText("Enter the six-digit passkey")).toBeVisible();
  const input = page.getByRole("textbox", { name: "Pairing code" });
  await input.fill("12345");
  await expect(page.getByRole("button", { name: "Submit code" })).toHaveAttribute("aria-disabled", "true");
  await input.fill("012345");
  await page.getByRole("button", { name: "Submit code" }).click();
  await expect(page.getByText("Successfully paired DualSense!")).toBeVisible();
});

test("read-only capability screen reports battery and LEDs or unavailable metadata", async ({ page }) => {
  await page.goto("/?scenario=usb");
  await page.getByRole("group", { name: "Native USB DualShock 3" }).getByRole("button", { name: "Capabilities" }).click();
  const screen = page.getByRole("region", { name: "Controller capabilities" });
  await expect(screen.getByText("67%", { exact: true })).toBeVisible();
  await expect(screen.getByText("Charge status: charging")).toBeVisible();
  await expect(screen.getByText(/4 readable LED entries detected/)).toBeVisible();
  await expect(screen.getByText("Driver-reported player LEDs (not physical verification)")).toBeVisible();
  await expect(screen.getByText(/LED 2: On/)).toBeVisible();
  await expect(screen.getByText(/LED 1: Off/)).toBeVisible();
  await expect(screen.getByText("Rumble capability unavailable")).toBeVisible();
  await screen.getByRole("button", { name: "Refresh", exact: true }).click();
  await expect(screen.getByText("67%", { exact: true })).toBeVisible();
  await page.goto("/?scenario=mixed");
  await page.getByRole("group", { name: "Native Fixture XInput USB" }).getByRole("button", { name: "Capabilities" }).click();
  await expect(screen.getByText("No owned battery metadata found")).toBeVisible();
  await expect(screen.getByText(/0 readable LED entries detected/)).toBeVisible();
  await expect(screen.getByText("Driver-reported player LEDs (not physical verification)")).toHaveCount(0);
  await screen.getByRole("button",{name:"Back to devices"}).click();
  await page.getByRole("group",{name:"Native Fixture DS4"}).getByRole("button",{name:"Capabilities"}).click();
  await expect(screen.getByText("Rumble advertised by selected input interface")).toBeVisible();
  await expect(screen.getByText("Effect slots: 16")).toBeVisible();
  await expect(screen.getByText("Driver-reported lightbar (not physical verification)")).toBeVisible();
  await expect(screen.getByText("RGB: 32, 64, 128 · On")).toBeVisible();
  await expect(screen.getByRole("button",{name:"Observe touchpad"})).toHaveCount(0);
  await expect(screen.getByText("Touchpad: Integrated input interface")).toBeVisible();
  await expect(screen.getByText("Gyroscope: unknown")).toBeVisible();
  await screen.getByRole("button",{name:"Back to devices"}).click();
  await page.getByRole("group",{name:"Native Fixture DualSense"}).getByRole("button",{name:"Capabilities"}).click();
  await expect(screen.getByText("Accelerometer: Advertised")).toBeVisible();
  await expect(screen.getByText("Gyroscope: Advertised")).toBeVisible();
  await expect(screen.getByText("Touchpad: Separate input interface")).toBeVisible();
  await expect(screen.getByText("Firmware version: 0x00010203")).toBeVisible();
  await expect(screen.getByText("Hardware version: 0x00000004")).toBeVisible();
  await expect(screen.getByText("DualSense driver-reported RGB intensities")).toBeVisible();
  await expect(screen.getByText("RGB: 16, 32, 128 · Global brightness: 192/255")).toBeVisible();
  await expect(screen.getByText("DualSense white LED pattern (not player assignment)")).toBeVisible();
  await expect(screen.getByText("LED 3: On ·",{exact:true})).toBeVisible();
  await expect(screen.getByRole("region",{name:"Last sensor observation"})).toHaveCount(0);
  await screen.getByRole("button",{name:"Observe motion"}).click();
  const observation=screen.getByRole("region",{name:"Last sensor observation"});
  await expect(observation.getByText("Simulated sensor observation")).toBeVisible();
  await expect(observation.getByText(/Z: 8192/)).toBeVisible();
  await screen.getByRole("button",{name:"Observe touchpad"}).click();
  await expect(observation.getByText("Contact 1: 480, 270")).toBeVisible();
  await expect(observation.getByText("Contact 2: 1440, 810")).toBeVisible();
  await expect(observation.getByText(/Z: 8192/)).toHaveCount(0);
  await expect(screen.getByText("Driver-reported lightbar (not physical verification)")).toHaveCount(0);
});

test("DS3 simulated activation is explicit and distinguishes input from command success", async ({ page }) => {
  for (const [scenario, outcome] of [
    ["ds3-inactive", "Simulated control changes observed after activation."],
    ["ds3-activation-error", "Simulated activation result uncertain. No automatic retry."],
    ["ds3-no-input", "Simulated command completed, but no control changes observed."]
  ]) {
    await page.goto("/?scenario=" + scenario);
    await page.getByRole("button", { name: "Simulate DS3 activation" }).click();
    const modal = page.getByRole("region", { name: "DS3 activation simulation" });
    await modal.getByRole("button", { name: "Prepare simulated activation" }).click();
    await modal.getByRole("button", { name: "Cancel simulation" }).click();
    await expect(modal.getByRole("status")).toContainText("Simulation cancelled");
    await modal.getByRole("button", { name: "Prepare simulated activation" }).click();
    await modal.getByRole("button", { name: "Confirm simulated activation" }).click();
    await expect(modal.getByRole("status")).toContainText(outcome);
    await modal.getByRole("button", { name: "Back to devices" }).click();
    await expect(modal).toHaveCount(0);
  }
});

test("controller button mappings preview, reject conflicts and persist independently", async ({ page }) => {
  await page.goto("/?scenario=four");
  const card = page.getByRole("group", { name: "DualShock 3 02:00:00:00:00:01" });
  const tester = page.getByRole("region", { name: "Controller input tester" });
  const mapping = tester.getByRole("region", { name: "Button mapping preview" });
  async function open() {
    await expect(card).toContainText("Native input present");
    await card.click();
    await card.getByRole("button", { name: "Test input" }).click();
    await tester.getByRole("button", { name: "Map buttons" }).click();
  }
  await open();
  await mapping.getByRole("button", { name: "Map button 304" }).click();
  await mapping.getByRole("button", { name: "East", exact: true }).click();
  await mapping.getByRole("button", { name: "Map button 304" }).click();
  await expect(mapping.getByRole("alert")).toContainText("already assigned");
  await mapping.getByRole("button", { name: "Map button 305" }).click();
  await mapping.getByRole("button", { name: "Save button mapping" }).click();
  await expect(mapping.getByText("Button mapping saved")).toBeVisible();
  await page.reload();
  await open();
  await expect(mapping.getByText("Saved button mapping loaded")).toBeVisible();
  await expect(mapping.getByRole("button", { name: "South · 304" })).toBeVisible();
  await expect(mapping.getByRole("button", { name: "East · 305" })).toBeVisible();
  await expect(mapping.getByRole("img",{name:"Logical controller preview"})).toBeVisible();
  await expect(mapping.getByTestId("logical-button-South")).toHaveAttribute("data-state",/pressed|released/);
  await expect(mapping.getByTestId("logical-button-North")).toHaveAttribute("data-state","unmapped");
  await mapping.getByRole("button", { name: "Export native button profile" }).click();
  await expect(mapping.getByRole("textbox", { name: "Native button profile" })).toHaveValue(/^WGP-BUTTONS-1\n02:00:00:00:00:01\/5\/1356\/616\/\d+\/304,305\n0 304\n1 305\nEND\n$/);
  await mapping.getByRole("button",{name:"Configure native axis profile"}).click();
  await mapping.getByRole("button",{name:"Assign axis X",exact:true}).click();
  await mapping.getByRole("button",{name:"Left trigger",exact:true}).click();
  await mapping.getByRole("button",{name:"Assign axis RX",exact:true}).click();
  await expect(mapping.getByTestId("logical-left-analog-trigger")).toHaveAttribute("data-state","mapped");
  await expect(mapping.getByTestId("logical-right-analog-trigger")).toHaveAttribute("data-state","unmapped");
  await mapping.getByRole("button",{name:"Export complete native profile"}).click();
  await expect(mapping.getByRole("textbox",{name:"Complete native profile"})).toHaveValue(/^WGP-PAD-1\n02:00:00:00:00:01\/5\/1356\/616\/\d+\/304,305\nP 0\nB 0 304\nB 1 305\nA 0 0 0 255 128 0 0\nA 4 3 0 255 0 0 0\nEND\n$/);
  await mapping.getByRole("button",{name:"Save axis assignments"}).click();
  await expect(mapping.getByText("Axis assignments saved")).toBeVisible();
  await page.reload();
  await open();
  await mapping.getByRole("button",{name:"Configure native axis profile"}).click();
  await expect(mapping.getByText("Saved axis assignments loaded")).toBeVisible();
  await expect(mapping.getByTestId("logical-left-analog-trigger")).toHaveAttribute("data-state","mapped");
  await mapping.getByRole("button",{name:"Remove saved axis assignments"}).click();
  await expect(mapping.getByText("Saved axis assignments removed")).toBeVisible();
  await mapping.getByRole("button", { name: "Remove saved button mapping" }).click();
  await expect(mapping.getByText("Saved button mapping removed")).toBeVisible();
  await page.goto("/?scenario=usb");
  await page.getByRole("group", { name: "Native USB DualShock 3" }).getByRole("button", { name: "Test input" }).click();
  await tester.getByRole("button", { name: "Map buttons" }).click();
  await expect(mapping.getByText(/Session preview only/)).toBeVisible();
  await expect(mapping.getByRole("button", { name: "Save button mapping" })).toHaveCount(0);
});

test("dashboard discards stale state when hidden and refreshes on visibility return", async ({ page }) => {
  await page.goto("/?scenario=four");
  const cards = page.getByRole("group", { name: /02:00:00:00:00:/ });
  await expect(cards).toHaveCount(4);
  await page.evaluate(() => {
    Object.defineProperty(document, "hidden", { configurable: true, get: () => true });
    document.dispatchEvent(new Event("visibilitychange"));
  });
  await expect(cards).toHaveCount(0);
  await page.evaluate(() => {
    Object.defineProperty(document, "hidden", { configurable: true, get: () => false });
    document.dispatchEvent(new Event("visibilitychange"));
  });
  await expect(cards).toHaveCount(4);
  await expect(page.getByRole("group", { name: "DualShock 3 02:00:00:00:00:01" })).toContainText("Native input present");
});

test("hiding the pairing wizard closes its work and a new wizard can pair", async ({ page }) => {
  await page.goto("/?scenario=confirm");
  await page.getByRole("group", { name: "Add controller" }).click();
  await page.getByRole("button", { name: "DualSense", exact: true }).click();
  await expect(page.getByText("123456")).toBeVisible();
  await page.evaluate(() => {
    Object.defineProperty(document, "hidden", { configurable: true, get: () => true });
    document.dispatchEvent(new Event("visibilitychange"));
  });
  await expect(page.getByText("123456")).toHaveCount(0);
  await page.evaluate(() => {
    Object.defineProperty(document, "hidden", { configurable: true, get: () => false });
    document.dispatchEvent(new Event("visibilitychange"));
  });
  await page.getByRole("group", { name: "Add controller" }).click();
  await page.getByRole("button", { name: "DualSense", exact: true }).click();
  await expect(page.getByText("123456")).toBeVisible();
  await page.getByRole("button", { name: "Confirm", exact: true }).click();
  await expect(page.getByText("Successfully paired DualSense!")).toBeVisible();
});

test("event windows detect a simulated short press even when the final state is released", async ({page}) => {
  await page.goto("/?scenario=usb");
  await page.getByRole("group",{name:"Native USB DualShock 3"}).getByRole("button",{name:"Test input"}).click();
  const tester = page.getByRole("region",{name:"Controller input tester"});
  await tester.getByRole("button",{name:"Observe event windows"}).click();
  await expect(tester.getByLabel("Event window counters")).toContainText(/Button transitions: [1-9]/);
  await expect(tester.getByRole("status")).toContainText("Control changes observed");
  await expect(tester.getByLabel("Button 304 released")).toBeVisible();
  await tester.getByRole("button",{name:"Use snapshots"}).click();
  await expect(tester.getByLabel("Event window counters")).toHaveCount(0);
});

test("four-player tester independently assigns and releases temporary positions", async ({page}) => {
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Four-player tester"}).click();
  const modal=page.getByRole("region",{name:"Four-player input tester"});
  for(let i=1;i<=4;i++){
    await modal.getByRole("button",{name:"Select test player "+i}).click();
    await modal.getByRole("button",{name:new RegExp("Use .* · event"+(8+i)+"$")}).click();
    await expect(modal.getByRole("region",{name:"Test player "+i})).toContainText("Input readable");
  }
  await expect(modal.getByRole("img",{name:"Logical controller preview"})).toHaveCount(4);
  await modal.getByRole("button",{name:"Select test player 2"}).click();
  await modal.getByRole("button",{name:/Use .* · event9$/}).click();
  await expect(modal.getByRole("alert")).toContainText("already assigned");
  await modal.getByRole("button",{name:"Release test position"}).click();
  await expect(modal.getByRole("region",{name:"Test player 2"})).toContainText("No controller assigned");
  await expect(modal.getByRole("img",{name:"Logical controller preview"})).toHaveCount(3);
  await page.evaluate(()=>{
    Object.defineProperty(document,"hidden",{configurable:true,get:()=>true});
    document.dispatchEvent(new Event("visibilitychange"));
  });
  await expect(modal.getByRole("img",{name:"Logical controller preview"})).toHaveCount(0);
  await page.evaluate(()=>{
    Object.defineProperty(document,"hidden",{configurable:true,get:()=>false});
    document.dispatchEvent(new Event("visibilitychange"));
  });
  await expect(modal.getByRole("img",{name:"Logical controller preview"})).toHaveCount(3);
});

test("four-player temporary anonymous mappings are isolated and discarded on suspension",async({page})=>{
  await page.goto("/?scenario=usb");
  await page.getByRole("group",{name:"Native USB DualShock 3"}).getByRole("button",{name:"Test input"}).click();
  const tester=page.getByRole("region",{name:"Controller input tester"});
  const mapping=tester.getByRole("region",{name:"Button mapping preview"});
  await tester.getByRole("button",{name:"Map buttons"}).click();
  await mapping.getByRole("button",{name:"Map button 304",exact:true}).click();
  await mapping.getByRole("button",{name:"Export session mapping"}).click();
  const text=await mapping.getByRole("textbox",{name:"Session mapping",exact:true}).inputValue();
  await page.keyboard.press("Escape");
  await page.getByRole("button",{name:"Four-player tester"}).click();
  const modal=page.getByRole("region",{name:"Four-player input tester"});
  const p1=modal.getByRole("region",{name:"Test player 1"});
  await modal.getByRole("button",{name:/Use USB DualShock 3 · event7/}).click();
  await expect(p1).toContainText("Input readable");
  await modal.getByRole("button",{name:"Import session mapping for test"}).click();
  await modal.getByRole("textbox",{name:"Session mapping to import"}).fill(text);
  await modal.getByRole("button",{name:"Apply session mapping to test"}).click();
  await expect(p1).toContainText("Temporary test mapping active");
  await expect(modal.getByText("Temporary test mapping active",{exact:true})).toHaveCount(1);
  await expect(p1.getByTestId("logical-button-South")).not.toHaveAttribute("data-state","unmapped");
  await page.evaluate(()=>{Object.defineProperty(document,"hidden",{configurable:true,get:()=>true});document.dispatchEvent(new Event("visibilitychange"));});
  await expect(p1).toContainText("Temporary mapping invalidated");
  await page.evaluate(()=>{Object.defineProperty(document,"hidden",{configurable:true,get:()=>false});document.dispatchEvent(new Event("visibilitychange"));});
  await expect(p1).toContainText("Input readable");
  await expect(p1.getByTestId("logical-button-South")).toHaveAttribute("data-state","unmapped");
  await modal.getByRole("button",{name:"Clear temporary test mapping"}).click();
  await expect(p1.getByText(/Temporary mapping invalidated/)).toHaveCount(0);
});

test("battery overview displays independent readings and clears them on pause and device removal",async({page})=>{
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Controller battery overview"}).click();
  const screen=page.getByRole("region",{name:"Controller battery overview"});
  await expect(screen.getByText("84%",{exact:true})).toHaveCount(4);
  await screen.getByRole("button",{name:"Pause automatic battery refresh"}).click();
  await expect(screen.getByText("84%",{exact:true})).toHaveCount(0);
  await screen.getByRole("button",{name:"Refresh",exact:true}).click();
  await expect(screen.getByText("84%",{exact:true})).toHaveCount(4);
  await page.evaluate(()=>{Object.defineProperty(document,"hidden",{configurable:true,get:()=>true});document.dispatchEvent(new Event("visibilitychange"));});
  await expect(screen.getByText("84%",{exact:true})).toHaveCount(0);
  await page.goto("/?scenario=battery-monitor");
  await page.getByRole("button",{name:"Controller battery overview"}).click();
  await expect(screen).toContainText("Low battery");
  await screen.getByRole("button",{name:"Refresh",exact:true}).click();
  await expect(screen).toContainText("Critical battery");
  await screen.getByRole("button",{name:"Refresh",exact:true}).click();
  await expect(screen).toContainText("Controller changed, disconnected or ambiguous");
  await expect(screen.getByText("8%",{exact:true})).toHaveCount(0);
});

test("reconnect policy is explicitly enabled, bounded and cancellable in simulation",async({page})=>{
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Simulate reconnect policy"}).click();
  const demo=page.getByRole("region",{name:"Reconnect policy simulation"});
  await demo.getByRole("button",{name:"Run reconnect simulation"}).click();
  await expect(demo.getByRole("status")).toContainText("disabled");
  await demo.getByRole("button",{name:"Automatic reconnect: off"}).click();
  await demo.getByRole("button",{name:"Run reconnect simulation"}).click();
  await expect(demo.getByRole("status")).toContainText("Connection confirmed");
  await expect(demo.getByText("Attempts: 2",{exact:true})).toBeVisible();
  await demo.getByRole("button",{name:"Fail all attempts"}).click();
  await demo.getByRole("button",{name:"1 attempts"}).click();
  await demo.getByRole("button",{name:"Run reconnect simulation"}).click();
  await expect(demo.getByRole("status")).toContainText("Retry limit reached");
  await demo.getByRole("button",{name:"Run reconnect simulation"}).click();
  await demo.getByRole("button",{name:"Cancel reconnect simulation"}).click();
  await expect(demo.getByRole("status")).toContainText("cancelled");
  await expect(demo.getByRole("button",{name:"Automatic reconnect: off"})).toBeVisible();
});

test("feedback simulation isolates player LEDs and expires or clears rumble",async({page})=>{
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Simulate controller feedback"}).click();
  const lab=page.getByRole("region",{name:"Feedback simulation lab"});
  const a=lab.getByRole("region",{name:"fixture-a"});
  const b=lab.getByRole("region",{name:"fixture-b"});
  await lab.getByRole("button",{name:"LED 1",exact:true}).click();
  await expect(a.getByLabel("Simulated player LED: 1")).toBeVisible();
  await b.getByRole("button").click();
  await lab.getByRole("button",{name:"LED 1",exact:true}).click();
  await expect(lab.getByRole("alert")).toContainText("already assigned");
  await lab.getByRole("button",{name:"LED 2",exact:true}).click();
  await lab.getByRole("button",{name:"Start simulated rumble"}).click();
  await expect(b).toContainText("Rumble active");
  await expect(b).toContainText("Rumble off");
  await lab.getByRole("button",{name:"2000 ms"}).click();
  await lab.getByRole("button",{name:"Start simulated rumble"}).click();
  await lab.getByRole("button",{name:"Simulate unplug",exact:true}).click();
  await expect(b).toContainText("Disconnected");
  await expect(b).toContainText("Rumble off");
  await expect(b.getByLabel("Simulated player LED: off")).toBeVisible();
  await lab.getByRole("region",{name:"fixture-d"}).getByRole("button").click();
  await expect(lab.getByRole("button",{name:"Start simulated rumble"})).toHaveCount(0);
});

test("DS3 host simulation backs up before writing and restores only after explicit recovery",async({page})=>{
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Simulate DS3 host transaction"}).click();
  const demo=page.getByRole("region",{name:"DS3 host transaction simulation"});
  await demo.getByRole("button",{name:"Backup failure",exact:true}).click();
  await demo.getByRole("button",{name:"Prepare simulated pairing"}).click();
  await demo.getByRole("button",{name:"Confirm simulated host change"}).click();
  await expect(demo.getByRole("status")).toContainText("no write");
  await expect(demo).toContainText("Simulated writes: 0 · Backups: 0");
  await demo.getByRole("button",{name:"Unplug after write"}).click();
  await demo.getByRole("button",{name:"Prepare simulated pairing"}).click();
  await demo.getByRole("button",{name:"Confirm simulated host change"}).click();
  await expect(demo.getByRole("status")).toContainText("uncertain");
  await expect(demo.getByRole("button",{name:"Prepare restore backup 1"})).toBeDisabled();
  await demo.getByRole("button",{name:"Simulate USB reconnect"}).click();
  await demo.getByRole("button",{name:"Normal operation"}).click();
  await demo.getByRole("button",{name:"Prepare restore backup 1"}).click();
  await expect(demo).toContainText("Simulated writes: 1 · Backups: 1");
  await demo.getByRole("button",{name:"Confirm simulated host change"}).click();
  await expect(demo.getByRole("status")).toContainText("verified by readback");
  await expect(demo).toContainText("Stored host: 02:00:00:00:FF:01");
  await expect(demo).toContainText("Simulated writes: 2 · Backups: 2");
});

test("configuration backup validates and restores only after explicit replacement",async({page})=>{
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Configuration backup"}).click();
  const screen=page.getByRole("region",{name:"Configuration backup"});
  await screen.getByRole("button",{name:"Export configuration"}).click();
  const original=await screen.getByRole("textbox",{name:"Exported configuration"}).inputValue();
  const backup=JSON.parse(original);
  backup.settings["webos-gamepad.profiles.v1"]=JSON.stringify({version:1,entries:[{address:"02:00:00:00:00:01",slot:2}]});
  const field=screen.getByRole("textbox",{name:"Configuration to restore"});
  await field.fill("{}");
  await screen.getByRole("button",{name:"Validate configuration"}).click();
  await expect(screen.getByRole("alert")).toBeVisible();
  await field.fill(JSON.stringify(backup));
  await screen.getByRole("button",{name:"Validate configuration"}).click();
  await expect(screen.getByText(/Replacement: 1 player reservations/)).toBeVisible();
  await expect(screen.getByRole("button",{name:"Restore saved configuration"})).toBeDisabled();
  await expect(screen.getByRole("textbox",{name:"Previous configuration"})).toHaveValue(original);
  await screen.getByRole("button",{name:"Acknowledge full replacement"}).click();
  await screen.getByRole("button",{name:"Restore saved configuration"}).click();
  await expect(screen.getByRole("status")).toContainText("Configuration restored");
  await screen.getByRole("button",{name:"Back to devices"}).click();
  await expect(page.getByRole("group",{name:"DualShock 3 02:00:00:00:00:01"})).toContainText("Logical player 2");
});

test("diagnostic export includes compatibility metadata without controller identities or input state",async({page})=>{
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Diagnostic report",exact:true}).click();
  const screen=page.getByRole("region",{name:"Diagnostic report"});
  await screen.getByRole("button",{name:"Generate diagnostic report"}).click();
  const field=screen.getByRole("textbox",{name:"Diagnostic report text"});
  await expect(field).toBeVisible();
  const text=await field.inputValue();
  const report=JSON.parse(text);
  expect(report.source).toBe("simulation");
  expect(report.inventory).toMatchObject({status:"ok",count:4,sampled:4});
  expect(text).not.toMatch(/02:00:00|\/devices\/|"pressed"|"value"|"name"|"unique"|"event"/);
  await page.evaluate(()=>{Object.defineProperty(document,"hidden",{configurable:true,get:()=>true});document.dispatchEvent(new Event("visibilitychange"));});
  await expect(field).toHaveCount(0);
});

test("XInput recovery requires an observed baseline and explicit confirmation",async({page})=>{
  await page.goto("/?scenario=xinput-inactive");
  const card=page.getByRole("group",{name:"Native Fixture XInput clone"});
  await card.getByRole("button",{name:"Recover USB input"}).click();
  const modal=page.getByRole("region",{name:"USB input recovery"});
  await expect(modal.getByRole("button",{name:"Confirm USB initialization"})).toHaveCount(0);
  await modal.getByRole("button",{name:"Observe baseline"}).click();
  await expect(modal.getByText("Baseline changed frames: 0")).toBeVisible();
  await modal.getByRole("button",{name:"I moved the controls during the test"}).click();
  await modal.getByRole("button",{name:"Cancel confirmation"}).click();
  await expect(modal.getByRole("button",{name:"Confirm USB initialization"})).toHaveCount(0);
  await modal.getByRole("button",{name:"I moved the controls during the test"}).click();
  await modal.getByRole("button",{name:"Confirm USB initialization"}).click();
  await expect(modal.getByRole("status")).toHaveText("Control changes observed after initialization.");
  await expect(modal.getByRole("button",{name:"Confirm USB initialization"})).toHaveCount(0);
});

test("legacy USB DS3 template supports session-only button and axis previews",async({page})=>{
  await page.goto("/?scenario=ds3-legacy-usb");
  const card=page.getByRole("group",{name:"Native USB DualShock 3"});
  const tester=page.getByRole("region",{name:"Controller input tester"});
  const mapping=tester.getByRole("region",{name:"Button mapping preview"});
  await card.getByRole("button",{name:"Test input"}).click();
  await tester.getByRole("button",{name:"Map buttons"}).click();
  await expect(mapping.getByText(/legacy Linux USB layout/)).toBeVisible();
  await mapping.getByRole("button",{name:"Preview suggested layout"}).click();
  await mapping.getByRole("button",{name:"Apply suggested preview"}).click();
  await expect(mapping.getByRole("button",{name:"South · 302"})).toBeVisible();
  await expect(mapping.getByTestId("logical-left-stick")).toHaveAttribute("data-state","mapped");
  await expect(mapping.getByTestId("logical-right-stick")).toHaveAttribute("data-state","mapped");
  await expect(mapping.getByTestId("logical-left-analog-trigger")).toHaveAttribute("data-state","unmapped");
  await mapping.getByRole("button",{name:"Configure native axis profile"}).click();
  await expect(mapping.getByRole("button",{name:"Right stick X · Z"})).toBeVisible();
  await expect(mapping.getByRole("button",{name:"Right stick Y · RZ"})).toBeVisible();
  await expect(mapping.getByRole("button",{name:"Save axis assignments"})).toHaveCount(0);
  await expect(mapping.getByRole("button",{name:"Export complete native profile"})).toHaveCount(0);
  await expect(mapping.getByRole("button",{name:"Save button mapping"})).toHaveCount(0);
  await mapping.getByRole("button",{name:"Right stick X · Z"}).click();
  await mapping.getByRole("button",{name:"Release selected axis"}).click();
  await expect(mapping.getByTestId("logical-right-stick")).toHaveAttribute("data-state","partial");
  await mapping.getByRole("button",{name:"Assign axis Z",exact:true}).click();
  await expect(mapping.getByTestId("logical-right-stick")).toHaveAttribute("data-state","mapped");
  await mapping.getByRole("button",{name:"Export session mapping"}).click();
  const text=await mapping.getByRole("textbox",{name:"Session mapping",exact:true}).inputValue();
  expect(text).toMatch(/^WGP-SESSION-1\n3\/1356\/616\//);
  expect(text).not.toMatch(/02:00:00|\/devices\/|\nP /);
  await mapping.getByRole("button",{name:"Release selected axis"}).click();
  await expect(mapping.getByRole("textbox",{name:"Session mapping",exact:true})).toHaveCount(0);
  await mapping.getByRole("button",{name:"Import native profile"}).click();
  await mapping.getByRole("textbox",{name:"Profile text to import"}).fill(text);
  await mapping.getByRole("button",{name:"Validate profile"}).click();
  await mapping.getByRole("button",{name:"Replace unsaved preview"}).click();
  await expect(mapping.getByText("Imported into session preview only.")).toBeVisible();
  await expect(mapping.getByTestId("logical-right-stick")).toHaveAttribute("data-state","mapped");
  await expect(mapping.getByRole("button",{name:"Save axis assignments"})).toHaveCount(0);
});

test("guided mapping detects a held control but replaces preview only after completion",async({page})=>{
  await page.goto("/?scenario=ds3-legacy-usb");
  await page.getByRole("group",{name:"Native USB DualShock 3"}).getByRole("button",{name:"Test input"}).click();
  const tester=page.getByRole("region",{name:"Controller input tester"});
  const mapping=tester.getByRole("region",{name:"Button mapping preview"});
  await tester.getByRole("button",{name:"Map buttons"}).click();
  await mapping.getByRole("button",{name:"Start guided button mapping"}).click();
  const wizard=mapping.getByRole("region",{name:"Guided button mapping"});
  await expect(wizard).toContainText("Detected button: 302");
  await wizard.getByRole("button",{name:"Confirm detected button"}).click();
  await expect(wizard).toContainText("Action 2/16");
  await expect(mapping.getByTestId("logical-button-South")).toHaveAttribute("data-state","unmapped");
  for(let i=1;i<16;i++)await wizard.getByRole("button",{name:"Skip this action"}).click();
  await expect(wizard).toContainText("Guided mapping complete: 1 button assignments");
  await wizard.getByRole("button",{name:"Replace preview with guided mapping"}).click();
  await expect(mapping.getByRole("button",{name:"South · 302"})).toBeVisible();
  await mapping.getByRole("button",{name:"Start guided button mapping"}).click();
  await wizard.getByRole("button",{name:"Cancel guided mapping"}).click();
  await expect(mapping.getByRole("button",{name:"South · 302"})).toBeVisible();
  await expect(mapping.getByRole("button",{name:"Save button mapping"})).toHaveCount(0);
});

test("suggested standard mapping requires explicit preview and save",async({page})=>{
  await page.goto("/?scenario=mixed");
  const card=page.getByRole("group",{name:"Native Fixture DS4"});
  const tester=page.getByRole("region",{name:"Controller input tester"});
  const mapping=tester.getByRole("region",{name:"Button mapping preview"});
  async function open(){
    await card.getByRole("button",{name:"Test input"}).click();
    await tester.getByRole("button",{name:"Map buttons"}).click();
  }
  await open();
  await mapping.getByRole("button",{name:"Preview suggested layout"}).click();
  await expect(mapping.getByRole("button",{name:"South",exact:true})).toBeVisible();
  await mapping.getByRole("button",{name:"Apply suggested preview"}).click();
  await expect(mapping.getByRole("button",{name:"South · 304"})).toBeVisible();
  await expect(mapping.getByTestId("logical-left-stick")).toHaveAttribute("data-state","mapped");
  await expect(mapping.getByTestId("logical-left-analog-trigger")).toHaveAttribute("data-state","unmapped");
  await page.reload();await open();
  await expect(mapping.getByRole("button",{name:"South",exact:true})).toBeVisible();
  await mapping.getByRole("button",{name:"Preview suggested layout"}).click();
  await mapping.getByRole("button",{name:"Apply suggested preview"}).click();
  await mapping.getByRole("button",{name:"Save button mapping"}).click();
  await page.reload();await open();
  await expect(mapping.getByRole("button",{name:"South · 304"})).toBeVisible();
});

test("Spanish dashboard, pairing and player reservations persist across reload",async({page})=>{
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Español",exact:true}).click();
  await expect(page.getByRole("heading",{name:"Gestor de mandos"})).toBeVisible();
  await expect(page.locator("html")).toHaveAttribute("lang","es");
  await expect(page.getByRole("group",{name:"Añadir mando"})).toBeVisible();
  await page.getByRole("button",{name:"Perfiles de jugador"}).click();
  const profiles=page.getByRole("region",{name:"Perfiles de jugador"});
  await expect(profiles.getByRole("group",{name:"Jugador 1"})).toContainText("Disponible");
  await profiles.getByRole("button",{name:"Volver a los dispositivos"}).click();
  await page.getByRole("group",{name:"Añadir mando"}).click();
  await expect(page.getByRole("heading",{name:"Selecciona un dispositivo para emparejar"})).toBeVisible();
  await page.getByRole("button",{name:"Volver a los dispositivos"}).click();
  await page.reload();
  await expect(page.getByRole("heading",{name:"Gestor de mandos"})).toBeVisible();
  await page.getByRole("button",{name:"English",exact:true}).click();
  await expect(page.getByRole("heading",{name:"Gamepad Manager"})).toBeVisible();
  await expect(page.locator("html")).toHaveAttribute("lang","en");
});

test("Spanish advanced screens preserve native export format and read-only capability guidance",async({page})=>{
  await page.goto("/?scenario=mixed");
  await page.getByRole("button",{name:"Español",exact:true}).click();
  const card=page.getByRole("group",{name:"Native Fixture DS4"});
  await card.getByRole("button",{name:"Probar controles"}).click();
  const tester=page.getByRole("region",{name:"Prueba de controles del mando"});
  await expect(tester.getByText(/Familia DualShock 4/)).toBeVisible();
  await tester.getByRole("button",{name:"Asignar botones"}).click();
  const mapping=tester.getByRole("region",{name:"Vista previa de asignación de botones"});
  await mapping.getByRole("button",{name:"Previsualizar distribución sugerida"}).click();
  await mapping.getByRole("button",{name:"Aplicar vista previa sugerida"}).click();
  await expect(mapping.getByRole("button",{name:"Sur · 304"})).toBeVisible();
  await mapping.getByRole("button",{name:"Exportar perfil nativo de botones"}).click();
  await expect(mapping.getByRole("textbox",{name:"Perfil nativo de botones"})).toHaveValue(/^WGP-BUTTONS-1\n/);
  await tester.getByRole("button",{name:"Volver a los dispositivos"}).click();
  await card.getByRole("button",{name:"Capacidades"}).click();
  const caps=page.getByRole("region",{name:"Capacidades del mando"});
  await expect(caps.getByText("La interfaz seleccionada declara vibración")).toBeVisible();
  await caps.getByRole("button",{name:"Volver a los dispositivos"}).click();
  await page.getByRole("button",{name:"Copia de configuración"}).click();
  const backup=page.getByRole("region",{name:"Copia de configuración"});
  await backup.getByRole("button",{name:"Exportar configuración"}).click();
  const exported=JSON.parse(await backup.getByRole("textbox",{name:"Configuración exportada"}).inputValue());
  expect(exported.format).toBe("webos-gamepad-settings");
  expect(exported.version).toBe(1);
});

test("focus observer ignores visual-only changes and recovers when a focused control disappears",async({page})=>{
  await page.goto("/?scenario=four");
  await expect(page.getByRole("group",{name:"DualShock 3 02:00:00:00:00:01"})).toContainText("Native input present");
  const result=await page.evaluate(async()=>{
    const root=document.querySelector("main")!;
    const decoration=document.createElement("span");
    root.appendChild(decoration);
    await Promise.resolve();
    let scans=0;
    const original=Element.prototype.querySelectorAll;
    Element.prototype.querySelectorAll=function(selector:string){
      if(selector===".focusable")scans++;
      return original.call(this,selector);
    };
    try{
      for(let i=0;i<100;i++){
        decoration.className=i%2?"pressed":"released";
        decoration.textContent=String(i);
      }
      await new Promise(resolve=>setTimeout(resolve,30));
      const visualScans=scans;
      const button=document.createElement("button");
      button.className="focusable";
      button.textContent="Temporary test control";
      root.appendChild(button);button.focus();
      await new Promise(resolve=>setTimeout(resolve,30));
      button.remove();
      await new Promise(resolve=>setTimeout(resolve,30));
      return {visualScans,recoveryScans:scans-visualScans,
        focusRecovered:root.contains(document.activeElement)&&document.activeElement?.classList.contains("focusable")};
    }finally{
      Element.prototype.querySelectorAll=original;
      decoration.remove();
    }
  });
  expect(result.visualScans).toBe(0);
  expect(result.recoveryScans).toBeGreaterThan(0);
  expect(result.focusRecovered).toBe(true);
});

test("diagnostic broker readiness distinguishes authenticated mode from input verification",async({page})=>{
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Diagnostic report",exact:true}).click();
  const screen=page.getByRole("region",{name:"Diagnostic report"});
  await screen.getByRole("button",{name:"Check native broker",exact:true}).click();
  await expect(screen.getByRole("status")).toContainText("Native broker ready (explicit recovery).");
  await expect(screen.getByRole("status")).toContainText("120 s");
  await screen.getByRole("button",{name:"Generate diagnostic report"}).click();
  const field=screen.getByRole("textbox",{name:"Diagnostic report text"});
  await expect(field).toBeVisible();
  expect(JSON.parse(await field.inputValue()).broker).toEqual({status:"ok",data:{mode:"recovery",protocolVersion:2}});
});

test("diagnostics distinguishes absent broker from service failure and passive mode",async({page})=>{
  for(const [scenario,message,role] of [["empty","Native broker not running.","status"],["native-error","Native broker unavailable or incompatible.","alert"],["usb","Native broker ready (read-only).","status"]]){
    await page.goto("/?scenario="+scenario);
    await page.getByRole("button",{name:"Diagnostic report",exact:true}).click();
    const screen=page.getByRole("region",{name:"Diagnostic report"});
    await screen.getByRole("button",{name:"Check native broker",exact:true}).click();
    await expect(screen.getByRole(role)).toContainText(message);
  }
});

test("simultaneous tester reports independent event counters and can return to snapshots",async({page})=>{
  await page.goto("/?scenario=four");
  await page.getByRole("button",{name:"Four-player tester"}).click();
  const modal=page.getByRole("region",{name:"Four-player input tester"});
  for(let i=1;i<=4;i++){
    await modal.getByRole("button",{name:"Select test player "+i}).click();
    await modal.getByRole("button",{name:new RegExp("Use .* · event"+(8+i)+"$")}).click();
  }
  await modal.getByRole("button",{name:"Use simultaneous event windows"}).click();
  for(let i=1;i<=4;i++)await expect(modal.getByRole("region",{name:"Test player "+i})).toContainText("Button transitions: 2");
  await expect(modal).toContainText("Gaps between windows are not monitored");
  await modal.getByRole("button",{name:"Use sequential snapshots"}).click();
  await expect(modal.getByRole("region",{name:"Test player 1"})).toContainText("Input readable");
  await expect(modal.getByText("Button transitions: 2",{exact:false})).toHaveCount(0);
});

test("persistent capture accumulates counters, locks selection and stops on modal exit",async({page})=>{
  await page.goto("/?scenario=four");
  const open=()=>page.getByRole("button",{name:"Four-player tester"}).click();
  await open();
  const modal=page.getByRole("region",{name:"Four-player input tester"});
  await modal.getByRole("button",{name:/Use .* · event9$/}).click();
  await modal.getByRole("button",{name:"Start persistent capture"}).click();
  await expect(modal.getByRole("button",{name:"Release test position"})).toBeDisabled();
  const player=modal.getByRole("region",{name:"Test player 1"});
  await expect.poll(async()=>{const match=(await player.innerText()).match(/Button transitions: (\d+)/);return Number(match?.[1]||0);}).toBeGreaterThanOrEqual(4);
  await expect(player.getByLabel("Per-button observed edges")).toContainText(/Button 304: Presses [2-9][0-9]* · Releases/);
  await modal.getByRole("button",{name:"Stop persistent capture"}).click();
  await expect(modal.getByRole("button",{name:"Release test position"})).toBeEnabled();
  await modal.getByRole("button",{name:"Start persistent capture"}).click();
  await expect(player).toContainText("Button transitions:");
  await modal.getByRole("button",{name:"Back to devices"}).click();
  await expect(modal).toHaveCount(0);
  await open();
  await modal.getByRole("button",{name:/Use .* · event9$/}).click();
  await modal.getByRole("button",{name:"Start persistent capture"}).click();
  await expect(player).toContainText("Button transitions:");
});

test("native feedback lab is explicit, synthetic and session-scoped",async({page})=>{
  await page.goto("/?scenario=feedback-lab");
  await page.getByRole("button",{name:"Diagnostic report",exact:true}).click();
  const screen=page.getByRole("region",{name:"Diagnostic report"});
  await expect(screen.getByRole("region",{name:"Native feedback test lab"})).toHaveCount(0);
  await screen.getByRole("button",{name:"Check native broker"}).click();
  const lab=screen.getByRole("region",{name:"Native feedback test lab"});
  await expect(lab).toContainText("Synthetic fixtures only");
  await lab.getByRole("button",{name:"Open feedback test session"}).click();
  await lab.getByRole("button",{name:"LED 2",exact:true}).click();
  await expect(lab).toContainText("LED: 2");
  await lab.getByRole("button",{name:"Test 1 s motor pulse"}).click();
  await expect(lab).toContainText("Motor active");
  await expect(lab.getByText("Fixture 1",{exact:true}).locator("..")).toContainText("Motor idle",{timeout:3000});
  await lab.getByRole("button",{name:"Remove fixture"}).click();
  await expect(lab.getByText("Fixture 1",{exact:true}).locator("..")).toContainText("Disconnected");
  await lab.getByRole("button",{name:"Close feedback test session"}).click();
  await expect(lab.getByRole("button",{name:"Open feedback test session"})).toBeVisible();
});

test("one-shot native feedback rehearsal requires two separate confirmations",async({page})=>{
  await page.goto("/?scenario=feedback-lab");
  await page.getByRole("button",{name:"Diagnostic report",exact:true}).click();
  const screen=page.getByRole("region",{name:"Diagnostic report"});
  const lab=screen.getByRole("region",{name:"One-shot feedback rehearsal"});
  await expect(lab).toHaveCount(0);
  await screen.getByRole("button",{name:"Check native broker"}).click();
  await lab.getByRole("button",{name:"Inspect simulated player LED"}).click();
  await expect(lab).toContainText("Pilot phase: prepared");
  await expect(lab.getByRole("button",{name:"Confirm one simulated action"})).toHaveCount(0);
  await lab.getByRole("button",{name:"Authorize simulated session"}).click();
  await expect(lab).toContainText("Pilot phase: armed");
  await expect(lab).toContainText("LED: 1");
  await lab.getByRole("button",{name:"Confirm one simulated action"}).click();
  await expect(lab).toContainText("LED: 2");
  await expect(lab.getByRole("button",{name:"Confirm one simulated action"})).toHaveCount(0);
  await lab.getByRole("button",{name:"Cancel simulated pilot"}).click();
  await expect(lab).toContainText("Cleanup result: 0");
  await expect(lab).toContainText("LED: 1");
  await lab.getByRole("button",{name:"Inspect simulated motor"}).click();
  await lab.getByRole("button",{name:"Authorize simulated session"}).click();
  await lab.getByRole("button",{name:"Confirm one simulated action"}).click();
  await expect(lab).toContainText("Motor active");
  await expect(lab).toContainText("Motor idle",{timeout:3000});
  await screen.getByRole("button",{name:"Back to devices"}).click();
  await page.getByRole("button",{name:"Diagnostic report",exact:true}).click();
  await screen.getByRole("button",{name:"Check native broker"}).click();
  await lab.getByRole("button",{name:"Inspect simulated motor"}).click();
  await expect(lab).toContainText("Pilot phase: prepared");
});

test("foreground reconnect is opt-in and confirms connection through fresh status",async({page})=>{
  await page.goto("/");
  const card=page.getByRole("group",{name:"DualShock 3 02:00:00:00:00:02"});
  await card.click();
  await card.getByRole("button",{name:"Reconnect recovery"}).click();
  const screen=page.getByRole("region",{name:"Foreground reconnect"});
  await expect(screen).toContainText("Connection attempts: 0/3");
  await screen.getByRole("button",{name:"Enable one reconnect cycle"}).click();
  await expect(screen).toContainText("Connection confirmed by fresh status.",{timeout:8000});
  await expect(screen).toContainText("Connection attempts: 1/3");
  await screen.getByRole("button",{name:"Enable one reconnect cycle"}).click();
  await expect(screen).toContainText("Waiting for disconnection");
  await screen.getByRole("button",{name:"Cancel reconnect observation"}).click();
  await expect(screen).toContainText("Reconnect observation cancelled.");
  await screen.getByRole("button",{name:"Back to devices"}).click();
  await expect(card).toContainText("Bluetooth connected");
});

test("battery monitor refreshes charge state and clears stale values on disconnect",async({page})=>{
  await page.goto("/?scenario=battery-monitor");
  await page.getByRole("group",{name:"Native USB DualShock 3"}).getByRole("button",{name:"Capabilities"}).click();
  const screen=page.getByRole("region",{name:"Controller capabilities"});
  await expect(screen).toContainText("15%");
  await expect(screen).toContainText("Low battery");
  await screen.getByRole("button",{name:"Pause automatic capability refresh"}).click();
  await expect(screen.getByRole("button",{name:"Resume automatic capability refresh"})).toBeVisible();
  await screen.getByRole("button",{name:"Refresh",exact:true}).click();
  await expect(screen).toContainText("8%");
  await expect(screen).toContainText("Critical battery");
  await expect(screen).toContainText("Charge status: discharging");
  await screen.getByRole("button",{name:"Refresh",exact:true}).click();
  await expect(screen).toContainText("Controller changed or disconnected.");
  await expect(screen.getByText("8%",{exact:true})).toHaveCount(0);
  await expect(screen.getByRole("button",{name:"Resume automatic capability refresh"})).toBeDisabled();
});


test("digital cruceta and modern trigger profile is previewed, saved and exported",async({page})=>{
  await page.goto("/?scenario=hat-controller");
  const card=page.getByRole("group",{name:"Native Fixture HAT DS4"});
  const tester=page.getByRole("region",{name:"Controller input tester"});
  const mapping=tester.getByRole("region",{name:"Button mapping preview"});
  await card.getByRole("button",{name:"Test input"}).click();
  await tester.getByRole("button",{name:"Map buttons"}).click();
  await mapping.getByRole("button",{name:"Preview suggested layout"}).click();
  await mapping.getByRole("button",{name:"Apply suggested preview"}).click();
  await expect(mapping.getByTestId("logical-button-Left")).toHaveAttribute("data-state","pressed");
  await expect(mapping.getByTestId("logical-button-Down")).toHaveAttribute("data-state","pressed");
  await expect(mapping.getByTestId("logical-button-Right")).toHaveAttribute("data-state","released");
  await expect(mapping.getByTestId("logical-left-analog-trigger")).toHaveAttribute("data-state","mapped");
  await mapping.getByRole("button",{name:"Save button mapping"}).click();
  await mapping.getByRole("button",{name:"Configure native axis profile"}).click();
  await mapping.getByRole("button",{name:"Save axis assignments"}).click();
  await mapping.getByRole("button",{name:"Export complete native profile"}).click();
  await expect(mapping.getByRole("textbox",{name:"Complete native profile"})).toHaveValue(/^WGP-PAD-2\n/);
  await page.reload();
  await card.getByRole("button",{name:"Test input"}).click();
  await tester.getByRole("button",{name:"Map buttons"}).click();
  await expect(mapping.getByTestId("logical-button-Left")).toHaveAttribute("data-state","pressed");
});

test("DS3 recovery pilot requires confirmation and independently verifies input before refreshing",async({page})=>{
  await page.goto("/?scenario=ds3-recovery-pilot");
  await page.getByRole("button",{name:"Native input inventory"}).click();
  const inventory=page.getByRole("region",{name:"Native input inventory"});
  await inventory.getByRole("button",{name:"Inspect Bluetooth DS3"}).click();
  const diagnostic=inventory.getByRole("region",{name:"Bluetooth DS3 diagnostic"});
  await diagnostic.getByRole("button",{name:"Prepare controller recovery"}).click();
  await expect(diagnostic.getByText("It is not a per-controller change.",{exact:false})).toBeVisible();
  await expect(inventory.getByText("No native gamepad candidates found.")).toBeVisible();
  await diagnostic.getByRole("button",{name:"Confirm recovery until TV restart"}).click();
  await expect(diagnostic.getByRole("status")).toContainText("Activation completed");
  await diagnostic.getByRole("button",{name:"Verify controller input"}).click();
  await expect(diagnostic.getByRole("status")).toContainText("Recovery verified by physical button input");
  await expect(inventory.getByText("MTK HID",{exact:true})).toBeVisible();
  await expect(diagnostic.getByRole("button",{name:"Prepare controller recovery"})).toHaveCount(0);
  await page.keyboard.press("Escape");
  const card=page.getByRole("group",{name:/^DualShock 3 02:00:00:00:00:07$/i});
  await expect(card).toContainText("Native input present");
  await card.click();
  await expect(card.getByRole("button",{name:"Test input"})).toBeVisible();
  await expect(page.getByRole("group",{name:"Native MTK HID"})).toHaveCount(0);
  await card.getByRole("button",{name:"Test input"}).click();
  const tester=page.getByRole("region",{name:"Controller input tester"});
  await tester.getByRole("button",{name:"Map buttons"}).click();
  const mapping=tester.getByRole("region",{name:"Button mapping preview"});
  await expect(mapping.getByText(/provisional MTK Bluetooth layout/)).toBeVisible();
  await mapping.getByRole("button",{name:"Preview suggested layout"}).click();
  await mapping.getByRole("button",{name:"Apply suggested preview"}).click();
  await expect(mapping.getByRole("button",{name:"South · 302"})).toBeVisible();
  await expect(mapping.getByTestId("logical-right-stick")).toHaveAttribute("data-state","mapped");
  await expect(mapping.getByRole("button",{name:"Save button mapping"})).toHaveCount(0);
  await mapping.getByRole("button",{name:"Export session mapping"}).click();
  await expect(mapping.getByRole("textbox",{name:"Session mapping",exact:true})).toHaveValue(/^WGP-SESSION-1\n5\/1356\/616\/256\n/);
});

test("DS3 activation-only selects the pinned second controller without changing the generic driver",async({page})=>{
  await page.goto("/?scenario=ds3-activation-pilot");
  await page.getByRole("button",{name:"Native input inventory"}).click();
  const inventory=page.getByRole("region",{name:"Native input inventory"});
  await inventory.getByRole("button",{name:"Inspect Bluetooth DS3"}).click();
  const diagnostic=inventory.getByRole("region",{name:"Bluetooth DS3 diagnostic"});
  await expect(diagnostic.getByText("Selected for activation")).toBeVisible();
  await expect(diagnostic.getByRole("listitem").filter({hasText:"Selected for activation"})).toContainText("02:00:00:00:00:08");
  await diagnostic.getByRole("button",{name:"Prepare controller activation"}).click();
  await expect(diagnostic.getByText("does not change driver matching",{exact:false})).toBeVisible();
  await expect(diagnostic.getByRole("button",{name:"Confirm recovery until TV restart"})).toHaveCount(0);
  await diagnostic.getByRole("button",{name:"Confirm controller activation"}).click();
  await expect(diagnostic.getByRole("status")).toContainText("Activation completed");
  await diagnostic.getByRole("button",{name:"Verify controller input"}).click();
  await expect(diagnostic.getByRole("status")).toContainText("Recovery verified by physical button input");
  await expect(inventory.getByText("MTK HID",{exact:true})).toHaveCount(2);
  await expect(diagnostic.getByRole("button",{name:"Prepare controller activation"})).toHaveCount(0);
});

test("rooted DS3 helper shows players and LEDs and unlinks and relinks pads",async({page})=>{
  const errors:string[]=[];
  page.on("pageerror",error=>errors.push(error.message));
  await page.goto("/?scenario=ds3-helper");
  const cards=page.getByRole("group",{name:/^Native /});
  await expect(cards).toHaveCount(3);
  await expect(cards.filter({hasText:"Player 1 · LED set"})).toHaveCount(1);
  await expect(cards.filter({hasText:"Player 3 · LED not set"})).toHaveCount(1);
  await page.getByRole("button",{name:"PS3 controllers"}).click();
  const helper=page.getByRole("region",{name:"PS3 controllers"});
  await expect(helper.getByRole("status").first()).toContainText("Helper running · TV Bluetooth address 20:3d:bd:95:ea:25");
  const second=helper.getByRole("listitem",{name:"34:c7:31:1c:22:3a"});
  await expect(second).toContainText("Player 2");
  await expect(second).toContainText("USB: paired to this TV");
  await second.getByRole("button",{name:"Unlink"}).click();
  await expect(helper.getByText("Unlinked. Hold the PS button",{exact:false})).toBeVisible();
  const unlinked=helper.getByRole("listitem",{name:"34:c7:31:1c:22:3a"});
  await expect(unlinked.getByRole("button",{name:"Link again"})).toBeVisible();
  await page.getByRole("button",{name:"Back to devices"}).click();
  await expect(cards).toHaveCount(2);
  // Unlink from a dashboard card.
  await cards.filter({hasText:"Player 3"}).getByRole("button",{name:"Unlink"}).click();
  await expect(cards).toHaveCount(1);
  await page.getByRole("button",{name:"PS3 controllers"}).click();
  await helper.getByRole("listitem",{name:"34:c7:31:1c:22:3a"}).getByRole("button",{name:"Link again"}).click();
  await expect(helper.getByText("Linked again.",{exact:false})).toBeVisible();
  await expect(helper.getByRole("listitem",{name:"34:c7:31:1c:22:3a"})).toContainText("Player 2");
  await expect(helper.getByRole("listitem",{name:"00:1b:fb:f3:dc:39"}).getByRole("button",{name:"Link again"})).toBeVisible();
  expect(errors).toEqual([]);
});

test("PS3 controllers screen is hidden without the rooted helper",async({page})=>{
  await page.goto("/");
  await expect(page.getByText("Simulation mode: default")).toBeVisible();
  await expect(page.getByRole("button",{name:"PS3 controllers"})).toHaveCount(0);
});
