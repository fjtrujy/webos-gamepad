<script lang="ts">
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { manager, isMock } from "./backend";
  import { errorMessage, type NativeInput } from "./management";
  import { axisName, axisPercent, stateChanged, type InputSnapshot } from "./input-state";

  export let input: NativeInput;
  export let alternatives: NativeInput[] = [];
  let state: InputSnapshot;
  let error = "";
  let changed = false;
  let samples = 0;
  let alive = false;
  let timer: ReturnType<typeof setTimeout>;
  let running = false;
  let generation = 0;
  function reset() { state = undefined; changed = false; samples = 0; error = ""; }
  async function sample() {
    if (!alive || running || document.hidden) return;
    const token = generation;
    running = true;
    try {
      const next = await manager.sampleInput(input);
      if (alive && token === generation) {
        if (state && stateChanged(state, next)) changed = true;
        state = next;
        error = "";
        samples++;
      }
    } catch (failure) {
      if (alive && token === generation) { reset(); error = errorMessage(failure); }
    } finally { running = false; }
    if (alive && !document.hidden && !error) timer = setTimeout(sample, token === generation ? 250 : 0);
  }
  function selectInput(next: NativeInput) {
    generation++;
    input = next;
    clearTimeout(timer);
    reset();
    void sample();
  }
  function visibility() {
    generation++;
    clearTimeout(timer);
    reset();
    if (!document.hidden) void sample();
  }
  onMount(() => {
    alive = true;
    document.addEventListener("visibilitychange", visibility);
    void sample();
  });
  onDestroy(() => {
    alive = false;
    clearTimeout(timer);
    document.removeEventListener("visibilitychange", visibility);
  });
  function exit() { closeModal(); }
  function back(event: KeyboardEvent) {
    if (event.key === "Escape" || event.keyCode === 461) { event.preventDefault(); exit(); }
  }
</script>

<section class="tester focusableArea" aria-label="Controller input tester">
  <h1>Test {input.name || "controller"}</h1>
  {#if isMock}<p>Simulated input sequence (no physical controller)</p>{/if}
  <p>Move a stick or hold a button. Sampled Linux control state; brief presses may be missed. No input grabbing or injection.</p>
  <button class="focusable" on:click={exit}>Back to devices</button>
  {#if alternatives.length > 1}
    <div class="buttons" aria-label="Select native interface">
      {#each alternatives as candidate (candidate.sysfs + candidate.event)}
        <button class="focusable" aria-pressed={candidate.event === input.event && candidate.sysfs === input.sysfs}
          on:click={() => selectInput(candidate)}>{candidate.bus === 3 ? "USB" : "Bluetooth"} · {candidate.event}</button>
      {/each}
    </div>
  {/if}
  {#if error}
    <p role="alert">{error}</p>
    <button class="focusable" on:click={sample}>Retry test</button>
  {:else if state}
    <p role="status">{changed ? "Control changes observed" : "State readable; no changes observed yet"} · Samples: {samples}</p>
    <h2>Buttons</h2>
    <div class="buttons">
      {#each state.buttons as button (button.code)}
        <span class:pressed={button.pressed} aria-label={"Button " + button.code + (button.pressed ? " pressed" : " released")}>
          {button.code} {button.pressed ? "ON" : "off"}
        </span>
      {/each}
    </div>
    <h2>Axes</h2>
    <div class="axes">
      {#each state.axes as axis (axis.code)}
        <div class="axis">
          <strong>{axisName(axis.code)}</strong>
          <div class="track" role="meter" aria-label={axisName(axis.code)} aria-valuemin={axis.minimum} aria-valuemax={axis.maximum} aria-valuenow={Math.max(axis.minimum, Math.min(axis.maximum, axis.value))}>
            <span style={"width:" + axisPercent(axis) + "%"} />
          </div>
          <span>{axis.value} / [{axis.minimum}, {axis.maximum}]</span>
        </div>
      {/each}
    </div>
  {:else}
    <p>Reading selected controller…</p>
  {/if}
</section>
<svelte:window on:keydown={back} />

<style>
  .tester { position: absolute; z-index: 99999; top: 0; left: 0; right: 0; bottom: 0;
    padding: 4vh 6vw; overflow: auto; color: #eee; background: #263238; text-align: left; }
  h1 { font-size: 2em; }
  button { background: #37474f; color: #eee; }
  .buttons, .axes { display: flex; flex-wrap: wrap; }
  .buttons span { background: #37474f; margin: 4px; padding: 10px 16px; }
  .buttons button { margin: 4px; }
  .buttons button[aria-pressed="true"] { border-color: #77c8ff; }
  .buttons .pressed { background: #138753; color: white; }
  .axis { width: 40%; margin: 8px; padding: 10px; background: #37474f; }
  .track { height: 14px; background: #263238; margin: 8px 0; }
  .track span { display: block; height: 100%; background: #77c8ff; }
</style>
