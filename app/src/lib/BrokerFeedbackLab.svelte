<script lang="ts">
  import {onMount,onDestroy} from "svelte";
  import {manager} from "./backend";
  import {t} from "./localization";
  import type {FeedbackLabPlayer,FeedbackLabRequest} from "./management";
  let token="",players:FeedbackLabPlayer[]=[],busy=false,alive=false,generation=0,error=false,slot=1;
  let timer:ReturnType<typeof setTimeout>;
  $: selected=players.find(p=>p.slot===slot);
  async function closeSession(){
    const old=token;token="";players=[];
    if(old)try{await manager.feedbackLab({action:"stop",session:old});}catch(_){/* lease expires */}
  }
  async function run(request:FeedbackLabRequest){
    if(!alive||busy||document.hidden)return;
    const g=generation;busy=true;clearTimeout(timer);
    try{
      const response=await manager.feedbackLab(request);
      if(request.action==="start")token=response.session;
      if(!alive||g!==generation||document.hidden){await closeSession();return;}
      if(request.action==="stop"){token="";players=[];}
      else if(response.players)players=response.players;
      error=false;
    }catch(_){if(alive&&g===generation)error=true;await closeSession();}
    finally{
      busy=false;
      if(alive&&token&&!document.hidden)timer=setTimeout(()=>void run({action:"read",session:token}),400);
    }
  }
  function cancel(){generation++;clearTimeout(timer);if(!busy)void closeSession();}
  function visibility(){if(document.hidden)cancel();}
  onMount(()=>{alive=true;document.addEventListener("visibilitychange",visibility);});
  onDestroy(()=>{alive=false;cancel();document.removeEventListener("visibilitychange",visibility);});
</script>
<section aria-label={$t("Native feedback test lab")}>
  <h2>{$t("Native feedback test lab")}</h2>
  <p>{$t("Synthetic fixtures only. No physical commands are sent.")}</p>
  {#if !token}<button class="focusable" disabled={busy} on:click={()=>run({action:"start"})}>{$t("Open feedback test session")}</button>
  {:else}
    <button class="focusable" disabled={busy} on:click={()=>run({action:"stop",session:token})}>{$t("Close feedback test session")}</button>
    {#each players as p}
      <p><button class="focusable" aria-pressed={slot===p.slot} on:click={()=>slot=p.slot}>{$t("Fixture")} {p.slot}</button>
        {$t(p.connected?"Connected":"Disconnected")} · LED: {p.ledMask} · {$t(p.rumbleActive?"Motor active":"Motor idle")}</p>
    {/each}
    {#if selected?.connected}
      {#if selected.ledSupported}{#each [0,1,2,3,4] as n}<button class="focusable" disabled={busy} on:click={()=>run({action:"player",session:token,slot,player:n,confirmed:true})}>LED {n}</button>{/each}{/if}
      {#if selected.rumbleSupported}<button class="focusable" disabled={busy||selected.rumbleActive} on:click={()=>run({action:"pulse",session:token,slot,strong:50,weak:25,duration:1000,confirmed:true})}>{$t("Test 1 s motor pulse")}</button>{/if}
      <button class="focusable" disabled={busy} on:click={()=>run({action:"disconnect",session:token,slot})}>{$t("Remove fixture")}</button>
    {/if}
  {/if}
  {#if error}<p role="alert">{$t("Feedback test session unavailable or closed.")}</p>{/if}
</section>
