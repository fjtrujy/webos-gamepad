<script lang="ts">
  import {onMount,onDestroy} from "svelte";
  import {closeModal} from "svelte-modals";
  import {manager,inspectSimulatedXInput,initializeSimulatedXInput} from "./backend";
  import type {NativeInput} from "./management";
  import type {InputObservation} from "./input-state";
  import {XInputInitialization,type XInputInitResult} from "./xinput-initialization";
  export let input:NativeInput;
  const workflow=new XInputInitialization();
  let baseline:InputObservation|undefined,confirmed=false,busy=false,alive=false;
  let token=0,result:XInputInitResult|undefined,error="",attempted=false;
  const messages:Record<XInputInitResult,string>={
    cancelled:"Simulation cancelled.","baseline-required":"Confirm the baseline control test first.",
    "already-active":"Input already observed; no initialization needed.",changed:"Controller or capabilities changed.",
    "already-attempted":"Initialization already attempted.","command-uncertain":"Simulated request uncertain; no automatic retry.",
    "input-unverified":"No simulated input observed after the request.","input-observed":"Simulated input observed after initialization."
  };
  const active=(current:number)=>alive&&token===current&&!document.hidden;
  function cancel(){token++;confirmed=false;baseline=undefined;result="cancelled";}
  async function observe(){
    if(busy||attempted||!alive||document.hidden)return;
    busy=true;confirmed=false;result=undefined;baseline=undefined;error="";const current=++token;
    try{const o=await manager.observeInput(input);if(active(current))baseline=o;}
    catch(_){if(active(current))error="Simulated observation failed.";}
    finally{if(alive)busy=false;}
  }
  async function initialize(){
    if(!baseline||!confirmed||busy||attempted||!alive||document.hidden)return;
    busy=true;attempted=true;confirmed=false;const current=++token;
    try{const r=await workflow.run(input,{list:()=>manager.listNativeInputs(),inspect:inspectSimulatedXInput,
      observe:i=>manager.observeInput(i),initializeOnce:initializeSimulatedXInput,delay:()=>Promise.resolve()},()=>active(current),true,true,baseline);
      if(active(current))result=r;
    }finally{if(alive)busy=false;}
  }
  function visibility(){if(document.hidden)cancel();}
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
  onMount(()=>{alive=true;document.addEventListener("visibilitychange",visibility);});
  onDestroy(()=>{alive=false;token++;document.removeEventListener("visibilitychange",visibility);});
</script>
<section class="demo focusableArea" aria-label="XInput initialization simulation">
  <h1>XInput initialization simulation</h1>
  <p>No hardware is accessed. Observe the simulated controls first, then explicitly confirm one initialization attempt. A successful request alone is not evidence of input.</p>
  <button class="focusable" on:click={()=>closeModal()}>Back to devices</button>
  {#if busy}<p>Checking simulated input…</p><button class="focusable" on:click={cancel}>Cancel simulation</button>
  {:else if !attempted}
    <button class="focusable" on:click={observe}>Observe baseline</button>
    {#if baseline}
      <p>Baseline changed frames: {baseline.changedFrames}</p>
      {#if baseline.changedFrames||baseline.buttonTransitions}<p>Input already observed; no initialization needed.</p>
      {:else if !baseline.lost}
        {#if confirmed}<button class="focusable" on:click={initialize}>Confirm simulated initialization</button>
          <button class="focusable" on:click={()=>confirmed=false}>Cancel confirmation</button>
        {:else}<button class="focusable" on:click={()=>confirmed=true}>Confirm simulated baseline actuation</button>{/if}
      {/if}
    {/if}
  {/if}
  {#if error}<p role="alert">{error}</p>{/if}
  {#if result}<p role="status">{messages[result]}</p>{/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .demo{position:absolute;z-index:99999;top:0;left:0;right:0;bottom:0;padding:5vh 7vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  button{background:#37474f;color:#eee;margin:4px;}
</style>
