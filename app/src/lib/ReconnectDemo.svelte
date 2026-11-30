<script lang="ts">
  import { onMount,onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { reconnectController,defaultReconnectPolicy,type ReconnectResult } from "./reconnect-policy";
  import { MockLuna } from "./mock-luna";
  import { BluetoothGamepadManager } from "./management";
  import { firstValueFrom,Subject,timeout } from "rxjs";
  let enabled=false, attempts=defaultReconnectPolicy.attempts, delayMs=defaultReconnectPolicy.delayMs;
  let failureMode="first", busy=false, result:ReconnectResult|undefined, count=0;
  let alive=false, generation=0;
  const cancelConnection=new Subject<void>();
  const messages:Record<ReconnectResult,string>={
    disabled:"Automatic reconnection disabled.",cancelled:"Reconnect simulation cancelled.",
    ineligible:"Controller or adapter is no longer eligible.", "status-unavailable":"Connection status unavailable.",
    connected:"Connection confirmed by fresh status.", exhausted:"Retry limit reached; no further attempts."
  };
  function cancel(){
    generation++; cancelConnection.next(); enabled=false; result="cancelled";
  }
  async function run(){
    if(!alive||busy||document.hidden)return;
    busy=true;result=undefined;count=0;
    const token=++generation;
    const demo=new BluetoothGamepadManager(new MockLuna("default",30));
    const address="02:00:00:00:00:02";
    const mode=failureMode;
    try{
      const next=await reconnectController(address,{enabled,attempts,delayMs},{
        adapters:()=>mode==="adapter-off"?Promise.resolve([]):demo.listAdapters(),
        devices:()=>firstValueFrom(demo.watchDevices().pipe(timeout({first:1000}))),
        status:a=>firstValueFrom(demo.watchConnection(a).pipe(timeout({first:1000}))),
        connect:async a=>{
          if(mode==="always"||(mode==="first"&&count===1))throw new Error("Simulated connection failure");
          await demo.connect(a,cancelConnection);
        },
        delay:ms=>new Promise(resolve=>setTimeout(resolve,Math.min(ms,150)))
      },()=>alive&&token===generation&&!document.hidden,n=>count=n);
      if(alive&&token===generation)result=next;
    }finally{if(alive)busy=false;}
  }
  function visibility(){if(document.hidden)cancel();}
  onMount(()=>{alive=true;document.addEventListener("visibilitychange",visibility);});
  onDestroy(()=>{alive=false;generation++;cancelConnection.next();cancelConnection.complete();document.removeEventListener("visibilitychange",visibility);});
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
</script>
<section class="demo focusableArea" aria-label="Reconnect policy simulation">
  <h1>Reconnect policy simulation</h1>
  <p>Mock controller only. No TV access. Delays are accelerated for this demo; automatic reconnection is not enabled in the production manager.</p>
  <button class="focusable" on:click={()=>closeModal()}>Back to devices</button>
  {#if busy}
    <button class="focusable" on:click={cancel}>Cancel reconnect simulation</button>
  {:else}
    <button class="focusable" aria-pressed={enabled} on:click={()=>enabled=!enabled}>Automatic reconnect: {enabled?"on":"off"}</button>
    <p>Retry limit</p>
    {#each [1,2,3] as n}<button class="focusable" aria-pressed={attempts===n} on:click={()=>attempts=n}>{n} attempts</button>{/each}
    <p>Base retry delay</p>
    {#each [1000,2000,5000] as ms}<button class="focusable" aria-pressed={delayMs===ms} on:click={()=>delayMs=ms}>{ms/1000}s</button>{/each}
    <p>Simulated outcome</p>
    <button class="focusable" aria-pressed={failureMode==="first"} on:click={()=>failureMode="first"}>Fail first attempt</button>
    <button class="focusable" aria-pressed={failureMode==="always"} on:click={()=>failureMode="always"}>Fail all attempts</button>
    <button class="focusable" aria-pressed={failureMode==="adapter-off"} on:click={()=>failureMode="adapter-off"}>Adapter unavailable</button>
    <button class="focusable" on:click={run}>Run reconnect simulation</button>
  {/if}
  <p>Attempts: {count}</p>
  {#if result}<p role="status">{messages[result]}</p>{/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .demo{position:absolute;z-index:99999;top:0;left:0;right:0;bottom:0;padding:4vh 5vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  button{background:#37474f;color:#eee;margin:4px;}
  button[aria-pressed=true]{border-color:#77c8ff;}
</style>
