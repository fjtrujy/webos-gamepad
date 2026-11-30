<script lang="ts">
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { manager, isMock } from "./backend";
  import { errorMessage, type NativeInput } from "./management";
  import { axisName, axisPercent, stateChanged, type InputSnapshot, type InputAxis } from "./input-state";
  import { calibratedValue, calibrationKey, compatibleCalibration, defaultCalibration, loadCalibrations,
    saveCalibration, validCalibration, type AxisCalibration } from "./calibration";
  import { controllerFamily } from "./controller-family";
  import ButtonMapping from "./ButtonMapping.svelte";

  export let input: NativeInput;
  export let alternatives: NativeInput[] = [];
  export let calibrationAddress: string | undefined = undefined;
  let selectedCode: number | undefined;
  let calibration: AxisCalibration | undefined;
  let calibrationMessage = "";
  let calibrationError = "";
  let showMapping = false;
  let eventMode = false;
  let frames = 0, transitions = 0, losses = 0;
  $: selectedAxis = state?.axes.find(axis => axis.code === selectedCode);
  $: key = selectedCode === undefined ? undefined : calibrationKey(input, calibrationAddress, selectedCode);
  $: preview = selectedAxis && calibration && compatibleCalibration(selectedAxis, calibration) ?
    calibratedValue(selectedAxis, calibration) : undefined;
  function chooseAxis(axis: InputAxis) {
    selectedCode = axis.code;
    calibration = defaultCalibration(axis);
    calibrationMessage = "";
    calibrationError = "";
    try {
      const id = calibrationKey(input, calibrationAddress, axis.code);
      if (id) {
        const saved = loadCalibrations(window.localStorage).entries.find(entry => entry.key === id);
        if (saved && compatibleCalibration(axis, saved.settings)) {
          calibration = saved.settings;
          calibrationMessage = "Saved calibration loaded";
        } else if (saved) calibrationError = "Saved calibration range differs; preview uses default settings.";
      }
    } catch (failure) { calibrationError = errorMessage(failure); }
  }
  function changeCalibration(change: Partial<AxisCalibration>) {
    if (!calibration || !selectedAxis || !compatibleCalibration(selectedAxis, calibration)) return;
    const next = { ...calibration, ...change };
    if (!validCalibration(next)) { calibrationError = "Center must be strictly inside the axis range."; return; }
    calibration = next;
    calibrationError = "";
    calibrationMessage = "Unsaved preview";
  }
  function persistCalibration(remove = false) {
    if (!key || !calibration || !selectedAxis || !compatibleCalibration(selectedAxis, calibration)) return;
    try {
      saveCalibration(window.localStorage, key, remove ? undefined : calibration);
      if (remove) calibration = defaultCalibration(selectedAxis);
      calibrationMessage = remove ? "Saved calibration removed" : "Calibration saved";
      calibrationError = "";
    } catch (failure) { calibrationError = errorMessage(failure); }
  }
  let state: InputSnapshot;
  let error = "";
  let changed = false;
  let samples = 0;
  let alive = false;
  let timer: ReturnType<typeof setTimeout>;
  let running = false;
  let generation = 0;
  function reset() {
    state = undefined; changed = false; samples = 0; error = "";
    selectedCode = undefined; calibration = undefined; calibrationMessage = ""; calibrationError = "";
    showMapping = false;
    frames = transitions = losses = 0;
  }
  async function sample() {
    if (!alive || running || document.hidden) return;
    const token = generation;
    running = true;
    try {
      const observed = eventMode ? await manager.observeInput(input) : undefined;
      const next = observed ? observed.state : await manager.sampleInput(input);
      if (alive && token === generation) {
        const different = !state || stateChanged(state,next);
        if (state && different) changed = true;
        if (observed) {
          frames += observed.frames;
          transitions += observed.buttonTransitions;
          losses += observed.lost;
          if (observed.changedFrames) changed = true;
        }
        if(different)state=next;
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
  function toggleEvents() {
    eventMode = !eventMode;
    selectInput(input);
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
  <p>Reported family: {controllerFamily(input).label}. {controllerFamily(input).guidance}</p>
  {#if isMock}<p>Simulated input sequence (no physical controller)</p>{/if}
  <p>Move a stick or hold a button. Sampled Linux control state; brief presses may be missed. No input grabbing or injection.</p>
  <button class="focusable" on:click={exit}>Back to devices</button>
  <button class="focusable" aria-pressed={eventMode} on:click={toggleEvents}>{eventMode ? "Use snapshots" : "Observe event windows"}</button>
  {#if eventMode}
    <p>Bounded event windows detect short presses within each window. Gaps between windows are not monitored.</p>
    <p aria-label="Event window counters">Frames: {frames} · Button transitions: {transitions} · Dropped markers: {losses}</p>
    {#if losses}<p>Event loss detected; transition counts may be incomplete.</p>{/if}
  {/if}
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
    {#if state.buttons.length && !showMapping}
      <button class="focusable" on:click={() => showMapping = true}>Map buttons</button>
    {:else if showMapping}
      <ButtonMapping {input} {state} {alternatives} address={calibrationAddress} close={() => showMapping = false} />
    {/if}
    <h2>Axes</h2>
    <div class="axes">
      {#each state.axes as axis (axis.code)}
        <div class="axis">
          <strong>{axisName(axis.code)}</strong>
          <div class="track" role="meter" aria-label={axisName(axis.code)} aria-valuemin={axis.minimum} aria-valuemax={axis.maximum} aria-valuenow={Math.max(axis.minimum, Math.min(axis.maximum, axis.value))}>
            <span style={"width:" + axisPercent(axis) + "%"} />
          </div>
          <span>{axis.value} / [{axis.minimum}, {axis.maximum}]</span>
          {#if defaultCalibration(axis)}
            <button class="focusable" on:click={() => chooseAxis(axis)}>Calibrate {axisName(axis.code)}</button>
          {/if}
        </div>
      {/each}
    </div>
    {#if selectedAxis && calibration}
      <section class="calibration" aria-label="Axis calibration preview">
        <h2>Calibration preview · {axisName(selectedAxis.code)}</h2>
        <p>For centered axes only. These settings affect this tester preview, not native games or the operating system.</p>
        {#if preview !== undefined}
          <p>Normalized value: {preview.toFixed(3)} · Center: {calibration.center} · Deadzone: {calibration.deadzone}%</p>
          <div class="buttons">
            <button class="focusable" on:click={() => changeCalibration({ center: selectedAxis.value })}>Capture center</button>
            <button class="focusable" on:click={() => changeCalibration({ deadzone: Math.max(0, calibration.deadzone - 5) })}>Decrease deadzone</button>
            <button class="focusable" on:click={() => changeCalibration({ deadzone: Math.min(50, calibration.deadzone + 5) })}>Increase deadzone</button>
            <button class="focusable" aria-pressed={calibration.inverted} on:click={() => changeCalibration({ inverted: !calibration.inverted })}>Invert axis</button>
            <button class="focusable" on:click={() => { calibration = defaultCalibration(selectedAxis); calibrationMessage = "Unsaved preview"; calibrationError = ""; }}>Reset preview</button>
            {#if key}
              <button class="focusable" on:click={() => persistCalibration()}>Save calibration</button>
              <button class="focusable" on:click={() => persistCalibration(true)}>Remove saved calibration</button>
            {/if}
          </div>
          {#if !key}<p>Session preview only: no reliable persistent identity for this interface.</p>{/if}
        {:else}
          <p role="alert">Axis range changed. Select the axis again before calibrating.</p>
        {/if}
        {#if calibrationMessage}<p>{calibrationMessage}</p>{/if}
        {#if calibrationError}<p role="alert">{calibrationError}</p>{/if}
      </section>
    {/if}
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
  .calibration { background: #37474f; padding: 16px; margin: 12px 0; }
</style>
