<script lang="ts">
  import {onMount,onDestroy} from "svelte";
  import {manager} from "./backend";
  import {t} from "./localization";
  import type {PilotRequest,PilotResponse} from "./pilot-simulation";
  let state:PilotResponse|undefined, token="", busy=false, alive=false, generation=0, error=false;
  let timer:ReturnType<typeof setTimeout>;
  let feature:"rumble"|"led"="rumble",player=2;
  async function cleanup(){
    const old=token;token="";
    if(old)try{await manager.pilotSimulation({action:"cancel",token:old});}catch(_){/* nonrenewable lease */}
  }
  async function run(req:PilotRequest){
    if(!alive||busy||document.hidden)return;
    const g=generation;busy=true;clearTimeout(timer);
    try{
      const response=await manager.pilotSimulation(req);
      if(response.challenge||response.session)token=response.challenge||response.session||"";
      if(!alive||g!==generation||document.hidden){await cleanup();return;}
      state=response;error=false;
      if(response.phase==="closed")token="";
    }catch(_){if(alive&&g===generation){error=true;state=undefined;}await cleanup();}
    finally{
      busy=false;
      if(alive&&token&&!document.hidden&&state?.phase==="observing")timer=setTimeout(()=>void run({action:"status",token}),250);
    }
  }
  function cancel(){generation++;clearTimeout(timer);state=undefined;if(!busy)void cleanup();}
  function visibility(){if(document.hidden)cancel();}
  onMount(()=>{alive=true;document.addEventListener("visibilitychange",visibility);});
  onDestroy(()=>{alive=false;cancel();document.removeEventListener("visibilitychange",visibility);});
</script>
<section aria-label={$t("One-shot feedback rehearsal")}>
  <h2>{$t("One-shot feedback rehearsal")}</h2>
  <p>{$t("Simulated controller only. No physical commands are sent.")}</p>
  {#if !token}
    <button class="focusable" disabled={busy||state?.quarantined} on:click={()=>{feature="rumble";void run({action:"prepare",feature,player:0});}}>{$t("Inspect simulated motor")}</button>
    <button class="focusable" disabled={busy||state?.quarantined} on:click={()=>{feature="led";void run({action:"prepare",feature,player});}}>{$t("Inspect simulated player LED")}</button>
  {:else}
    <p>{feature==="rumble"?$t("One 500 ms pulse at 25%"):$t("Temporary player 2 LED")}</p>
    {#if state?.phase==="prepared"}
      <button class="focusable" disabled={busy} on:click={()=>run({action:"arm",token,confirmed:true})}>{$t("Authorize simulated session")}</button>
    {:else if state?.phase==="armed"}
      <button class="focusable" disabled={busy} on:click={()=>run({action:"fire",token,confirmed:true})}>{$t("Confirm one simulated action")}</button>
    {/if}
    <button class="focusable" disabled={busy} on:click={()=>run({action:"cancel",token})}>{$t("Cancel simulated pilot")}</button>
  {/if}
  {#if state}
    <p role="status">{$t("Pilot phase")}: {$t(state.phase)} · {$t(state.motorActive?"Motor active":"Motor idle")} · LED: {state.ledMask}</p>
    {#if state.phase==="closed"}<p>{$t("Cleanup result")}: {state.cleanup} · {$t("Action result")}: {state.result}</p>{/if}
    {#if state.quarantined}<p role="alert">{$t("Pilot blocked after uncertain result.")}</p>{/if}
  {/if}
  {#if error}<p role="alert">{$t("Feedback test session unavailable or closed.")}</p>{/if}
</section>
