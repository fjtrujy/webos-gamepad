<script lang="ts">
  import {t,localMessage} from "./localization";
  import { closeModal } from "svelte-modals";
  import type { Controller } from "./controller-identity";
  import { assignSlot, swapSlots, profileAddress, playerSlot, type Profiles } from "./profiles";
  import { errorMessage } from "./management";

  export let controllers: Controller[];
  export let profiles: Profiles;
  export let save: (value: Profiles,expected:Profiles) => Profiles;
  export let loadFailed = false;
  export let reset: () => Profiles;
  export let refresh: () => {profiles:Profiles;loadFailed:boolean};
  let confirmReset = false;
  let error = "";
  let selected = "";
  $: eligible = controllers.filter(controller => !!profileAddress(controller));
  $: if (selected && !eligible.some(controller => profileAddress(controller) === selected)) selected = "";
  $: selectedSlot=profiles.entries.find(p=>p.address===selected)?.slot;
  function assign(address: string, slot: number) {
    try {
      const next = assignSlot(profiles, address, slot);
      profiles = save(next,profiles);
      error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function swap(target:number){
    if(!selectedSlot)return;
    try {profiles=save(swapSlots(profiles,selectedSlot,target),profiles);error="";}
    catch(failure){error=errorMessage(failure);}
  }
  function reload(){
    const result=refresh();profiles=result.profiles;loadFailed=result.loadFailed;confirmReset=false;error="";
  }
  function exit() { closeModal(); }
  function clearInvalid() {
    if (!confirmReset) { confirmReset = true; return; }
    try { profiles=reset(); loadFailed = false; confirmReset = false; error = ""; }
    catch (failure) { error = errorMessage(failure); }
  }
  function back(event: KeyboardEvent) {
    if (event.key === "Escape" || event.keyCode === 461) { event.preventDefault(); exit(); }
  }
</script>

<section class="profiles focusableArea" aria-label={$t("Player profiles")}>
  <h1>{ $t("Player profiles") }</h1>
  <p>{ $t("Reserve logical players 1–4. These preferences stay in this app; they do not change LEDs, Bluetooth bonds, or native game port order.") }</p>
  <button class="focusable" on:click={exit}>{ $t("Back to devices") }</button>
  <button class="focusable" on:click={reload}>{$t("Reload saved profiles")}</button>
  {#if error}<p role="alert">{$localMessage(error)}</p>{/if}
  {#if loadFailed}
    <p>{ $t("Stored profiles could not be loaded. Existing data will not be overwritten unless you reset it.") }</p>
    <button class="focusable" on:click={clearInvalid}>{$t(confirmReset ? "Confirm reset of stored profiles" : "Reset stored profiles")}</button>
    {#if confirmReset}<button class="focusable" on:click={() => confirmReset = false}>{ $t("Cancel reset") }</button>{/if}
  {:else}
  <div class="slots">
    {#each [1, 2, 3, 4] as slot}
      {@const entry = profiles.entries.find(item => item.slot === slot)}
      {@const controller = entry && eligible.find(item => profileAddress(item) === entry.address)}
      <div class="slot" role="group" aria-label={$t("Player") + " " + slot}>
        <strong>{ $t("Player") } {slot}</strong>
        {#if entry}
          <span>{controller ? controller.name : $t("Reserved · offline or identity uncertain")}</span>
          <span>{entry.address}</span>
          <button class="focusable" on:click={() => assign(entry.address, 0)}>{ $t("Release player") } {slot}</button>
          {#if selectedSlot && selectedSlot!==slot}<button class="focusable" on:click={()=>swap(slot)}>{$t("Swap player")} {selectedSlot} {$t("with player")} {slot}</button>{/if}
        {:else}
          <span>{ $t("Available") }</span>
          {#if selected}<button class="focusable" on:click={() => assign(selected, slot)}>{ $t("Assign player") } {slot}</button>{/if}
        {/if}
      </div>
    {/each}
  </div>
  <h2>{ $t("Select a controller") }</h2>
  {#if eligible.length === 0}<p>{ $t("No address-identified controllers available.") }</p>{/if}
  {#each eligible as controller (controller.id)}
    <button class="focusable select-pad" aria-pressed={selected === profileAddress(controller)}
      on:click={() => selected = profileAddress(controller)}>
      {controller.name} · {profileAddress(controller)}
      {#if playerSlot(profiles, controller)} · { $t("Player") } {playerSlot(profiles, controller)}{/if}
    </button>
  {/each}
  {#if controllers.length > eligible.length}
    <p>{ $t("Controllers with uncertain or session-only identities cannot reserve a persistent slot.") }</p>
  {/if}
  {/if}
</section>
<svelte:window on:keydown={back} />
<style>
  .profiles { position: absolute; z-index: 99999; top: 0; left: 0; right: 0; bottom: 0;
    padding: 4vh 5vw; overflow: auto; color: #eee; background: #263238; text-align: left; }
  h1 { font-size: 2em; }
  button { color: #eee; background: #37474f; margin: 4px; }
  .slots { display: flex; flex-wrap: wrap; margin-top: 12px; }
  .slot { background: #37474f; padding: 12px; margin: 4px; flex: 1 1 20%; display: flex; flex-direction: column; }
  .slot span { margin-top: 8px; overflow-wrap: break-word; }
  .select-pad[aria-pressed="true"] { border-color: #77c8ff; }
</style>
