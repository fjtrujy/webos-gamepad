<script lang="ts">
  import {t,localMessage} from "./localization";
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { manager, isMock, scenario, simulateDs3Reconnect } from "./backend";
  import { errorMessage, type NativeInput, type Ds3Inspection } from "./management";
  import { observeDs3, type Ds3Observation } from "./ds3-observation";
  import { compareHost, type AdapterStatus, type HostComparison } from "./adapter-status";

  export let input: NativeInput;
  let info: Ds3Inspection;
  let busy = false;
  let error = "";
  let alive = false;
  let adapters: AdapterStatus[] = [];
  let hostComparison: HostComparison = "unavailable";
  let adapterError = "";
  let observation: Ds3Observation;
  let observing = false;
  let observationError = "";
  let deadline = 0;
  let generation = 0;
  let timer: ReturnType<typeof setTimeout>;
  let deadlineTimer: ReturnType<typeof setTimeout>;
  let polling = false;
  function stopObservation() {
    generation++;
    observing = false;
    clearTimeout(timer);
    clearTimeout(deadlineTimer);
  }
  async function poll(token: number) {
    if (!alive || !observing || token !== generation) return;
    if (polling) { timer = setTimeout(() => poll(token), 100); return; }
    if (Date.now() >= deadline) {
      stopObservation();
      observationError = "No matching Bluetooth controller observed within 30 seconds. Check its stored host and try again.";
      return;
    }
    polling = true;
    try {
      const current = await manager.listAdapters();
      if (!alive || token !== generation) return;
      if (compareHost(info.previousHost, current) !== "matches") {
        stopObservation();
        observationError = "TV Bluetooth adapter changed or became unavailable. Read the controller again.";
        return;
      }
      const inputs = await manager.listNativeInputs();
      if (!alive || token !== generation) return;
      if (Date.now() >= deadline) {
        stopObservation();
        observationError = "Observation timed out. Try again.";
        return;
      }
      observation = observeDs3(info.controllerAddress, input, inputs);
      if (observation.state === "present" || observation.state === "conflict") {
        stopObservation();
        return;
      }
    } catch (failure) {
      if (alive && token === generation) { stopObservation(); observationError = errorMessage(failure); }
      return;
    } finally { polling = false; }
    if (alive && token === generation && observing) timer = setTimeout(() => poll(token), 500);
  }
  function startObservation() {
    if (!info || busy || observing || hostComparison !== "matches") return;
    observing = true;
    observation = undefined;
    observationError = "";
    deadline = Date.now() + 30000;
    deadlineTimer = setTimeout(() => {
      stopObservation();
      observationError = "No matching Bluetooth controller observed within 30 seconds. Check its stored host and try again.";
    }, 30000);
    void poll(++generation);
  }
  function visibility() {
    if (document.hidden && observing) {
      stopObservation();
      observationError = "Observation stopped while the app was hidden.";
    }
  }
  async function inspect() {
    if (!alive || busy || observing || polling) return;
    busy = true;
    info = undefined;
    error = "";
    adapters = [];
    hostComparison = "unavailable";
    adapterError = "";
    observation = undefined;
    observationError = "";
    try {
      const result = await manager.inspectDs3(input);
      if (!alive) return;
      info = result;
      try {
        const status = await manager.listAdapters();
        if (alive) { adapters = status; hostComparison = compareHost(result.previousHost, status); }
      } catch (failure) { if (alive) adapterError = errorMessage(failure); }
    } catch (failure) { if (alive) error = errorMessage(failure); }
    finally { if (alive) busy = false; }
  }
  onMount(() => { alive = true; document.addEventListener("visibilitychange", visibility); void inspect(); });
  onDestroy(() => { alive = false; stopObservation(); document.removeEventListener("visibilitychange", visibility); });
  function back(event: KeyboardEvent) {
    if (event.key === "Escape" || event.keyCode === 461) { event.preventDefault(); closeModal(); }
  }
