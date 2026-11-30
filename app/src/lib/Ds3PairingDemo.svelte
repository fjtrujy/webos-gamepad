<script lang="ts">
  import {onMount,onDestroy} from "svelte";
  import {closeModal} from "svelte-modals";
  import {Ds3PairingSimulation,type PairingFault,type PairingOutcome} from "./ds3-pairing-simulation";
  const simulator=new Ds3PairingSimulation();
  let state=simulator.snapshot(),fault:PairingFault="none",result:PairingOutcome|undefined;
  let error="";
  const messages:Record<PairingOutcome,string>={
    verified:"Simulated host verified by readback.",unchanged:"Already on requested host; no write.",
    cancelled:"Simulation cancelled.",changed:"Controller or host changed; no further write.",
    "backup-failed":"Backup unavailable or already exists; no write.",
    "write-uncertain":"Simulated write outcome uncertain; reconnect and inspect. No automatic retry.",
    "verify-failed":"Readback did not match; no automatic retry.",invalid:"No valid prepared transaction."
  };
  const faults:{id:PairingFault;label:string}[]=[
    {id:"none",label:"Normal operation"},{id:"backup-failed",label:"Backup failure"},
    {id:"changed-after-backup",label:"Host changes after backup"},
    {id:"unplug-after-write",label:"Unplug after write"},{id:"verify-failed",label:"Readback mismatch"}
  ];
  function refresh(){state=simulator.snapshot();}
  function prepare(index?:number){
    if(document.hidden)return;
    result=undefined;error="";
    if(!(index===undefined?simulator.preparePair():simulator.prepareRestore(index)))error="Selected backup or controller is not eligible.";
    refresh();
  }
  function confirm(){if(!document.hidden){result=simulator.commit(true,fault);refresh();}}
  function cancel(){simulator.cancel();result="cancelled";refresh();}
  function visibility(){if(document.hidden)cancel();}
  onMount(()=>{document.addEventListener("visibilitychange",visibility);});
  onDestroy(()=>{simulator.cancel();document.removeEventListener("visibilitychange",visibility);});
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
</script>
<section class="demo focusableArea" aria-label="DS3 host transaction simulation">
  <h1>DS3 host transaction simulation</h1>
  <p>Separate mock model of the native transaction. All addresses, backups and writes are synthetic; backups exist only in this session.</p>
  <button class="focusable" on:click={()=>closeModal()}>Back to devices</button>
  <p>Controller: {state.controller} · {state.connected?"USB connected":"USB disconnected"}</p>
  <p>Stored host: {state.host}</p>
  <p>Target host: {state.target}</p>
  <p>Simulated writes: {state.writes} · Backups: {state.backups.length}</p>
  {#if state.plan}
    <h2>Confirm host change</h2>
    <p>{state.plan.previous} → {state.plan.target}</p>
    <p>A backup must succeed before a single write. Readback is required to verify the result.</p>
    <button class="focusable" on:click={confirm}>Confirm simulated host change</button>
    <button class="focusable" on:click={cancel}>Cancel transaction</button>
  {:else}
    {#each faults as choice}<button class="focusable" aria-pressed={fault===choice.id} on:click={()=>fault=choice.id}>{choice.label}</button>{/each}
    <button class="focusable" on:click={()=>prepare()} disabled={!state.connected}>Prepare simulated pairing</button>
    <button class="focusable" on:click={()=>{simulator.setConnected(!state.connected);refresh();}}>{state.connected?"Simulate USB unplug":"Simulate USB reconnect"}</button>
    <button class="focusable" on:click={()=>{simulator.changeHost();refresh();}}>Simulate unrelated host change</button>
    <h2>Session backups</h2>
    {#each state.backups as backup,i}
      <p>{backup.previous} → {backup.target}</p>
      <button class="focusable" on:click={()=>prepare(i)} disabled={!state.connected}>Prepare restore backup {i+1}</button>
    {/each}
  {/if}
  {#if error}<p role="alert">{error}</p>{/if}
  {#if result}<p role="status">{messages[result]}</p>{/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .demo{position:absolute;z-index:99999;top:0;left:0;right:0;bottom:0;padding:4vh 5vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  button{background:#37474f;color:#eee;margin:4px;}
  button[aria-pressed=true]{border-color:#77c8ff;}
</style>
