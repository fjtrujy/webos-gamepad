<script lang="ts">
  // Status and unlink/relink for the rooted Bluetooth DS3 helper.
  import {onMount,onDestroy} from "svelte";
  import {closeModal} from "svelte-modals";
  import {manager} from "./backend";
  import {errorMessage} from "./management";
  import {t} from "./localization";
  import type {HelperStatus} from "../../../services/web-input/src/ds3-helper";
  let status:HelperStatus|undefined;
  let failure="",notice="",busy=false,alive=false;
  let timer:ReturnType<typeof setTimeout>;
  async function refresh(){
    clearTimeout(timer);
    if(!alive||document.hidden)return;
    try{status=await manager.ds3HelperStatus();failure="";}
    catch(e){if(alive){status=undefined;failure=errorMessage(e);}}
    if(alive&&!document.hidden)timer=setTimeout(refresh,2000);
  }
  async function link(action:"unlink"|"relink",address:string){
    busy=true;notice="";
    try{
      await manager.ds3HelperLink({action,address});
      notice=action==="unlink"?$t("Unlinked. Hold the PS button for about 10 seconds to turn the controller off."):
        $t("Linked again. Press the PS button on the controller to connect it.");
      // The helper handles requests on its next 2 s pass.
      setTimeout(refresh,2500);
    }catch(e){notice=errorMessage(e);}
    finally{busy=false;}
  }
  function visibility(){if(!document.hidden)void refresh();else clearTimeout(timer);}
  onMount(()=>{alive=true;document.addEventListener("visibilitychange",visibility);void refresh();});
  onDestroy(()=>{alive=false;clearTimeout(timer);document.removeEventListener("visibilitychange",visibility);});
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
  const stateText={ready:"Ready",activating:"Activating",failed:"Activation failed",unlinked:"Unlinked",native:"Handled by the Sony driver"} as const;
  $: usbFor=(address:string)=>status?.usb.find(u=>u.controller===address)?.result;
</script>
<section class="helper focusableArea" aria-label={$t("PS3 controllers")}>
  <h1>{$t("PS3 controllers")}</h1>
  <button class="focusable" on:click={()=>closeModal()}>{$t("Back to devices")}</button>
  {#if failure}<p role="alert">{failure}</p>
  {:else if !status}<p role="status">{$t("Reading")}…</p>
  {:else if !status.installed}<p>{$t("The Bluetooth PS3 helper is not installed on this TV. It needs a rooted TV with the Homebrew Channel.")}</p>
  {:else}
    <p role="status">{$t(status.running?"Helper running":"Helper not running")}{status.tvAddress?" · "+$t("TV Bluetooth address")+" "+status.tvAddress:""}</p>
    <p>{$t("To pair a new controller, plug it into a TV USB port once, then unplug it and press PS.")}</p>
    {#if notice}<p role="status" class="notice">{notice}</p>{/if}
    <h2>{$t("Connected")}</h2>
    {#if !status.controllers.filter(c=>c.state!=="unlinked").length}<p>{$t("No Bluetooth PS3 controllers connected.")}</p>{/if}
    <ul>
      {#each status.controllers.filter(c=>c.state!=="unlinked") as c (c.instance)}
        <li aria-label={c.address}>
          <strong>{c.player?$t("Player")+" "+c.player:$t(stateText[c.state])}</strong> · {c.address}
          {c.state==="ready"?" · "+$t(c.led?"LED set":"LED not set (turn the controller off and on)"):""}
          {usbFor(c.address)?" · USB: "+$t(usbFor(c.address)==="paired"?"paired to this TV":usbFor(c.address)==="already-paired"?"already paired":"pairing failed"):""}
          <button class="focusable" disabled={busy||!status.running} on:click={()=>link("unlink",c.address)}>{$t("Unlink")}</button>
        </li>
      {/each}
    </ul>
    <h2>{$t("Unlinked")}</h2>
    {#if !status.unlinked.length}<p>{$t("No unlinked controllers.")}</p>{/if}
    <ul>
      {#each status.unlinked as address (address)}
        <li aria-label={address}>{address}
          <button class="focusable" disabled={busy||!status.running} on:click={()=>link("relink",address)}>{$t("Link again")}</button>
        </li>
      {/each}
    </ul>
  {/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .helper{position:absolute;z-index:99999;top:0;right:0;bottom:0;left:0;padding:3vh 4vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  li{margin:8px 0;}
  .notice{color:#ffd54f;}
  button{background:#37474f;color:#eee;}
</style>
