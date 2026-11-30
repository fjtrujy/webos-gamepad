<script lang="ts">
  import SpatialNavigation from "spatial-navigation-ts";
  import DeviceCard from "./lib/DeviceCard.svelte";
  import { Modals, action, openModal } from "svelte-modals";
  import NativeInventory from "./lib/NativeInventory.svelte";
  import { SvelteToast } from "@zerodevx/svelte-toast";
  import type { Device } from "./lib/interfaces/bluetooth-device.interface";
  import { isMock, manager, scenario } from "./lib/backend";
  import { errorMessage, type NativeInput } from "./lib/management";
  import { reconcileControllers } from "./lib/controller-identity";
  import NativeControllerCard from "./lib/NativeControllerCard.svelte";
  import PlayerProfiles from "./lib/PlayerProfiles.svelte";
  import MultiplayerTester from "./lib/MultiplayerTester.svelte";
  import { emptyProfiles, loadProfiles, storeProfiles, playerSlot, profileAddress, type Profiles } from "./lib/profiles";
  import { afterUpdate, onMount } from "svelte";
  import type { Subscription } from "rxjs";

  let isModalShowing = false;
  let initialized = false;
  let devices: Device[] = [];
  let nativeInputs: NativeInput[] = [];
  let nativeError = "";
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
  function saveProfiles(next: Profiles) {
    if (profileLoadFailed) throw new Error("Stored profiles could not be loaded; reset them explicitly first");
    profiles = storeProfiles(window.localStorage, next);
    profileError = "";
  }
  function resetProfiles() {
    profiles = storeProfiles(window.localStorage, emptyProfiles());
    profileLoadFailed = false;
    profileError = "";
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
      if (alive && token === nativeGeneration) { nativeInputs = inputs; nativeError = ""; }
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
    try { profiles = loadProfiles(window.localStorage); }
    catch (failure) { profileError = errorMessage(failure); profileLoadFailed = true; }
    SpatialNavigation.init();
    SpatialNavigation.add("dashboard", { selector: ".focusableArea .focusable" });
    initialized = true;
    const modalSubscription = action.subscribe(value => {
      isModalShowing = value === "push";
      nativeGeneration++;
      clearTimeout(nativeTimer);
      if (!isModalShowing) void refreshNative();
    });
    document.addEventListener("visibilitychange", visibility);
    subscribeDevices();
    void refreshNative();
    return () => {
      alive = false;
      document.removeEventListener("visibilitychange", visibility);
      clearTimeout(nativeTimer);
      initialized = false;
      modalSubscription();
      statusSubscription?.unsubscribe();
      SpatialNavigation.uninit();
    };
  });

  function handleKeydown(event: KeyboardEvent) {
    const element = document.activeElement;
    if (event.keyCode === 13 && element instanceof HTMLElement &&
        element.classList.contains("focusable") && element.tagName !== "BUTTON") {
      event.preventDefault();
      element.click();
    }
  }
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

  afterUpdate(() => {
    if (!initialized) return;
    SpatialNavigation.makeFocusable();
    if (!document.activeElement?.closest(".focusableArea") ||
        !document.activeElement.classList.contains("focusable")) SpatialNavigation.focus();
  });

  $: controllers = reconcileControllers(devices, nativeInputs);
</script>

<main class:focusableArea={!isModalShowing}>
  <div class="top">
    <h1>Gamepad Manager</h1>
    {#if isMock}<p>Simulation mode: {scenario} (no TV connection)</p>{/if}
    {#if error}
      <p role="alert">{error}</p>
      <button class="focusable" on:click={subscribeDevices}>Retry</button>
    {:else if controllers.length === 0}
      <p>No known gamepads. Select Add controller to discover one.</p>
    {/if}
    {#if nativeError}<p>Native inventory: {nativeError}</p>{/if}
    {#if profileError}<p>Player profiles: {profileError}</p>{/if}
  </div>
  <div class="middle">
    <DeviceCard device={null} />
    {#each controllers as controller (controller.id)}
      {#if controller.bluetooth}
        <DeviceCard device={controller.bluetooth} nativeInputs={controller.native} player={playerSlot(profiles, controller)} calibrationAddress={profileAddress(controller)} />
      {:else}
        <NativeControllerCard {controller} player={playerSlot(profiles, controller)} />
      {/if}
    {/each}
  </div>
  <div class="bottom">
    <button class="focusable" on:click={() => openModal(NativeInventory)}>Native input inventory</button>
    <button class="focusable" on:click={() => openModal(MultiplayerTester,{profiles})}>Four-player tester</button>
    {#if isMock}<button class="focusable" on:click={reconnectDemo}>Simulate reconnect policy</button>{/if}
    {#if isMock}<button class="focusable" on:click={feedbackDemo}>Simulate controller feedback</button>{/if}
    <button class="focusable" on:click={() => openModal(PlayerProfiles, { controllers, profiles, save: saveProfiles,
      loadFailed: profileLoadFailed, reset: resetProfiles })}>Player profiles</button>
  </div>
</main>

<SvelteToast />

<Modals />

<svelte:window on:keydown={handleKeydown} />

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
