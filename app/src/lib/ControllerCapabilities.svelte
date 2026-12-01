<script lang="ts">
  import {t,localMessage} from "./localization";
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { manager, isMock } from "./backend";
  import type { NativeInput } from "./management";
  import {readFreshCapabilities,currentCapabilities,batteryBand,CAPABILITY_POLL_MS,type CapabilityReading} from "./capability-monitor";
  import type { Capabilities } from "./capabilities";
  export let input: NativeInput;
  let reading:CapabilityReading={state:"reading"};
  let caps:Capabilities|undefined;
  $: caps=reading.state==="fresh"?reading.caps:undefined;
  let busy=false,alive=false,generation=0,monitoring=true,changed=false;
  let timer:ReturnType<typeof setTimeout>;
  let ageTimer:ReturnType<typeof setInterval>;
  async function refresh(){
    clearTimeout(timer);
    if(busy||!alive||document.hidden||changed)return;
    const token=generation;
    busy=true;
    const active=()=>alive&&token===generation&&!document.hidden;
    try{
      const next=await readFreshCapabilities(input,manager,active,()=>performance.now());
      if(active()){reading=next;if(next.state==="changed")changed=true;}
    }finally{
      busy=false;
      if(alive&&!document.hidden&&!changed&&monitoring)timer=setTimeout(refresh,token===generation?CAPABILITY_POLL_MS:0);
    }
  }
  function toggle(){
    monitoring=!monitoring;clearTimeout(timer);
    if(monitoring)void refresh();
  }
  function visibility(){
    generation++;clearTimeout(timer);reading={state:"paused"};
    if(!document.hidden&&!changed&&monitoring)void refresh();
  }
  onMount(()=>{
    alive=true;document.addEventListener("visibilitychange",visibility);
    ageTimer=setInterval(()=>{reading=currentCapabilities(reading,performance.now());},1000);
    void refresh();
  });
  onDestroy(()=>{alive=false;generation++;clearTimeout(timer);clearInterval(ageTimer);document.removeEventListener("visibilitychange",visibility);});
  function back(event: KeyboardEvent) {
    if (event.key === "Escape" || event.keyCode === 461) { event.preventDefault(); closeModal(); }
  }
</script>
<section class="capabilities focusableArea" aria-label={$t("Controller capabilities")}>
  <h1>{input.name} {$t("capabilities")}</h1>
  {#if isMock}<p>Simulated battery and LED metadata</p>{/if}
  <p>{$t("Read-only metadata from the selected native device. Missing entries do not prove that the hardware lacks a feature.")}</p>
  <button class="focusable" on:click={() => closeModal()}>{$t("Back to devices")}</button>
  <button class="focusable" aria-disabled={busy||changed} on:click={refresh}>{$t(busy ? "Reading" : "Refresh")}</button>
  <button class="focusable" disabled={changed} aria-pressed={monitoring} on:click={toggle}>{$t(monitoring?"Pause automatic capability refresh":"Resume automatic capability refresh")}</button>
  {#if changed}<p role="alert">{$t("Controller changed or disconnected. Reopen capabilities from the device list.")}</p>
  {:else if reading.state==="unavailable"}<p role="alert">{$t("Capability reading unavailable.")}</p>
  {:else if reading.state==="stale"||reading.state==="paused"}<p role="status">{$t("Capability reading expired or paused. Refresh to get current values.")}</p>
  {:else if caps}
    <h2>{$t("Battery")}</h2>
    <p>{caps.batteryPresent ? (caps.capacity === null ? $t("Capacity unavailable") : caps.capacity + "%") : $t("No owned battery metadata found")}</p>
    {#if batteryBand(caps)==="critical"||batteryBand(caps)==="low"}<p role="status">{$t(batteryBand(caps)==="critical"?"Critical battery":"Low battery")}</p>{/if}
    {#if caps.batteryPresent}<p>{$t("Charge status")}: {$localMessage(caps.charge)}</p>{/if}
    <h2>{$t("LEDs")}</h2>
    <p>{caps.ledCount} {$t("readable LED entries detected. Player assignment and LED writes are not enabled.")}</p>
    {#if caps.playerLedMask!==undefined}
      <p>{$t("Driver-reported player LEDs (not physical verification)")}</p>
      <p>{#each [1,2,3,4] as player}<span>LED {player}: {(caps.playerLedMask & (1<<(player-1)))!==0?$t("On"):$t("Off")} · </span>{/each}</p>
    {/if}
    {#if caps.lightbar}
      <p>{$t("Driver-reported lightbar (not physical verification)")}</p>
      <p>RGB: {caps.lightbar.red}, {caps.lightbar.green}, {caps.lightbar.blue} · {$t(caps.lightbar.enabled?"On":"Off")}</p>
    {/if}
    {#if caps.playstationVersions}
      {#if caps.playstationVersions.firmware!==undefined}<p>{$t("Firmware version")}: {caps.playstationVersions.firmware}</p>{/if}
      {#if caps.playstationVersions.hardware!==undefined}<p>{$t("Hardware version")}: {caps.playstationVersions.hardware}</p>{/if}
    {/if}
    {#if caps.dualsenseLeds?.lightbar}
      <p>{$t("DualSense driver-reported RGB intensities")}</p>
      <p>RGB: {caps.dualsenseLeds.lightbar.red}, {caps.dualsenseLeds.lightbar.green}, {caps.dualsenseLeds.lightbar.blue} · {$t("Global brightness")}: {caps.dualsenseLeds.lightbar.brightness}/255</p>
    {/if}
    {#if caps.dualsenseLeds?.playerMask!==undefined}
      <p>{$t("DualSense white LED pattern (not player assignment)")}</p>
      <p>{#each [1,2,3,4,5] as led}<span>LED {led}: {(caps.dualsenseLeds.playerMask & (1<<(led-1)))!==0?$t("On"):$t("Off")} · </span>{/each}</p>
    {/if}
    <h2>{$t("Motion and touchpad")}</h2>
    <p>{$t("Accelerometer")}: {$t(caps.auxiliary?.accelerometer?"Advertised":"unknown")}</p>
    <p>{$t("Gyroscope")}: {$t(caps.auxiliary?.gyroscope?"Advertised":"unknown")}</p>
    <p>{$t("Touchpad")}: {$t(caps.auxiliary?.touchpad==="integrated"?"Integrated input interface":caps.auxiliary?.touchpad==="separate"?"Separate input interface":"unknown")}</p>
    <p>{$t("Metadata only; motion and touch events are not collected.")}</p>
    <h2>{$t("Force feedback")}</h2>
    <p>{$t(caps.rumble === "advertised" ? "Rumble advertised by selected input interface" : caps.rumble === "not-reported" ? "Rumble not reported by selected input interface" : "Rumble capability unavailable")}</p>
    <p>{$t("Effect slots")}: {caps.effectSlots === null ? $t("unknown") : caps.effectSlots}</p>
    <p>{$t("Read-only capability detection; physical vibration and write permission are not verified.")}</p>
  {:else}<p>{$t("Reading selected controller capabilities…")}</p>{/if}
</section>
<svelte:window on:keydown={back} />
<style>
  .capabilities { position: absolute; z-index: 99999; inset: 0; top: 0; left: 0; right: 0; bottom: 0;
    padding: 5vh 7vw; overflow: auto; color: #eee; background: #263238; text-align: left; }
  button { color: #eee; background: #37474f; margin: 4px; }
</style>
