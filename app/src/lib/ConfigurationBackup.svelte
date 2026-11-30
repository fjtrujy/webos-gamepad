<script lang="ts">
  import {t,localMessage} from "./localization";
  import {onMount,onDestroy} from "svelte";
  import {closeModal} from "svelte-modals";
  import {errorMessage} from "./management";
  import {exportConfiguration,parseConfiguration,restoreConfiguration,readRawConfig,backupCounts,MAX_BACKUP_LENGTH} from "./configuration-backup";
  export let restored:()=>void;
  let exported="",text="",previous="",error="",message="";
  let pending:ReturnType<typeof parseConfiguration>|undefined;
  let baseline:ReturnType<typeof readRawConfig>|undefined;
  let confirmed=false;
  function invalidate(){pending=undefined;baseline=undefined;confirmed=false;previous="";}
  function createBackup(){
    try{exported=exportConfiguration(window.localStorage);error="";}
    catch(failure){error=errorMessage(failure);}
  }
  function validate(){
    invalidate();error="";message="";
    try{
      const next=parseConfiguration(text);
      const before=readRawConfig(window.localStorage);
      previous=exportConfiguration(window.localStorage);
      baseline=before;pending=next;
    }catch(failure){error=errorMessage(failure);}
  }
  function restore(){
    if(!pending||!baseline||!confirmed||document.hidden)return;
    try{
      restoreConfiguration(window.localStorage,text,baseline);
      message="Configuration restored. Saved controller profiles refreshed.";
      pending=undefined;baseline=undefined;confirmed=false;
      restored();
    }catch(failure){
      error=errorMessage(failure);pending=undefined;baseline=undefined;confirmed=false;
      // Retain previous backup after any failed write or rollback.
      restored();
    }
  }
  function visibility(){if(document.hidden){pending=undefined;baseline=undefined;confirmed=false;}}
  onMount(()=>document.addEventListener("visibilitychange",visibility));
  onDestroy(()=>document.removeEventListener("visibilitychange",visibility));
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
</script>
<section class="backup focusableArea" aria-label={$t("Configuration backup")}>
  <h1>{$t("Configuration backup")}</h1>
  <p>{$t("Back up saved player reservations, button mappings, axis assignments and calibration. This contains reported controller addresses. No Bluetooth bonds, USB host backups or system settings are included.")}</p>
  <button class="focusable" on:click={()=>closeModal()}>{$t("Back to devices")}</button>
  <button class="focusable" on:click={createBackup}>{$t("Export configuration")}</button>
  {#if exported}<textarea class="focusable" aria-label={$t("Exported configuration")} readonly rows="8" value={exported}/>{/if}
  <h2>{$t("Restore configuration")}</h2>
  <p>{$t("Paste a complete version 1 backup. Restoration replaces all four saved settings categories, not the physical controller configuration.")}</p>
  <textarea class="focusable" aria-label={$t("Configuration to restore")} rows="8" maxlength={MAX_BACKUP_LENGTH} bind:value={text} on:input={()=>{invalidate();error="";message="";}}/>
  <button class="focusable" on:click={validate}>{$t("Validate configuration")}</button>
  {#if pending}
    {@const counts=backupCounts(pending)}
    <p>{$t("Replacement")}: {counts[0]} {$t("player reservations")}, {counts[1]} {$t("calibrations")}, {counts[2]} {$t("button profiles")}, {counts[3]} {$t("axis profiles")}.</p>
    <p>{$t("Copy your previous configuration before replacing it. Browser storage cannot guarantee atomic multi-key writes across a crash.")}</p>
    <button class="focusable" aria-pressed={confirmed} on:click={()=>confirmed=!confirmed}>{$t(confirmed?"Replacement acknowledged":"Acknowledge full replacement")}</button>
    <button class="focusable" on:click={restore} disabled={!confirmed}>{$t("Restore saved configuration")}</button>
    <button class="focusable" on:click={invalidate}>{$t("Cancel restoration")}</button>
  {/if}
  {#if previous}<p>{$t("Previous configuration recovery copy:")}</p><textarea class="focusable" aria-label={$t("Previous configuration")} readonly rows="8" value={previous}/>{/if}
  {#if error}<p role="alert">{error}</p>{/if}
  {#if message}<p role="status">{$localMessage(message)}</p>{/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .backup{position:absolute;z-index:99999;top:0;left:0;right:0;bottom:0;padding:4vh 5vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  button{background:#37474f;color:#eee;margin:4px;}
  textarea{display:block;width:90%;font-family:monospace;margin:8px 0;}
</style>
