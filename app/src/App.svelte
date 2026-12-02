<script lang="ts">
  import { RemoteNavigation } from "./lib/remote-navigation";
  import DeviceCard from "./lib/DeviceCard.svelte";
  import { Modals, modals, openModal } from "svelte-modals";
  import NativeInventory from "./lib/NativeInventory.svelte";
  import { SvelteToast } from "@zerodevx/svelte-toast";
  import type { Device } from "./lib/interfaces/bluetooth-device.interface";
  import { isMock, manager, scenario } from "./lib/backend";
  import { errorMessage, type NativeInput } from "./lib/management";
  import { reconcileControllers,sameNativeInventory } from "./lib/controller-identity";
  import NativeControllerCard from "./lib/NativeControllerCard.svelte";
  import PlayerProfiles from "./lib/PlayerProfiles.svelte";
  import MultiplayerTester from "./lib/MultiplayerTester.svelte";
  import ConfigurationBackup from "./lib/ConfigurationBackup.svelte";
  import DiagnosticReport from "./lib/DiagnosticReport.svelte";
  import BatteryOverview from "./lib/BatteryOverview.svelte";
  import Ds3Helper from "./lib/Ds3Helper.svelte";
  import type { HelperStatus } from "../../services/web-input/src/ds3-helper";
  import {language,t,loadLanguage,saveLanguage} from "./lib/localization";
  import { emptyProfiles, loadProfiles, replaceProfiles, resetInvalidProfiles, playerSlot, profileAddress, type Profiles } from "./lib/profiles";
  import { onMount, tick } from "svelte";
  import type { Subscription } from "rxjs";

  let isModalShowing = false;
  let dashboard: HTMLElement;
  let modalArea: HTMLElement;
  let devices: Device[] = [];
  let nativeInputs: NativeInput[] = [];
  let nativeError = "";
  let helper: HelperStatus | undefined;
  let alive = false;
  let nativeTimer: ReturnType<typeof setTimeout>;
  let nativeRunning = false;
  let nativeGeneration = 0;
  let statusGeneration = 0;
  let error = "";
  let statusSubscription: Subscription;
  let profiles = emptyProfiles();
  let profileError = "";
  let profileLoadFailed = false;
  let languageError="";
  function changeLanguage(){
    const next=$language==="en"?"es":"en";
    try{saveLanguage(window.localStorage,next);language.set(next);document.documentElement.lang=next;languageError="";}
    catch(_){languageError="Language preference could not be saved / No se pudo guardar el idioma.";}
  }
  function reloadProfiles(){
    try{profiles=loadProfiles(window.localStorage);profileLoadFailed=false;profileError="";}
    catch(failure){profiles=emptyProfiles();profileLoadFailed=true;profileError=errorMessage(failure);}
    return {profiles,loadFailed:profileLoadFailed};
  }
  function saveProfiles(next: Profiles,expected:Profiles) {
    if (profileLoadFailed) throw new Error("Stored profiles could not be loaded; reset them explicitly first");
    profiles = replaceProfiles(window.localStorage,expected,next);
    profileError = "";
    return profiles;
  }
  function resetProfiles() {
    profiles = resetInvalidProfiles(window.localStorage);
    profileLoadFailed = false;
    profileError = "";
    return profiles;
  }

  function subscribeDevices() {
    statusSubscription?.unsubscribe();
    const token = ++statusGeneration;
    if (!alive || document.hidden) return;
    error = "";
    statusSubscription = manager.watchDevices().subscribe({
      next: value => { if (alive && token === statusGeneration) devices = value; },
      error: failure => { if (alive && token === statusGeneration) { devices = []; error = errorMessage(failure); } }
    });
  }

  async function refreshNative() {
    clearTimeout(nativeTimer);
    if (!alive || isModalShowing || document.hidden || nativeRunning) return;
    nativeRunning = true;
    const token = nativeGeneration;
    try {
      const inputs = await manager.listNativeInputs();
      // Optional: absent on unrooted TVs or older services.
      const helperStatus = await manager.ds3HelperStatus().catch(() => undefined);
      if (alive && token === nativeGeneration) {
        helper = helperStatus;
        if(!sameNativeInventory(nativeInputs,inputs))nativeInputs=inputs;
        nativeError="";
      }
    } catch (failure) {
      if (alive && token === nativeGeneration) { nativeInputs = []; nativeError = errorMessage(failure); }
    } finally {
      nativeRunning = false;
      if (alive && !isModalShowing && !document.hidden)
        nativeTimer = setTimeout(refreshNative, token === nativeGeneration ? 2000 : 0);
    }
  }

  function visibility() {
    nativeGeneration++;
    statusGeneration++;
    clearTimeout(nativeTimer);
    if (document.hidden) {
      statusSubscription?.unsubscribe();
      devices = [];
      nativeInputs = [];
      error = "";
      nativeError = "";
    } else {
      subscribeDevices();
      void refreshNative();
    }
  }

  onMount(() => {
    alive = true;
    language.set(loadLanguage(window.localStorage));
    document.documentElement.lang=$language;
    reloadProfiles();
    const navigation = new RemoteNavigation(() => isModalShowing ?
      Array.from(modalArea.querySelectorAll<HTMLElement>(".focusableArea")).pop() : dashboard);
    let opener:HTMLElement;
    let openerCard:HTMLElement;
    const modalSubscription = modals.subscribe(value => {
      const showing = value.length > 0;
      if(showing && !isModalShowing && document.activeElement instanceof HTMLElement){
        opener=document.activeElement;
        openerCard=opener.closest<HTMLElement>(".device-card");
      }
      const wasShowing=isModalShowing;
      isModalShowing = showing;
      nativeGeneration++;
      clearTimeout(nativeTimer);
      if (!isModalShowing) void refreshNative();
      void tick().then(()=>{
        if(!alive)return;
        navigation.refresh(wasShowing&&!showing ? (opener && document.documentElement.contains(opener) && opener.classList.contains("focusable") ? opener : openerCard) : undefined);
      });
    });
    document.addEventListener("visibilitychange", visibility);
    subscribeDevices();
    void refreshNative();
    return () => {
      alive = false;
      document.removeEventListener("visibilitychange", visibility);
      clearTimeout(nativeTimer);
      modalSubscription();
      statusSubscription?.unsubscribe();
      navigation.destroy();
    };
  });

  async function reconnectDemo() {
    if (import.meta.env.DEV && import.meta.env.MODE === "mock") {
      const {default:Demo}=await import("./lib/ReconnectDemo.svelte");
      openModal(Demo);
    }
  }
  async function feedbackDemo() {
    if (import.meta.env.DEV && import.meta.env.MODE === "mock") {
      const {default:Demo}=await import("./lib/FeedbackDemo.svelte");
      openModal(Demo);
    }
  }
  async function ds3PairingDemo() {
    if (import.meta.env.DEV && import.meta.env.MODE === "mock") {
      const {default:Demo}=await import("./lib/Ds3PairingDemo.svelte");
      openModal(Demo);
    }
  }

  $: controllers = reconcileControllers(devices, nativeInputs);
