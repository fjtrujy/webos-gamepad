<script lang="ts">
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { manager, isMock } from "./backend";
  import { errorMessage, type NativeInput, type Ds3Inspection } from "./management";

  export let input: NativeInput;
  let info: Ds3Inspection;
  let busy = false;
  let error = "";
  let alive = false;
  async function inspect() {
    if (!alive || busy) return;
    busy = true;
    info = undefined;
    error = "";
    try {
      const result = await manager.inspectDs3(input);
      if (alive) info = result;
    } catch (failure) { if (alive) error = errorMessage(failure); }
    finally { if (alive) busy = false; }
  }
  onMount(() => { alive = true; void inspect(); });
  onDestroy(() => { alive = false; });
  function back(event: KeyboardEvent) {
    if (event.key === "Escape" || event.keyCode === 461) { event.preventDefault(); closeModal(); }
  }
</script>
<section class="inspection focusableArea" aria-label="USB DualShock 3 inspection">
  <h1>USB DualShock 3 inspection</h1>
  {#if isMock}<p>Simulated feature reports (no hardware)</p>{/if}
  <p>Read the selected controller's reported Bluetooth identity and stored host. This does not pair, activate, authenticate or modify the controller.</p>
  <button class="focusable" on:click={() => closeModal()}>Back to devices</button>
  <button class="focusable" aria-disabled={busy} on:click={inspect}>{busy ? "Reading" : "Read again"}</button>
  {#if error}
    <p role="alert">{error}</p>
    <p>Check that the controller is connected with a USB data cable. An unsupported clone, driver, missing hidraw device or permission failure can prevent inspection.</p>
  {:else if info}
    <dl><dt>Controller address (reported)</dt><dd>{info.controllerAddress}</dd>
    <dt>Stored Bluetooth host</dt><dd>{info.previousHost}</dd></dl>
    <p role="status">Read complete. Host-address writes are disabled in this development build.</p>
    <p>USB host assignment and the TV's Bluetooth bond are separate. Forgetting the Bluetooth bond does not erase the controller's stored host.</p>
  {:else}
    <p>Reading USB feature reports…</p>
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
