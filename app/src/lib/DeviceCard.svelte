<script lang="ts">
  import type { Device } from "./interfaces/bluetooth-device.interface";
  import PlusThick from "svelte-material-icons/PlusThick.svelte";
  import { openModal } from "svelte-modals";
  import DeviceFinder from "./DeviceFinder.svelte";
  import DeviceIcon from "./DeviceIcon.svelte";
  import { toast } from "@zerodevx/svelte-toast";
  import { onMount, tick } from "svelte";
  import { manager } from "./backend";
  import { errorMessage, isUsbDs3, type HidStatus, type NativeInput } from "./management";
  import InputTester from "./InputTester.svelte";
  import Ds3Inspection from "./Ds3Inspection.svelte";
  import ControllerCapabilities from "./ControllerCapabilities.svelte";
  import ReconnectController from "./ReconnectController.svelte";
  import {t} from "./localization";

  export let device: Device;
  export let nativeInputs: NativeInput[] = [];
  export let player: number | undefined = undefined;
  export let calibrationAddress: string | undefined = undefined;
  $: ds3 = nativeInputs.find(isUsbDs3);
  let showMenu = false;
  let busy = false;
  let menu: HTMLButtonElement;
  let card: HTMLDivElement;
  let alive = true;
  let status: HidStatus = { connected: false, connecting: false };
  let statusKnown = false;

  onMount(() => {
    if (!device) return;
    const subscription = manager.watchConnection(device.address).subscribe({
      next: data => { status = data; statusKnown = true; },
      error: failure => { statusKnown = false; toast.push(errorMessage(failure)); }
    });
    return () => { alive = false; subscription.unsubscribe(); };
  });

  function pairNewDevice() {
    openModal(DeviceFinder);
  }

  async function toggleMenu(event: MouseEvent) {
    event.stopPropagation();
    event.preventDefault();
    showMenu = !showMenu;
    await tick();
    if (showMenu) menu?.focus();
    else card?.focus();
  }

  function focusOut(event: FocusEvent) {
    const next = event.relatedTarget;
    if (next instanceof Node && card.contains(next)) return;
    showMenu = false;
  }

  async function toggleConnect(event: MouseEvent) {
    event.stopPropagation();
    if (busy || !statusKnown || status.connecting) return;
    busy = true;
    try {
      if (status.connected) await manager.disconnect(device.address);
      else await manager.connect(device.address);
    } catch (failure) {
      if (alive) toast.push(errorMessage(failure));
    } finally { if (alive) busy = false; }
  }

  function testInput(event: MouseEvent) {
    event.stopPropagation();
    if (nativeInputs.length) openModal(InputTester, { input: nativeInputs[0], alternatives: nativeInputs, calibrationAddress });
  }

  async function unpair(event: MouseEvent) {
    event.stopPropagation();
    if (busy) return;
    busy = true;
    try { await manager.forget(device.address); }
    catch (failure) { if (alive) toast.push(errorMessage(failure)); }
    finally { if (alive) busy = false; }
  }
</script>

<div
  class="device-card"
  class:focusable={!showMenu}
  class:empty={!device}
  class:connected={device?.connectedProfiles?.length > 0}
  tabindex={showMenu ? -1 : 0}
  on:focusout={focusOut}
  role="group"
  aria-label={device ? device.name + " " + device.address : $t("Add controller")}
  on:click={(event) => (!device ? pairNewDevice() : toggleMenu(event))}
  bind:this={card}
>
  {#if device}
    <div class="overlay" />
    <div class="title">{device.name}</div>

    <div class="icon">
      <DeviceIcon {device} />
    </div>

    <div class="details">
      {$t(statusKnown && status.connected ? "Bluetooth connected" : device.paired ? "Paired" : "Not paired")}
      {#if !statusKnown}<div>{$t("HID status unavailable")}</div>{/if}
      {#if nativeInputs.length}<div>{$t("Native input present")}</div>{/if}
      {#if player}<div>{$t("Logical player")} {player}</div>{/if}
    </div>
  {:else}
    <div class="add">
      <PlusThick />
    </div>
    <span>{$t("Add controller")}</span>
  {/if}

  {#if showMenu}
    <div class="menu">
      <button
        tabindex="0"
        class="focusable"
        on:click={toggleConnect}
        aria-disabled={busy || status.connecting || !statusKnown}
        bind:this={menu}
      >
        {$t(busy || status.connecting
          ? "Working"
          : status.connected
          ? "Disconnect"
          : "Connect")}
        {#if status.connecting}<span />{/if}
      </button>

      {#if calibrationAddress&&device.paired===true&&device.trusted===true&&device.blocked===false&&device.pairing===false}<button class="focusable" disabled={busy} on:click={event=>{event.stopPropagation();if(!busy)openModal(ReconnectController,{address:device.address,identity:{adapterAddress:device.adapterAddress,deviceClass:device.classOfDevice,deviceType:device.typeOfDevice}});}}>{$t("Reconnect recovery")}</button>{/if}
      <button tabindex="0" class="focusable" on:click={unpair} aria-disabled={busy}>{$t("Unpair")}</button>
      {#if nativeInputs.length}<button class="focusable" on:click={testInput}>{$t("Test input")}</button>{/if}
      {#if nativeInputs.length}<button class="focusable" on:click={event => { event.stopPropagation(); openModal(ControllerCapabilities, { input: nativeInputs[0] }); }}>{$t("Capabilities")}</button>{/if}
      {#if ds3}<button class="focusable" on:click={event => { event.stopPropagation(); openModal(Ds3Inspection, { input: ds3 }); }}>{$t("Inspect USB pairing")}</button>{/if}
    </div>
  {/if}
</div>

<style lang="scss">
  .device-card {
    background-color: rgb(196, 196, 196);
    border: 5px solid black;
    color: #213547;
    padding: 12px;
    width: 188px - 12px * 2;
    display: flex;
    height: 340px;
    margin: 32px;
    opacity: 0.5;
    display: flex;
    flex-direction: column;
    justify-content: space-between;
    position: relative;

    .title {
      font-size: 19px;
    }
    .icon {
      font-size: 5em;
    }

    &.connected {
      opacity: 1;
    }

    &.empty {
      background-color: rgb(38 50 56);
      border: 5px solid rgb(30 38 43);
      opacity: 1;
      color: #eee;
      .add {
        position: relative;
        display: flex;
        color: #eee;
        width: 100%;
        height: 100%;
        align-items: center;
        justify-content: center;
        font-size: 4em;
      }
    }

    .menu {
      position: absolute;
      top: 0px;
      left: 0px;
      background: rgba(0, 0, 0, 0.9);
      width: 100%;
      height: 100%;
      display: flex;
      flex-direction: column;
      justify-content: center;

      button {
        margin: 10px 5px;
        background: rgba(255, 255, 255, 0.5);
        span {
          &:after {
            overflow: hidden;
            display: inline-block;
            vertical-align: bottom;
            -webkit-animation: ellipsis steps(4, end) 3000ms infinite;
            animation: ellipsis steps(4, end) 3000ms infinite;
            content: "\2026"; /* ascii code for the ellipsis character */
            width: 0px;
            position: absolute;
          }
        }
      }
    }
  }

  @keyframes ellipsis {
    to {
      width: 1.25em;
    }
  }

  @-webkit-keyframes ellipsis {
    to {
      width: 1.25em;
    }
  }
</style>