</script>

<main bind:this={dashboard} class:focusableArea={!isModalShowing} aria-hidden={isModalShowing ? "true" : undefined}>
  <div class="top">
    <h1>{$t("Gamepad Manager")}</h1>
    {#if $language==="es"}<p>Algunos mensajes técnicos y de simulación siguen en inglés.</p>{/if}
    {#if isMock}<p>Simulation mode: {scenario} (no TV connection)</p>{/if}
    {#if error}
      <p role="alert">{error}</p>
      <button class="focusable" on:click={subscribeDevices}>{$t("Retry")}</button>
    {:else if controllers.length === 0}
      <p>{$t("No known gamepads. Select Add controller to discover one.")}</p>
    {/if}
    {#if nativeError}<p>{$t("Native inventory")}: {nativeError}</p>{/if}
    {#if profileError}<p>{$t("Player profiles")}: {profileError}</p>{/if}
    {#if languageError}<p role="alert">{languageError}</p>{/if}
  </div>
  <div class="middle">
    <DeviceCard device={null} />
    {#each controllers as controller (controller.id)}
      {#if controller.bluetooth}
        <DeviceCard device={controller.bluetooth} nativeInputs={controller.native} player={playerSlot(profiles, controller)} calibrationAddress={profileAddress(controller)} />
      {:else}
        <NativeControllerCard {controller} {helper} player={playerSlot(profiles, controller)} />
      {/if}
    {/each}
  </div>
  <div class="bottom">
    <button class="focusable" on:click={() => openModal(NativeInventory)}>{$t("Native input inventory")}</button>
    {#if helper?.installed}<button class="focusable" on:click={() => openModal(Ds3Helper)}>{$t("PS3 controllers")}</button>{/if}
    <button class="focusable" on:click={() => openModal(MultiplayerTester,{profiles})}>{$t("Four-player tester")}</button>
    <button class="focusable" on:click={() => openModal(BatteryOverview,{profiles})}>{$t("Controller battery overview")}</button>
    <button class="focusable" on:click={() => openModal(ConfigurationBackup,{restored:reloadProfiles})}>{$t("Configuration backup")}</button>
    <button class="focusable" on:click={() => openModal(DiagnosticReport)}>{$t("Diagnostic report")}</button>
    {#if isMock}<button class="focusable" on:click={reconnectDemo}>Simulate reconnect policy</button>{/if}
    {#if isMock}<button class="focusable" on:click={feedbackDemo}>Simulate controller feedback</button>{/if}
    {#if isMock}<button class="focusable" on:click={ds3PairingDemo}>Simulate DS3 host transaction</button>{/if}
    <button class="focusable" on:click={() => openModal(PlayerProfiles, { controllers, profiles, save: saveProfiles,
      loadFailed: profileLoadFailed, reset: resetProfiles, refresh:reloadProfiles })}>{$t("Player profiles")}</button>
    <button class="focusable" on:click={changeLanguage}>{$language==="en"?"Español":"English"}</button>
  </div>
</main>

<SvelteToast />

<div bind:this={modalArea}><Modals /></div>

<style>
  main {
    display: flex;
    flex-direction: column;
    width: 100vw;
    height: 100vh;
    background: #263238;
  }

  .top {
    height: 27%;
    color: #eee;
  }
  .top h1 {
    font-size: 2em;
    margin-bottom: 0.5em;
  }
  .middle {
    background: #37474f;
    height: 60%;
    display: flex;
    justify-content: center;
    flex-wrap: wrap;
    overflow: auto;
  }
  .bottom {
    padding: 12px;
  }
  .bottom button {
    color: #eee;
    background: #37474f;
  }
</style>
