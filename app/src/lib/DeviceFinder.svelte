<script lang="ts">
  import {t} from "./localization";
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { Subject, type Subscription } from "rxjs";
  import type { Device } from "./interfaces/bluetooth-device.interface";
  import { manager, discovery, pairingOwner } from "./backend";
  import { displayPasskey, errorMessage, validPin, validPasskey } from "./management";

  enum Step { Find, WaitingOn, DisplayCode, ConfirmCode, EnterPin, EnterPasskey, Success, Error }
  let pairables: Device[] = [];
  let targetDevice: Device = null;
  let error = "";
  let code = "";
  let entered = "";
  let isSearching = false;
  let step = Step.Find;
  let alive = true;
  let generation = 0;
  let discoveryGeneration = 0;
  let discoveryTimer: ReturnType<typeof setTimeout>;
  const discoveryOwner = {};
  let stopping = false;
  let stopPending: Promise<boolean>;
  let deviceSub: Subscription;
  let pairing: Subscription;
  let pairTarget: string | undefined;
  let pairLease: object | undefined;
  let cancelPending: Promise<void> = Promise.resolve();
  const cancelConnection = new Subject<void>();

  onMount(() => {
    document.addEventListener("visibilitychange", visibility);
    deviceSub = manager.watchDevices().subscribe({
      next: devices => { pairables = devices.filter(d => !d.paired && !d.connectedProfiles?.includes("hid") && !!d.name); },
      error: failure => { error = errorMessage(failure); }
    });
    search();
  });

  async function stopSearch() {
    discoveryGeneration++;
    clearTimeout(discoveryTimer);
    isSearching = false;
    if (stopPending) return stopPending;
    stopping = true;
    stopPending = discovery.release(discoveryOwner).then(() => true).catch(failure => {
      if (alive) error = "Could not stop owned discovery: " + errorMessage(failure);
      return false;
    });
    const stopped = await stopPending;
    stopPending = undefined;
    stopping = false;
    return stopped;
  }

  async function search() {
    if (!alive || document.hidden || isSearching || stopping || step !== Step.Find) return;
    const token = ++discoveryGeneration;
    isSearching = true;
    error = "";
    let started = false;
    await discovery.acquire(discoveryOwner).then(() => { started = true; }).catch(failure => {
      if (alive && token === discoveryGeneration) { error = errorMessage(failure); isSearching = false; }
    });
    if (!alive || token !== discoveryGeneration || !started) return;
    discoveryTimer = setTimeout(() => { void stopSearch(); }, 20000);
  }

  async function pair(device: Device) {
    if (!alive || (step !== Step.Find && step !== Step.Error)) return;
    const token = ++generation;
    targetDevice = device;
    error = "";
    entered = "";
    code = "";
    step = Step.WaitingOn;
    const stopped = await stopSearch();
    if (!alive || token !== generation) return;
    if (!stopped) { step = Step.Error; return; }
    await cancelPending;
    if (!alive || token !== generation) return;
    pairing?.unsubscribe();
    pairTarget = device.address;
    const lease = {};
    pairLease = lease;
    let terminal = false;
    function fail(failure: unknown) {
      if (!alive || token !== generation) return;
      error = errorMessage(failure);
      step = Step.Error;
      void cancelPair();
    }
    try {
      await pairingOwner.reserve(lease, device.address);
      if (!alive || token !== generation) { await pairingOwner.cancel(lease); return; }
      if (!pairingOwner.start(lease)) throw new Error("Pairing ownership lost");
      pairing = manager.pair(device.address).subscribe({
        next: async data => {
          if (!alive || token !== generation) return;
          switch (data.request) {
            case "endPairing":
              if (terminal) return;
              terminal = true;
              pairTarget = undefined;
              pairLease = undefined;
              pairingOwner.finish(lease);
              try {
                await manager.connect(device.address, cancelConnection);
                if (alive && token === generation) step = Step.Success;
              } catch (failure) {
                if (alive && token === generation) {
                  error = "Pairing completed, but HID connection failed: " + errorMessage(failure);
                  step = Step.Error;
                }
              }
              break;
            case "displayPinCode":
            case "displayPasskey":
              try {
                code = data.request === "displayPinCode" ? data.pinCode : displayPasskey(data.passkey);
                if (data.request === "displayPinCode" && !validPin(code)) throw new Error("Invalid Bluetooth PIN");
              } catch (failure) {
                fail(failure); break;
              }
              step = Step.DisplayCode;
              break;
            case "confirmPassKey":
            case "confirmPasskey":
              try { code = displayPasskey(data.passkey); }
              catch (failure) { fail(failure); break; }
              step = Step.ConfirmCode;
              break;
            case "enterPinCode":
            case "enterPasskey":
              entered = "";
              step = data.request === "enterPinCode" ? Step.EnterPin : Step.EnterPasskey;
              break;
          }
        },
        error: failure => {
          fail(failure);
        },
        complete: () => { if (!terminal) fail(new Error("Pairing ended without a terminal result")); }
      });
    } catch (failure) {
      fail(failure);
    }
  }

  async function confirm(accept: boolean) {
    if (step !== Step.ConfirmCode || !pairTarget) return;
    const token = generation;
    step = Step.WaitingOn;
    try { await manager.confirmPair(targetDevice.address, accept); }
    catch (failure) {
      if (alive && token === generation) { error = errorMessage(failure); step = Step.Error; void cancelPair(); }
    }
  }

  async function submitCode() {
    const pin = step === Step.EnterPin;
    if (!(pin ? validPin(entered) : step === Step.EnterPasskey && validPasskey(entered))) return;
    const token = generation;
    const value = entered;
    entered = "";
    step = Step.WaitingOn;
    try {
      if (pin) await manager.supplyPin(targetDevice.address, value);
      else await manager.supplyPasskey(targetDevice.address, value);
    } catch (failure) {
      if (alive && token === generation) {
        error = errorMessage(failure);
        step = Step.Error;
        void cancelPair();
      }
    }
  }

  function exit() { closeModal(); }

  async function cancelPair() {
    generation++;
    entered = "";
    code = "";
    cancelConnection.next();
    const lease = pairLease;
    pairTarget = undefined;
    pairLease = undefined;
    pairing?.unsubscribe();
    if (lease) {
      // Queue cancellation immediately, before any subsequent wizard can
      // reserve the same device. Stale owners cannot cancel a new pair.
      cancelPending = pairingOwner.cancel(lease).catch(failure => {
        if (alive) error = "Pairing cancellation not verified: " + errorMessage(failure);
      });
    }
    await cancelPending;
  }

  async function newSync() {
    await cancelPair();
    if (!alive) return;
    targetDevice = null;
    step = Step.Find;
    error = "";
    search();
  }

  async function retry() {
    const device = targetDevice;
    await cancelPair();
    if (alive && device) pair(device);
  }

  onDestroy(() => {
    alive = false;
    document.removeEventListener("visibilitychange", visibility);
    deviceSub?.unsubscribe();
    void cancelPair();
    void stopSearch();
  });

  function visibility() { if (document.hidden && alive) exit(); }

  function handleKeydown(event: KeyboardEvent) {
    if (event.keyCode !== 461 && event.key !== "Escape") return;
    event.preventDefault();
    if (step === Step.Find) exit();
    else void newSync();
  }
