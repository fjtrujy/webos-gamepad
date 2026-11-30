<script lang="ts">
  import {onMount,onDestroy} from "svelte";
  import {closeModal} from "svelte-modals";
  import {manager,isMock} from "./backend";
  import {t,localMessage,type Message} from "./localization";
  import {errorMessage,type NativeInput,type XInputInspection} from "./management";
  import {validObservation,type InputObservation} from "./input-state";
  import {XInputInitialization,xinputActivity,xinputSignature,type XInputInitResult} from "./xinput-initialization";
  export let input:NativeInput;
  const workflow=new XInputInitialization();
  let info:XInputInspection|undefined,baseline:InputObservation|undefined;
  let confirmed=false,busy=false,alive=false,attempted=false,observing=false,windows=0;
  let token=0,result:XInputInitResult|undefined,error="";
  const messages:Record<XInputInitResult,Message>={
    cancelled:"Recovery cancelled.","baseline-required":"Confirm the baseline control test first.",
    "already-active":"Input already observed; no initialization needed.",changed:"Controller or capabilities changed.",
    "already-attempted":"Initialization already attempted for this USB connection.",
    "command-uncertain":"Initialization result uncertain; no automatic retry.",
    "input-unverified":"Request completed, but no control changes observed.",
    "input-observed":"Control changes observed after initialization."
  };
  const active=(current:number)=>alive&&token===current&&!document.hidden;
  const delay=()=>isMock?Promise.resolve():new Promise<void>(resolve=>setTimeout(resolve,250));
  function cancel(){token++;confirmed=false;baseline=undefined;info=undefined;result="cancelled";}
  async function inspect(){
    if(busy||attempted||!alive||document.hidden)return;
    busy=true;confirmed=false;info=undefined;baseline=undefined;result=undefined;error="";const current=++token;
    try{const inspected=await manager.inspectXInput(input);if(active(current))info=inspected;}
    catch(failure){if(active(current))error=errorMessage(failure);}
    finally{if(alive)busy=false;}
  }
  async function observe(){
    if(!info||info.attempted||busy||attempted||!alive||document.hidden)return;
    const expected=info.instance,current=++token;
    busy=true;observing=true;confirmed=false;result=undefined;baseline=undefined;error="";windows=0;
    try{
      let first:InputObservation|undefined,last:InputObservation|undefined;
      for(let i=0;i<16;i++){
        if(!active(current))return;
        const o=await manager.observeInput(input);
        if(!active(current))return;
        if(!validObservation(o)||o.lost||!o.state.buttons.length||(first&&xinputSignature(first)!==xinputSignature(o)))throw Error("Controller or capabilities changed.");
        windows++;
        if(o.changedFrames||o.buttonTransitions||(first&&xinputActivity(first,o))){result="already-active";return;}
        if(!first)first=o;
        last=o;
        await delay();
      }
      if(!active(current))return;
      const after=await manager.inspectXInput(input);
      if(!active(current))return;
      if(after.instance!==expected||after.attempted)throw Error("Controller or capabilities changed.");
      baseline=last;
    }catch(failure){if(active(current))error=errorMessage(failure);}
    finally{if(alive){busy=false;observing=false;}}
  }
  async function initialize(){
    if(!baseline||!info||!confirmed||busy||attempted||!alive||document.hidden)return;
    busy=true;attempted=true;confirmed=false;const current=++token;
    try{const r=await workflow.run(input,{list:()=>manager.listNativeInputs(),inspect:i=>manager.inspectXInput(i),
      observe:i=>manager.observeInput(i),initializeOnce:(i,instance)=>manager.initializeXInput(i,instance),delay},
      ()=>active(current),true,true,baseline,info.instance);
      if(active(current))result=r;
    }finally{if(alive)busy=false;}
  }
  function visibility(){if(document.hidden)cancel();}
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
  onMount(()=>{alive=true;document.addEventListener("visibilitychange",visibility);void inspect();});
  onDestroy(()=>{alive=false;token++;document.removeEventListener("visibilitychange",visibility);});
</script>
<section class="recovery focusableArea" aria-label={$t("USB input recovery")}>
  <h1>{$t("USB input recovery")}</h1>
  <p>{input.name}</p>
  <p>{$t("Only the verified USB clone is eligible. The request may change live input mode, but does not change drivers, firmware or pairing. One attempt per USB connection.")}</p>
  <button class="focusable" on:click={()=>closeModal()}>{$t("Back to devices")}</button>
  {#if busy}
    <p role="status">{observing?$t("Press and release buttons and move the sticks now."):attempted?$t("Move controls now; checking for input changes."):$t("Checking USB compatibility…")} {#if observing}({windows}/16){/if}</p>
    <button class="focusable" on:click={cancel}>{$t("Cancel")}</button>
  {:else if !attempted}
    {#if !info}<button class="focusable" on:click={inspect}>{$t("Check USB compatibility")}</button>
    {:else if info.attempted}<p role="status">{$t("Initialization already attempted for this USB connection.")}</p>
    {:else}
      <p>{$t("USB fingerprint matches. No initialization request sent.")}</p>
      <p>{$t("Observe control windows first. Gaps are not monitored; no changes alone do not prove inactivity.")}</p>
      <button class="focusable" on:click={observe}>{$t("Observe baseline")}</button>
      {#if baseline}
        <p>{$t("Baseline changed frames:")} {baseline.changedFrames}</p>
        {#if confirmed}
          <p>{$t("Confirm one live initialization attempt. Cancelling cannot undo a request already sent.")}</p>
          <button class="focusable" on:click={initialize}>{$t("Confirm USB initialization")}</button>
          <button class="focusable" on:click={()=>confirmed=false}>{$t("Cancel confirmation")}</button>
        {:else}<button class="focusable" on:click={()=>confirmed=true}>{$t("I moved the controls during the test")}</button>{/if}
      {/if}
    {/if}
  {/if}
  {#if error}<p role="alert">{$localMessage(error)}</p>{/if}
  {#if result}<p role="status">{$t(messages[result])}</p>{/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .recovery{position:absolute;z-index:99999;top:0;left:0;right:0;bottom:0;padding:5vh 7vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  button{background:#37474f;color:#eee;margin:4px;}
</style>
