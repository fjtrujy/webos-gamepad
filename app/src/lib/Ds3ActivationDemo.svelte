<script lang="ts">
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { simulateDs3Activation } from "./backend";
  import type { NativeInput } from "./management";
  import type { ActivationResult } from "./ds3-activation";
  export let input: NativeInput;
  let alive = false;
  let busy = false;
  let confirmed = false;
  let generation = 0;
  let result: ActivationResult;
  const messages: Record<ActivationResult, string> = {
    cancelled: "Simulation cancelled.",
    changed: "Selected controller changed or is no longer available.",
    "command-uncertain": "Simulated activation result uncertain. No automatic retry.",
    "input-unverified": "Simulated command completed, but no control changes observed.",
    "input-changes-observed": "Simulated control changes observed after activation."
  };
  function cancel() {
    generation++;
    confirmed = false;
    result = "cancelled";
  }
  async function run() {
    if (!alive || !confirmed || busy || document.hidden) return;
    confirmed = false;
    busy = true;
    result = undefined;
    const token = ++generation;
    try {
      const next = await simulateDs3Activation(input, () => alive && token === generation && !document.hidden);
      if (alive && token === generation) result = next;
    } finally { if (alive) busy = false; }
  }
  function visibility() { if (document.hidden) cancel(); }
  onMount(() => { alive = true; document.addEventListener("visibilitychange", visibility); });
  onDestroy(() => { alive = false; generation++; document.removeEventListener("visibilitychange", visibility); });
  function back(event: KeyboardEvent) {
    if (event.key === "Escape" || event.keyCode === 461) { event.preventDefault(); closeModal(); }
  }
</script>
<section class="demo focusableArea" aria-label="DS3 activation simulation">
  <h1>DS3 activation simulation</h1>
  <p>No hardware is accessed. A single explicit mock report attempt is followed by bounded input-state checks.</p>
  <p>Selected controller: {input.name}</p>
  <button class="focusable" on:click={() => closeModal()}>Back to devices</button>
  {#if busy}
    <button class="focusable" on:click={cancel}>Cancel simulation</button>
    <p>Checking simulated input…</p>
  {:else if confirmed}
    <button class="focusable" on:click={run}>Confirm simulated activation</button>
    <button class="focusable" on:click={cancel}>Cancel simulation</button>
  {:else}
    <button class="focusable" on:click={() => { confirmed = true; result = undefined; }}>Prepare simulated activation</button>
  {/if}
  {#if result}<p role="status">{messages[result]}</p>{/if}
</section>
<svelte:window on:keydown={back} />
<style>
  .demo { position:absolute; z-index:99999; top:0; left:0; right:0; bottom:0; padding:5vh 7vw;
    overflow:auto; background:#263238; color:#eee; text-align:left; }
  button { background:#37474f; color:#eee; margin:4px; }
</style>
