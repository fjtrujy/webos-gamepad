<script lang="ts">
  import {t,localMessage} from "./localization";
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { manager } from "./backend";
  import { errorMessage, type NativeInput } from "./management";
  import { controllerFamily } from "./controller-family";
  import type {Ds3RecoveryCandidate} from "../../../services/web-input/src/ds3-recovery-status";

  let devices: NativeInput[] = [];
  let busy = false;
  let error = "";
  let alive = true;
  let ds3Busy=false;
  let ds3Error="";
  let ds3Candidates:Ds3RecoveryCandidate[]|undefined;
  let generation=0;
  const driverLabels={unbound:"Driver not bound",generic:"Generic HID driver",sony:"Sony HID driver",other:"Other HID driver"} as const;

  async function inspectDs3(){
    if(!alive||busy||ds3Busy||document.hidden)return;
    ds3Busy=true;ds3Error="";ds3Candidates=undefined;
    const token=++generation;
    try{
      const status=await manager.ds3RecoveryStatus();
      if(alive&&token===generation&&!document.hidden)ds3Candidates=status.candidates;
    }catch(failure){if(alive&&token===generation&&!document.hidden)ds3Error=errorMessage(failure);}
    finally{if(alive&&token===generation)ds3Busy=false;}
  }
  function clearDs3(){generation++;ds3Busy=false;ds3Error="";ds3Candidates=undefined;}
  function visibility(){if(document.hidden)clearDs3();}

  async function refresh() {
    if (busy||ds3Busy) return;
    clearDs3();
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

  onMount(() => { document.addEventListener("visibilitychange",visibility);void refresh(); });
  onDestroy(() => { alive = false;generation++;document.removeEventListener("visibilitychange",visibility); });
</script>

<section class="inventory-modal focusableArea" aria-label={$t("Native input inventory")}>
  <div class="heading">
    <h1>{ $t("Native input inventory") }</h1>
    <p>{ $t("USB and Bluetooth gamepad candidates reported by Linux. These entries may also appear in the Bluetooth dashboard; input and activation are not yet verified.") }</p>
    <button class="focusable" aria-disabled={busy||ds3Busy} on:click={refresh}>{$t(busy ? "Refreshing" : "Refresh")}</button>
    <button class="focusable" aria-disabled={busy||ds3Busy} on:click={inspectDs3}>{$t(ds3Busy?"Checking Bluetooth DS3":"Inspect Bluetooth DS3")}</button>
    <button class="focusable" on:click={exit}>{ $t("Back to devices") }</button>
  </div>
  {#if ds3Error}
    <p role="alert">{$t("Bluetooth DS3 diagnostic unavailable")}: {ds3Error}</p>
  {:else if ds3Candidates}
    <section aria-label={$t("Bluetooth DS3 diagnostic")}>
      <h2>{$t("Bluetooth DS3 diagnostic")}</h2>
      <p>{$t("Read-only HID binding status. A bound driver does not prove that controls work.")}</p>
      {#if ds3Candidates.length===0}
        <p>{$t("No matching Bluetooth DS3 HID instances found.")}</p>
      {:else}
        {#if ds3Candidates.length>1}<p>{$t("Multiple matching instances; recovery scope would be ambiguous.")}</p>{/if}
        <ul>
          {#each ds3Candidates as candidate}
            <li><strong>{candidate.address}</strong><span>{candidate.instance}</span><span>{$t(driverLabels[candidate.driver])}</span></li>
          {/each}
        </ul>
      {/if}
    </section>
  {/if}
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
