<script lang="ts">
  import {onMount,onDestroy} from "svelte";
  import {closeModal} from "svelte-modals";
  import {manager,isMock} from "./backend";
  import {t,localMessage} from "./localization";
  import {batteryBand,CAPABILITY_POLL_MS} from "./capability-monitor";
  import {readBatteryOverview,expireBatteryOverview,type BatteryOverview} from "./battery-overview";
  import type {Profiles} from "./profiles";
  export let profiles:Profiles;
  let overview:BatteryOverview|undefined;
  let alive=false,running=false,monitoring=true,failed=false;
  let generation=0;
  let timer:ReturnType<typeof setTimeout>,ageTimer:ReturnType<typeof setInterval>;
  async function refresh(){
    clearTimeout(timer);
    if(!alive||document.hidden||running)return;
    const token=generation;
    const active=()=>alive&&!document.hidden&&token===generation;
    running=true;failed=false;overview=undefined;
    try{
      const result=await readBatteryOverview(manager,profiles,active,()=>performance.now());
      if(active())overview=result;
    }catch(_){if(active())failed=true;}
    finally{
      running=false;
      if(alive&&!document.hidden&&monitoring)timer=setTimeout(refresh,token===generation?CAPABILITY_POLL_MS:0);
    }
  }
  function toggle(){
    monitoring=!monitoring;generation++;clearTimeout(timer);overview=undefined;failed=false;
    if(monitoring)void refresh();
  }
  function visibility(){
    generation++;clearTimeout(timer);overview=undefined;failed=false;
    if(!document.hidden&&monitoring)void refresh();
  }
  onMount(()=>{
    alive=true;document.addEventListener("visibilitychange",visibility);
    ageTimer=setInterval(()=>{if(overview)overview=expireBatteryOverview(overview,performance.now());},1000);
    void refresh();
  });
  onDestroy(()=>{alive=false;generation++;clearTimeout(timer);clearInterval(ageTimer);document.removeEventListener("visibilitychange",visibility);});
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
</script>
<section class="batteries focusableArea" aria-label={$t("Controller battery overview")}>
  <h1>{$t("Controller battery overview")}</h1>
  {#if isMock}<p>{$t("Simulated battery readings")}</p>{/if}
  <p>{$t("Read-only, sequential readings for up to four unambiguous native controllers. Monitoring stops when this screen is hidden or closed.")}</p>
  <button class="focusable" on:click={()=>closeModal()}>{$t("Back to devices")}</button>
  <button class="focusable" disabled={running} on:click={refresh}>{$t(running?"Reading":"Refresh")}</button>
  <button class="focusable" aria-pressed={monitoring} on:click={toggle}>{$t(monitoring?"Pause automatic battery refresh":"Resume automatic battery refresh")}</button>
  {#if failed}<p role="alert">{$t("Battery overview unavailable.")}</p>
  {:else if overview}
    {#if !overview.rows.length}<p>{$t("No unambiguous native controllers available.")}</p>{/if}
    {#if overview.omitted}<p>{$t("Native interfaces omitted due to ambiguity or the four-controller limit")}: {overview.omitted}</p>{/if}
    <div class="rows">
      {#each overview.rows as row (row.input.event)}
        <section class="battery" aria-label={row.name+" · "+row.input.event}>
          <h2>{row.name}</h2>
          <p>{row.input.bus===3?"USB":"Bluetooth"} · {row.input.event}{#if row.player} · {$t("Logical player")} {row.player}{/if}</p>
          {#if row.reading.state==="fresh"}
            {@const caps=row.reading.caps}
            <p class="capacity">{caps.batteryPresent?(caps.capacity===null?$t("Capacity unavailable"):caps.capacity+"%"):$t("No owned battery metadata found")}</p>
            {#if caps.batteryPresent}<p>{$t("Charge status")}: {$localMessage(caps.charge)}</p>{/if}
            {#if batteryBand(caps)==="critical"||batteryBand(caps)==="low"}<p role="status" class="warning">{$t(batteryBand(caps)==="critical"?"Critical battery":"Low battery")}</p>{/if}
          {:else if row.reading.state==="changed"}<p>{$t("Controller changed, disconnected or ambiguous")}</p>
          {:else if row.reading.state==="stale"}<p>{$t("Capability reading expired or paused. Refresh to get current values.")}</p>
          {:else}<p>{$t("Capability reading unavailable.")}</p>{/if}
        </section>
      {/each}
    </div>
  {:else if running}<p role="status">{$t("Reading controller batteries…")}</p>
  {:else}<p>{$t("Capability reading expired or paused. Refresh to get current values.")}</p>{/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .batteries{position:absolute;z-index:99999;top:0;right:0;bottom:0;left:0;padding:3vh 4vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  .rows{display:flex;flex-wrap:wrap;}
  .battery{box-sizing:border-box;flex:1 1 43%;min-width:0;background:#37474f;margin:6px;padding:12px;}
  .capacity{font-size:1.6em;font-weight:bold;}
  .warning{font-weight:bold;color:#ffcc80;}
  button{background:#37474f;color:#eee;margin:4px;}
</style>
