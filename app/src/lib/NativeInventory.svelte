<script lang="ts">
  import {t,localMessage} from "./localization";
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { manager } from "./backend";
  import { errorMessage, type NativeInput } from "./management";
  import { controllerFamily } from "./controller-family";

  let devices: NativeInput[] = [];
  let busy = false;
  let error = "";
  let alive = true;

  async function refresh() {
    if (busy) return;
    busy = true;
    error = "";
    try {
      const inputs = await manager.listNativeInputs();
      if (alive) devices = inputs;
    } catch (failure) {
      if (alive) { error = errorMessage(failure); devices = []; }
    } finally { if (alive) busy = false; }
  }

  function hex(value: number) { return ("0000" + value.toString(16)).slice(-4); }
  function exit() { closeModal(); }
  function handleKeydown(event: KeyboardEvent) {
    if (event.key === "Escape" || event.keyCode === 461) {
      event.preventDefault();
      exit();
    }
  }

  onMount(() => { void refresh(); });
  onDestroy(() => { alive = false; });
</script>

<section class="inventory-modal focusableArea" aria-label={$t("Native input inventory")}>
  <div class="heading">
    <h1>{ $t("Native input inventory") }</h1>
    <p>{ $t("USB and Bluetooth gamepad candidates reported by Linux. These entries may also appear in the Bluetooth dashboard; input and activation are not yet verified.") }</p>
    <button class="focusable" aria-disabled={busy} on:click={refresh}>{$t(busy ? "Refreshing" : "Refresh")}</button>
    <button class="focusable" on:click={exit}>{ $t("Back to devices") }</button>
  </div>
  {#if error}
    <p role="alert">{error}</p>
  {:else if !busy && devices.length === 0}
    <p>{ $t("No native gamepad candidates found.") }</p>
  {:else}
    <ul>
      {#each devices as device}
        <li>
          <strong>{device.name || $t("Unnamed controller")}</strong>
          <span>{device.bus === 3 ? "USB" : "Bluetooth"} | {hex(device.vendor)}:{hex(device.product)}</span>
          <span>{ $t("Reported family") }: {$localMessage(controllerFamily(device).label)}</span>
          <span>{$localMessage(controllerFamily(device).guidance)}</span>
          <span>{device.event}{device.joystick ? " / " + device.joystick : ""}</span>
        </li>
      {/each}
    </ul>
  {/if}
</section>

<svelte:window on:keydown={handleKeydown} />

<style>
  .inventory-modal {
    position: absolute;
    z-index: 99999;
    top: 0;
    left: 0;
    right: 0;
    bottom: 0;
    padding: 5vh 7vw;
    overflow: auto;
    color: #eee;
    background: #263238;
    text-align: left;
  }
  h1 { font-size: 2em; }
  p { max-width: 70ch; line-height: 1.5; }
  button { margin: 0 12px 12px 0; color: #eee; background: #37474f; }
  ul { padding: 0; list-style: none; }
  li { margin: 12px 0; padding: 16px; background: #37474f; display: flex; flex-direction: column; }
  li span { margin-top: 6px; }
</style>
