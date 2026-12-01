<script lang="ts">
  import {onMount,onDestroy} from "svelte";
  import {closeModal} from "svelte-modals";
  import {firstValueFrom,Subject,takeUntil,timeout,timer} from "rxjs";
  import {manager,isMock} from "./backend";
  import {t,localMessage} from "./localization";
  import {reconnectController,defaultReconnectPolicy,waitForDisconnect,type ReconnectResult,type ReconnectIdentity} from "./reconnect-policy";
  import {canonicalAddress} from "./controller-identity";
  export let address:string;
  export let identity:ReconnectIdentity;
  let alive=false,busy=false,generation=0,attempt=0,waiting=false,result:ReconnectResult|undefined;
  const cancelled=new Subject<void>();
  function cancel(){
    generation++;cancelled.next();waiting=false;result="cancelled";
  }
  async function run(){
    if(!alive||busy||document.hidden||!canonicalAddress(address))return;
    busy=true;waiting=true;attempt=0;result=undefined;
    const token=++generation;
    const active=()=>alive&&token===generation&&!document.hidden;
    try{
      // One foreground observation, for at most two minutes. If already
      // disconnected, explicit activation authorizes the retry sequence.
      await waitForDisconnect(manager.watchConnection(address),cancelled);
      if(!active())return;
      waiting=false;
      const next=await reconnectController(address,{...defaultReconnectPolicy,enabled:true},{
        adapters:()=>manager.listAdapters(),
        devices:()=>firstValueFrom(manager.watchDevices().pipe(timeout({first:3000}),takeUntil(cancelled))),
        status:a=>firstValueFrom(manager.watchConnection(a).pipe(timeout({first:3000}),takeUntil(cancelled))),
        connect:a=>manager.connect(a,cancelled),
        delay:async ms=>{await firstValueFrom(timer(ms).pipe(takeUntil(cancelled)));}
      },active,n=>attempt=n,identity);
      if(active())result=next;
    }catch(_){if(active())result="status-unavailable";}
    finally{if(alive){busy=false;waiting=false;}}
  }
  function visibility(){if(document.hidden)cancel();}
  onMount(()=>{alive=true;document.addEventListener("visibilitychange",visibility);});
  onDestroy(()=>{alive=false;generation++;cancelled.next();cancelled.complete();document.removeEventListener("visibilitychange",visibility);});
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
  const messages:Record<ReconnectResult,string>={
    disabled:"Automatic reconnection disabled.",cancelled:"Reconnect observation cancelled.",
    ineligible:"Controller or adapter is no longer eligible.", "status-unavailable":"Connection status unavailable.",
    connected:"Connection confirmed by fresh status.",exhausted:"Retry limit reached; no further attempts."
  };
</script>
<section class="reconnect focusableArea" aria-label={$t("Foreground reconnect")}>
  <h1>{$t("Foreground reconnect")}</h1>
  {#if isMock}<p>{$t("Simulated Bluetooth connection")}</p>{/if}
  <p>{$t("Explicitly monitor this paired, trusted controller for one disconnection. Up to three connection attempts; no pairing or background activity.")}</p>
  <p>{$t("Observation stops after two minutes without a disconnection. Closing this screen cancels further attempts.")}</p>
  <button class="focusable" on:click={()=>closeModal()}>{$t("Back to devices")}</button>
  {#if busy}
    <button class="focusable" on:click={cancel}>{$t("Cancel reconnect observation")}</button>
  {:else}
    <button class="focusable" on:click={run}>{$t("Enable one reconnect cycle")}</button>
  {/if}
  {#if waiting}<p role="status">{$t("Waiting for disconnection…")}</p>{/if}
  <p>{$t("Connection attempts")}: {attempt}/3</p>
  {#if result}<p role="status">{$localMessage(messages[result])}</p>{/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .reconnect{position:absolute;z-index:99999;top:0;left:0;right:0;bottom:0;padding:5vh 7vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  button{background:#37474f;color:#eee;margin:4px;}
</style>