</script>

<div class="modal focusableArea">
  {#if step === Step.Find}
    <div class="content">
      <h1>{ $t("Pick a new device to sync with") }</h1>
      <em
        >{ $t("Ensure your device is in pairing mode to be discoverable by this tool, then select it in this list.") } <br /> <br />{ $t("Devices that you have already paired with this TV can be found in the previous screen") }</em
      >
      <p>{ $t("For DualShock 3, connect a USB data cable first and use Inspect USB pairing on its dashboard card. Standard Bluetooth controllers should be put in their own pairing mode. USB-only controllers cannot be discovered by Bluetooth.") }</p>
      {#if error}<p role="alert">{error}</p>{/if}
    </div>
    <div class="action">
      <button
        class="focusable"
        class:active={isSearching}
        class:dotdotdot={isSearching}
        on:click={search}
        disabled={isSearching || stopping}
        tabindex="0"
      >
        {$t(isSearching ? "Searching" : "Relaunch search")}
      </button>

      <ul>
        {#each pairables as pairable}
          <li><button class="focusable" on:click={() => pair(pairable)}>{pairable.name}</button></li>
        {/each}
      </ul>
      <button class="focusable" on:click={exit}>{ $t("Back to devices") }</button>
    </div>
  {/if}

  {#if step === Step.DisplayCode || step === Step.ConfirmCode}
    <div class="content">
      <h1>{ $t("Pairing") } {targetDevice.name}</h1>
      <em>{$t(step === Step.ConfirmCode ? "Confirm that both devices show this code" : "Enter this code on the controller")}</em>
      <p class="pairing-code">{code}</p>
    </div>
    <div class="action">
      {#if step === Step.ConfirmCode}
        <button class="focusable" on:click={() => confirm(true)}>{ $t("Confirm") }</button>
        <button class="focusable" on:click={() => confirm(false)}>{ $t("Reject") }</button>
      {/if}
      <button class="focusable" on:click={newSync}>{ $t("Cancel") }</button>
    </div>
  {/if}

  {#if step === Step.WaitingOn}
    <div class="content">
      <h1>{ $t("Pairing") } {targetDevice.name}</h1>
      <em>{ $t("Waiting") }<span class="dotdotdot" /></em>
    </div>

    <div class="action">
      <button class="focusable" on:click={newSync} tabindex="0">{ $t("Cancel") }</button>
    </div>
  {/if}

  {#if step === Step.EnterPin || step === Step.EnterPasskey}
    <div class="content">
      <h1>{ $t("Pairing") } {targetDevice.name}</h1>
      <em>{$t(step === Step.EnterPin ? "Enter the controller PIN" : "Enter the six-digit passkey")}</em>
      <input class="focusable pairing-code" aria-label={$t("Pairing code")} type="text"
        maxlength={step === Step.EnterPin ? 16 : 6} bind:value={entered} autocomplete="off" />
      <p>{ $t("Use the keypad or a keyboard. Codes are not stored.") }</p>
    </div>
    <div class="action keypad">
      <div class="digits">
        {#each ["1","2","3","4","5","6","7","8","9","0"] as digit}
          <button class="focusable" aria-label={$t("Digit") + " " + digit} on:click={() => {
            if (entered.length < (step === Step.EnterPin ? 16 : 6)) entered += digit;
          }}>{digit}</button>
        {/each}
      </div>
      <button class="focusable" on:click={() => entered = entered.slice(0, -1)}>{ $t("Delete digit") }</button>
      <button class="focusable" aria-disabled={!(step === Step.EnterPin ? validPin(entered) : validPasskey(entered))}
        on:click={submitCode}>{ $t("Submit code") }</button>
      <button class="focusable" on:click={newSync}>{ $t("Cancel") }</button>
    </div>
  {/if}

  {#if step === Step.Error}
    <div class="content">
      <h1>{ $t("Could not pair") } {targetDevice.name}</h1>
      <em>{ $t("Got an error while trying to pair your device") }</em>

      <pre class="error">{error}</pre>
    </div>

    <div class="action">
      <button on:click={retry} class="focusable" tabindex="0">{ $t("Retry") }</button>
      <button on:click={newSync} class="focusable" tabindex="0"
        >{ $t("Sync a new device") }</button
      >
      <button on:click={exit} class="focusable" tabindex="0"
        >{ $t("Back to devices") }</button
      >
    </div>
  {/if}

  {#if step === Step.Success}
    <div class="content">
      <h1>{ $t("Successfully paired") } {targetDevice.name}!</h1>
      <em>{ $t("Bluetooth pairing and HID connection requested. Actual controller input has not been verified.") }</em>
    </div>

    <div class="action">
      <button on:click={exit} class="focusable" tabindex="0"
        >{ $t("Back to devices") }</button
      >
      <button on:click={newSync} class="focusable" tabindex="0"
        >{ $t("Sync a new device") }</button
      >
    </div>
  {/if}
</div>

<svelte:window on:keydown={handleKeydown} />

<style lang="scss">
  .dotdotdot {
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
  .modal {
    z-index: 99999;
    position: absolute;
    top: 0px;
    left: 0px;
    width: 100vw;
    height: 100vh;
    background: rgba(0, 0, 0, 0.3);
    display: flex;
    color: #eeeeee;
  }
  .content {
    background-color: #263238;
    width: 100%;
    display: flex;
    flex-direction: column;
    align-items: flex-start;
    padding: 86px;
    padding-top: 15%;
    text-align: left;
    h1 {
      margin-top: 0px;
      font-weight: 500;
    }
    em {
      font-weight: 100;
      font-size: 2em;

      line-height: 1.25em;
    }

    .pairing-code {
      font-size: 3em;
      letter-spacing: 0.1em;
    }
  }
  .action {
    background-color: #37474f;
    width: 40%;
    padding: 48px;
    padding-top: 15%;
    font-size: 20px;

    button {
      width: 100%;
      background: #263238;
      color: #eeeeee;
      border-radius: 4px;

      &.active {
        background: transparent;
      }
    }

    ul {
      list-style: none;
      padding: 0px;
      overflow: auto;
      display: block;
      height: calc(100% - 80px);
      li {
        background: rgba(255, 255, 255, 0.1);
        color: #eeeeee;
        margin: 22px 0px;
        padding: 12px;
      }
    }
  }
  .keypad { padding-top: 6vh; overflow: auto; }
  .digits { display: flex; flex-wrap: wrap; }
  .digits button { width: 30%; margin: 3px; }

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