</script>
<section class="inspection focusableArea" aria-label={$t("USB DualShock 3 inspection")}>
  <h1>{$t("USB DualShock 3 inspection")}</h1>
  {#if isMock}<p>Simulated feature reports (no hardware)</p>{/if}
  <p>{$t("Read the selected controller's reported Bluetooth identity and stored host. No pairing or host write is performed. Reading F2 can activate USB input; it does not authenticate the controller.")}</p>
  <button class="focusable" on:click={() => closeModal()}>{$t("Back to devices")}</button>
  <button class="focusable" aria-disabled={busy || observing} on:click={inspect}>{$t(busy ? "Reading" : "Read again")}</button>
  {#if error}
    <p role="alert">{error}</p>
    <p>{$t("Check that the controller is connected with a USB data cable. An unsupported clone, driver, missing hidraw device or permission failure can prevent inspection.")}</p>
  {:else if info}
    <dl><dt>{$t("Controller address (reported)")}</dt><dd>{info.controllerAddress}</dd>
    <dt>{$t("Stored Bluetooth host")}</dt><dd>{info.previousHost}</dd></dl>
    {#if busy}
      <p>{$t("Checking the TV's Bluetooth adapter…")}</p>
    {:else if hostComparison === "matches"}
      <p>{$t("The stored host matches the reported powered TV adapter:")} {adapters[0].address}.</p>
    {:else if hostComparison === "different"}
      <p>{$t("The stored host differs from the reported TV adapter:")} {adapters[0].address}. {$t("USB pairing is required before this guided reconnection.")}</p>
    {:else if hostComparison === "ambiguous"}
      <p>{$t("Multiple Bluetooth adapters reported. The manager cannot select a host safely.")}</p>
    {:else}
      <p>{$t("TV Bluetooth adapter unavailable or not verified.")} {adapterError}</p>
    {/if}
    <p role="status">{$t("Read complete. Host-address writes are disabled in this development build.")}</p>
    <p>{$t("USB host assignment and the TV's Bluetooth bond are separate. Forgetting the Bluetooth bond does not erase the controller's stored host.")}</p>
    <h2>{$t("Observe an existing Bluetooth connection")}</h2>
    <p>{$t("If this controller already stores the TV as its host, disconnect its USB cable and press PS. Observation does not start discovery or modify the Bluetooth bond.")}</p>
    {#if observing}
      <button class="focusable" on:click={stopObservation}>{$t("Cancel observation")}</button>
      {#if isMock && scenario === "ds3-reconnect"}<button class="focusable" on:click={simulateDs3Reconnect}>Simulate unplug and PS</button>{/if}
      <p>{$t(observation?.state === "usb-present" ? "Selected USB controller is still present." : "Looking for the reported Bluetooth identity…")}</p>
    {:else}
      <button class="focusable" aria-disabled={busy || hostComparison !== "matches"} on:click={startObservation}>{$t("Observe Bluetooth connection")}</button>
    {/if}
    {#if observationError}<p role="alert">{$localMessage(observationError)}</p>{/if}
    {#if observation?.state === "present"}
      <p role="status">{$t("Matching Bluetooth input candidate observed. Return to the dashboard and test its controls. Pairing and input activation have not been verified.")}</p>
    {:else if observation?.state === "conflict"}
      <p role="alert">{$t("Conflicting controller identity; no connection inferred.")}</p>
    {/if}
  {:else}
    <p>{$t("Reading USB feature reports…")}</p>
  {/if}
</section>
<svelte:window on:keydown={back} />
<style>
  .inspection { position: absolute; z-index: 99999; top: 0; left: 0; right: 0; bottom: 0;
    padding: 5vh 7vw; overflow: auto; color: #eee; background: #263238; text-align: left; }
  h1 { font-size: 2em; }
  p { line-height: 1.5; max-width: 75ch; }
  button { color: #eee; background: #37474f; margin: 4px; }
  dl { background: #37474f; padding: 20px; }
  dt { margin-top: 12px; }
  dd { font-family: monospace; font-size: 1.4em; margin: 8px 0; }
</style>
