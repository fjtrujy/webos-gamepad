<script lang="ts">
  import { openModal } from "svelte-modals";
  import type { Controller } from "./controller-identity";
  import InputTester from "./InputTester.svelte";
  import Gamepad from "svelte-material-icons/GoogleController.svelte";
  import Ds3Inspection from "./Ds3Inspection.svelte";
  import ControllerCapabilities from "./ControllerCapabilities.svelte";
  import { isUsbDs3 } from "./management";
  import { profileAddress } from "./profiles";
  import { isMock, scenario } from "./backend";
  import {t} from "./localization";
  export let controller: Controller;
  export let player: number | undefined = undefined;
  $: ds3 = controller.native.find(isUsbDs3);
  async function activationDemo() {
    // Keep the mock-only component outside the production module graph.
    if (import.meta.env.DEV && import.meta.env.MODE === "mock") {
      const { default: Demo } = await import("./Ds3ActivationDemo.svelte");
      openModal(Demo, { input: controller.native[0] });
    }
  }
  async function xinputDemo(){
    if(import.meta.env.DEV && import.meta.env.MODE==="mock"){
      const {default:Demo}=await import("./XInputInitializationDemo.svelte");
      openModal(Demo,{input:controller.native[0]});
    }
  }
</script>

<div class="native-card" role="group" aria-label={"Native " + controller.name}>
  <strong>{controller.name}</strong>
  <div class="symbol" aria-hidden="true"><Gamepad /></div>
  <div>{controller.native.some(d => d.bus === 3) ? "USB" : "Bluetooth"} · {$t("Native input present")}</div>
  <div>{$t(controller.identity === "session" ? "Session identity only" : "Reported address")}</div>
  {#if player}<div>{$t("Logical player")} {player}</div>{/if}
  {#if controller.native.some(d => d.bus === 5)}
    <div>{$t("Bluetooth cache unavailable; bond unknown")}</div>
  {/if}
  <button class="focusable" on:click={() => openModal(InputTester, { input: controller.native[0], alternatives: controller.native, calibrationAddress: profileAddress(controller) })}>{$t("Test input")}</button>
  <button class="focusable" on:click={() => openModal(ControllerCapabilities, { input: controller.native[0] })}>{$t("Capabilities")}</button>
  {#if ds3}<button class="focusable" on:click={() => openModal(Ds3Inspection, { input: ds3 })}>{$t("Inspect USB pairing")}</button>{/if}
  {#if isMock && ["ds3-inactive", "ds3-activation-error", "ds3-no-input"].includes(scenario)}
    <button class="focusable" on:click={activationDemo}>Simulate DS3 activation</button>
  {/if}
  {#if isMock && scenario==="xinput-inactive"}
    <button class="focusable" on:click={xinputDemo}>Simulate XInput initialization</button>
  {/if}
</div>

<style>
  .native-card { background: #c4c4c4; border: 5px solid #000; color: #213547;
    width: 164px; height: 340px; padding: 12px; margin: 32px;
    display: flex; flex-direction: column; justify-content: space-between; }
  .native-card strong { font-size: 19px; }
  .symbol { font-size: 3em; }
  button { background: #37474f; color: #eee; }
</style>
