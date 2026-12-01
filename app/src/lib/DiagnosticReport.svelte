<script lang="ts">
  import {t,localMessage} from "./localization";
  import {onMount,onDestroy} from "svelte";
  import {closeModal} from "svelte-modals";
  import {manager,isMock} from "./backend";
  import {collectDiagnostics} from "./diagnostic-report";
  import type {BrokerStatus} from "./management";
  import BrokerFeedbackLab from "./BrokerFeedbackLab.svelte";
  import BrokerPilotSimulation from "./BrokerPilotSimulation.svelte";
  let broker:BrokerStatus|undefined,checkingBroker=false,brokerError=false;
  let alive=false,running=false,report="",message="",generation=0;
  async function collect(){
    if(!alive||running||checkingBroker||document.hidden)return;
    running=true;report="";message="";
    const token=++generation;
    try{
      const result=await collectDiagnostics(manager,window.localStorage,
        ()=>alive&&token===generation&&!document.hidden,isMock);
      if(result&&alive&&token===generation)report=JSON.stringify(result,null,2);
    }catch(_){if(alive&&token===generation)message="Report unavailable.";}
    finally{if(alive)running=false;}
  }
  async function checkBroker(){
    if(!alive||running||checkingBroker||document.hidden)return;
    checkingBroker=true;broker=undefined;brokerError=false;
    const token=generation;
    try{const status=await manager.brokerStatus();if(alive&&token===generation&&!document.hidden)broker=status;}
    catch(_){if(alive&&token===generation&&!document.hidden)brokerError=true;}
    finally{if(alive)checkingBroker=false;}
  }
  function cancel(){generation++;report="";message="Report cancelled.";}
  function visibility(){if(document.hidden){cancel();broker=undefined;brokerError=false;}}
  onMount(()=>{alive=true;document.addEventListener("visibilitychange",visibility);});
  onDestroy(()=>{alive=false;generation++;document.removeEventListener("visibilitychange",visibility);});
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
</script>
<section class="diagnostic focusableArea" aria-label={$t("Diagnostic report")}>
  <h1>{$t("Diagnostic report")}</h1>
  <p>{$t("Collects read-only adapter counts, native controller model IDs and capabilities for up to four input interfaces, and saved settings counts. No names, addresses, paths, raw input values or pairing secrets are included. Review the report before sharing.")}</p>
  <button class="focusable" on:click={()=>closeModal()}>{$t("Back to devices")}</button>
  <button class="focusable" on:click={collect} disabled={running||checkingBroker}>{$t("Generate diagnostic report")}</button>
  <button class="focusable" on:click={checkBroker} disabled={running||checkingBroker}>{$t("Check native broker")}</button>
  {#if checkingBroker}<p>{$t("Checking native broker…")}</p>{/if}
  {#if broker}<p role="status">{broker.mode==="absent"?$t("Native broker not running."):broker.mode==="passive"?$t("Native broker ready (read-only)."):broker.mode==="feedback-simulation"?$t("Native broker ready (synthetic feedback only)."):broker.mode==="ds3-recovery"?$t("Native broker ready (DS3 recovery only)."):$t("Native broker ready (explicit recovery).")}
    {#if broker.mode!=="absent"} {$t("Remaining pilot time at last check:")} {Math.ceil(broker.remainingMs/1000)} s{/if}</p>{/if}
  {#if brokerError}<p role="alert">{$t("Native broker unavailable or incompatible.")}</p>{/if}
  {#if broker?.mode==="feedback-simulation"}<BrokerFeedbackLab /><BrokerPilotSimulation />{/if}
  {#if running}
    <p>{$t("Collecting read-only information…")}</p>
    <button class="focusable" on:click={cancel}>{$t("Cancel report")}</button>
  {/if}
  {#if report}<textarea class="focusable" readonly aria-label={$t("Diagnostic report text")} rows="18" value={report}/>{/if}
  {#if message}<p role="status">{$localMessage(message)}</p>{/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .diagnostic{position:absolute;z-index:99999;top:0;left:0;right:0;bottom:0;padding:4vh 5vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  button{background:#37474f;color:#eee;margin:4px;}
  textarea{display:block;width:90%;font-family:monospace;}
</style>
