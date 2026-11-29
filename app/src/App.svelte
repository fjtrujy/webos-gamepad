<script lang="ts">
  import SpatialNavigation from "spatial-navigation-ts";
  import DeviceCard from "./lib/DeviceCard.svelte";
  import { Modals, action, openModal } from "svelte-modals";
  import NativeInventory from "./lib/NativeInventory.svelte";
  import { SvelteToast } from "@zerodevx/svelte-toast";
  import type { Device } from "./lib/interfaces/bluetooth-device.interface";
  import { isMock, manager, scenario } from "./lib/backend";
  import { errorMessage } from "./lib/management";
  import { afterUpdate, onMount } from "svelte";
  import type { Subscription } from "rxjs";

  let isModalShowing = false;
  let initialized = false;
  let devices: Device[] = [];
  let error = "";
  let statusSubscription: Subscription;

  function subscribeDevices() {
    statusSubscription?.unsubscribe();
    error = "";
    statusSubscription = manager.watchDevices().subscribe({
      next: value => { devices = value; },
      error: failure => { error = errorMessage(failure); }
    });
  }

  onMount(() => {
    SpatialNavigation.init();
    SpatialNavigation.add("dashboard", { selector: ".focusableArea .focusable" });
    initialized = true;
    const modalSubscription = action.subscribe(value => { isModalShowing = value === "push"; });
    subscribeDevices();
    return () => {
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

  afterUpdate(() => {
    if (!initialized) return;
    SpatialNavigation.makeFocusable();
    if (!document.activeElement?.closest(".focusableArea") ||
        !document.activeElement.classList.contains("focusable")) SpatialNavigation.focus();
  });

  function getFilteredDevices(devices: Device[]): Device[] {
    return devices.filter(d => d.paired || d.connectedProfiles?.includes("hid"))
      .sort((a, b) => a.name.localeCompare(b.name) || a.address.localeCompare(b.address));
  }
</script>

<main class:focusableArea={!isModalShowing}>
  <div class="top">
    <h1>Gamepad Manager</h1>
    {#if isMock}<p>Simulation mode: {scenario} (no TV connection)</p>{/if}
    {#if error}
      <p role="alert">{error}</p>
      <button class="focusable" on:click={subscribeDevices}>Retry</button>
    {:else if getFilteredDevices(devices).length === 0}
      <p>No known gamepads. Select Add controller to discover one.</p>
    {/if}
  </div>
  <div class="middle">
    <DeviceCard device={null} />
    {#each getFilteredDevices(devices) as device (device.address)}
      <DeviceCard {device} />
    {/each}
  </div>
  <div class="bottom">
    <button class="focusable" on:click={() => openModal(NativeInventory)}>Native input inventory</button>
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
