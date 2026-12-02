<script lang="ts">
  import {t,localMessage} from "./localization";
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { manager } from "./backend";
  import { errorMessage, type NativeInput } from "./management";
  import { controllerFamily } from "./controller-family";
  import type {Ds3RecoveryCandidate,Ds3RecoveryRequest,Ds3RecoveryResult} from "../../../services/web-input/src/ds3-recovery-status";

  let devices: NativeInput[] = [];
  let busy = false;
  let error = "";
  let alive = true;
  let ds3Busy=false;
  let ds3Error="";
  let ds3BrokerAbsent=false;
  let ds3Candidates:Ds3RecoveryCandidate[]|undefined;
  let generation=0;
  let recoveryAvailable=false,recoveryBusy=false,recoveryError="";
  let activationTarget:string|undefined;
  let recovery:Ds3RecoveryResult|undefined;
  const recoveryLabels={
    prepared:"Recovery prepared. Confirm within 30 seconds.",cancelled:"Recovery cancelled. Changes already made are not undone.",
    changed:"Controller or recovery session changed. No retry.","attempt-denied":"Recovery attempt unavailable or already consumed this boot.",
    "bind-uncertain":"Driver binding uncertain. No retry.","activation-uncertain":"Controller activation uncertain. No retry.",
    "await-input":"Activation completed. Verify a fresh physical button press.","input-unverified":"A fresh controller button press could not be verified.",ready:"Recovery verified by physical button input."
  } as const;
  const driverLabels={unbound:"Driver not bound",generic:"Generic HID driver",sony:"Sony HID driver",other:"Other HID driver"} as const;

  async function inspectDs3(){
    if(!alive||busy||ds3Busy||recoveryBusy||cancellable(recovery)||document.hidden)return;
    clearDs3();ds3Busy=true;
    const token=++generation;
    try{
      const status=await manager.ds3RecoveryStatus();
      if(alive&&token===generation&&!document.hidden){ds3Candidates=status.candidates;recoveryAvailable=status.recoveryAvailable===true;activationTarget=status.activationTarget;}
    }catch(failure){
      if(alive&&token===generation&&!document.hidden){
        ds3Error=errorMessage(failure);
        // The diagnostic requires the authorized native reader. Ask only
        // for its read-only status; never start it or fall back on failure.
        try{
          const broker=await manager.brokerStatus();
          if(alive&&token===generation&&!document.hidden)ds3BrokerAbsent=broker.mode==="absent";
        }catch{/* Preserve the original diagnostic failure. */}
      }
    }
    finally{if(alive&&token===generation)ds3Busy=false;}
  }
  function cancellable(result:Ds3RecoveryResult|undefined){return result&&(result.phase==="prepared"||result.phase==="await-input");}
  function discard(result:Ds3RecoveryResult|undefined){if(cancellable(result))void manager.recoverDs3({action:"cancel",token:result!.token}).catch(()=>{});}
  function clearDs3(){generation++;if(!recoveryBusy)discard(recovery);recoveryBusy=false;recoveryAvailable=false;activationTarget=undefined;recovery=undefined;recoveryError="";ds3Busy=false;ds3Error="";ds3BrokerAbsent=false;ds3Candidates=undefined;}
  function visibility(){if(document.hidden)clearDs3();}

  async function runRecovery(request:Ds3RecoveryRequest){
    if(!alive||busy||ds3Busy||recoveryBusy||document.hidden)return;
    recoveryBusy=true;recoveryError="";
    const epoch=generation,previous=recovery;
    const current=()=>alive&&epoch===generation&&!document.hidden;
    let result:Ds3RecoveryResult|undefined;
    try{
      // Only verification can poll; preparation and confirmation are never retried.
      const windows=request.action==="verify"?24:1;
      for(let i=0;i<windows;i++){
        if(request.action==="verify")await new Promise(resolve=>setTimeout(resolve,200));
        if(!current()){discard(result||previous);return;}
        result=await manager.recoverDs3(request);
        if(!current()){discard(result);return;}
        if(!!result.activationOnly!==(request.action==="prepare"?!!activationTarget:!!previous?.activationOnly))
          throw new Error("DS3 recovery mode changed");
        recovery=result;
        if(request.action!=="verify"||result.phase!=="await-input")break;
      }
      if(result?.phase==="ready"){
        recoveryAvailable=false;
        // Refresh from the actual inventories; never fabricate the new binding.
        const inputs=await manager.listNativeInputs();if(current())devices=inputs;
        const status=await manager.ds3RecoveryStatus();if(current())ds3Candidates=status.candidates;
      }
    }catch(failure){
      if(current()){recoveryError=errorMessage(failure);recoveryAvailable=false;if(result?.phase!=="ready")recovery=undefined;}
      discard(result||previous);
    }finally{if(current())recoveryBusy=false;}
  }
  function prepareRecovery(){const c=activationTarget?ds3Candidates?.find(row=>row.instance===activationTarget&&row.driver==="generic"):ds3Candidates?.[0];if(recoveryAvailable&&!recovery&&c&&(activationTarget?c.driver==="generic":c.driver==="unbound"))void runRecovery({action:"prepare",address:c.address,instance:c.instance});}
  function confirmRecovery(){if(recovery?.phase==="prepared")void runRecovery({action:"confirm",token:recovery.token,confirmed:true,scopeAcknowledged:true});}
  function verifyRecovery(){if(recovery?.phase==="await-input")void runRecovery({action:"verify",token:recovery.token});}
  function cancelRecovery(){if(cancellable(recovery))void runRecovery({action:"cancel",token:recovery!.token});}

  async function refresh() {
    if (busy||ds3Busy||recoveryBusy||cancellable(recovery)) return;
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
  onDestroy(() => { alive = false;clearDs3();document.removeEventListener("visibilitychange",visibility); });
</script>

<section class="inventory-modal focusableArea" aria-label={$t("Native input inventory")}>
  <div class="heading">
    <h1>{ $t("Native input inventory") }</h1>
    <p>{ $t("USB and Bluetooth gamepad candidates reported by Linux. These entries may also appear in the Bluetooth dashboard; input and activation are not yet verified.") }</p>
    <button class="focusable" aria-disabled={busy||ds3Busy||recoveryBusy||!!cancellable(recovery)} on:click={refresh}>{$t(busy ? "Refreshing" : "Refresh")}</button>
    <button class="focusable" aria-disabled={busy||ds3Busy||recoveryBusy||!!cancellable(recovery)} on:click={inspectDs3}>{$t(ds3Busy?"Checking Bluetooth DS3":"Inspect Bluetooth DS3")}</button>
    <button class="focusable" on:click={exit}>{ $t("Back to devices") }</button>
  </div>
  {#if ds3Error}
    <p role="alert">{$t("Bluetooth DS3 diagnostic unavailable")}: {ds3Error}</p>
    {#if ds3BrokerAbsent}
      <p>{$t("The native input broker is not running. Bluetooth driver status cannot be checked here. This does not mean that pairing failed.")}</p>
    {/if}
  {:else if ds3Candidates}
    <section aria-label={$t("Bluetooth DS3 diagnostic")}>
      <h2>{$t("Bluetooth DS3 diagnostic")}</h2>
      <p>{$t("Read-only HID binding status. A bound driver does not prove that controls work.")}</p>
      {#if ds3Candidates.length===0}
        <p>{$t("No matching Bluetooth DS3 HID instances found.")}</p>
      {:else}
        {#if ds3Candidates.length>1&&!activationTarget}<p>{$t("Multiple matching instances; recovery scope would be ambiguous.")}</p>{/if}
        <ul>
          {#each ds3Candidates as candidate}
            <li><strong>{candidate.address}</strong><span>{candidate.instance}</span><span>{$t(driverLabels[candidate.driver])}</span>{#if candidate.instance===activationTarget}<span>{$t("Selected for activation")}</span>{/if}</li>
          {/each}
        </ul>
      {/if}
      {#if recoveryAvailable&&!recovery&&!recoveryError}
        <button class="focusable" aria-disabled={recoveryBusy} on:click={prepareRecovery}>{$t(activationTarget?"Prepare controller activation":"Prepare controller recovery")}</button>
      {:else if !recovery&&!recoveryError&&ds3Candidates.length===1&&ds3Candidates[0].driver==="unbound"}
        <p>{$t("The Bluetooth HID instance exists, but no driver is bound. Recovery is not currently available. Re-pairing is not indicated by this finding alone.")}</p>
      {/if}
      {#if recovery?.phase==="prepared"}
        {#if recovery.activationOnly}
          <p>{$t("The generic driver is already bound. Activation applies only to the selected controller connection and does not change driver matching.")}</p>
          <button class="focusable" aria-disabled={recoveryBusy} on:click={confirmRecovery}>{$t("Confirm controller activation")}</button>
        {:else}
          <p>{$t("This changes driver matching for Bluetooth DualShock 3 controllers until the TV restarts. It is not a per-controller change. Only one attempt is allowed per boot.")}</p>
          <button class="focusable" aria-disabled={recoveryBusy} on:click={confirmRecovery}>{$t("Confirm recovery until TV restart")}</button>
        {/if}
      {:else if recovery?.phase==="await-input"}
        <p>{$t("Press and release buttons repeatedly during input verification.")}</p>
        <button class="focusable" aria-disabled={recoveryBusy} on:click={verifyRecovery}>{$t("Verify controller input")}</button>
      {/if}
      {#if cancellable(recovery)}<button class="focusable" aria-disabled={recoveryBusy} on:click={cancelRecovery}>{$t("Cancel recovery")}</button>{/if}
      {#if recoveryBusy}<p>{$t("Checking recovery session…")}</p>{/if}
      {#if recovery}<p role="status">{$t(recoveryLabels[recovery.phase])}</p>{/if}
      {#if recoveryError}<p role="alert">{$t("Recovery result unavailable. Do not retry automatically.")}: {recoveryError}</p>{/if}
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
