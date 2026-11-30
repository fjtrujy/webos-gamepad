<script lang="ts">
  import type { NativeInput } from "./management";
  import { errorMessage } from "./management";
  import type { InputSnapshot } from "./input-state";
  import { actions, assignButton, buttonSignature, mappingKey, loadMappings, saveMapping, mappedButtons, exportButtonProfile,
    type Action, type Binding } from "./button-mapping";
  export let input: NativeInput;
  export let state: InputSnapshot;
  export let alternatives: NativeInput[];
  export let address: string | undefined;
  export let close: () => void;
  const signature = buttonSignature(state);
  const key = mappingKey(input, address, state, alternatives);
  let selected: Action = "South";
  let bindings: Binding[] = [];
  let message = "";
  let error = "";
  let exported = "";
  try {
    if (key) {
      const saved = loadMappings(window.localStorage).find(entry => entry.key === key);
      if (saved) { bindings = saved.bindings; message = "Saved button mapping loaded"; }
    }
  } catch (failure) { error = errorMessage(failure); }
  $: compatible = !!signature && signature === buttonSignature(state);
  $: mapped = compatible ? mappedButtons(state, bindings) : [];
  function assign(code?: number) {
    if (!compatible) return;
    try {
      bindings = assignButton(bindings, selected, code, state.buttons.map(button => button.code));
      exported = "";
      message = "Unsaved mapping preview"; error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function capture() {
    const pressed = state.buttons.filter(button => button.pressed);
    if (pressed.length !== 1) { error = "Hold exactly one controller button."; return; }
    assign(pressed[0].code);
  }
  function save(remove = false) {
    if (!key || !compatible) return;
    try {
      saveMapping(window.localStorage, key, remove ? [] : bindings);
      if (remove) bindings = [];
      exported = "";
      message = remove ? "Saved button mapping removed" : "Button mapping saved"; error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function exportProfile() {
    if (!key || !compatible) return;
    try { exported = exportButtonProfile(key, bindings); error = ""; }
    catch (failure) { error = errorMessage(failure); }
  }
</script>
<section class="mapping" aria-label="Button mapping preview">
  <h2>Button mapping preview</h2>
  <p>Choose a logical action, then a physical Linux button. This preview does not remap native games or the operating system.</p>
  <button class="focusable" on:click={close}>Close mapping</button>
  {#if !compatible}<p role="alert">Button capabilities changed. Reopen mapping before editing.</p>
  {:else}
    <div class="buttons">
      {#each actions as action}
        <button class="focusable" aria-pressed={selected === action} on:click={() => selected = action}>
          {action}{bindings.find(binding => binding.action === action) ? " · " + bindings.find(binding => binding.action === action).code : ""}
        </button>
      {/each}
    </div>
    <p>Assign {selected}:</p>
    <div class="buttons">
      {#each state.buttons as button}
        <button class="focusable" class:pressed={button.pressed} on:click={() => assign(button.code)}>Map button {button.code}</button>
      {/each}
      <button class="focusable" on:click={capture}>Capture held button</button>
      <button class="focusable" on:click={() => assign()}>Release selected action</button>
    </div>
    <div class="buttons" aria-label="Mapped actions">
      {#each mapped as item}
        <span class:pressed={item.pressed}>{item.action}: {item.pressed ? "ON" : "off"}</span>
      {/each}
    </div>
    {#if key}
      <button class="focusable" on:click={() => save()}>Save button mapping</button>
      <button class="focusable" on:click={() => save(true)}>Remove saved button mapping</button>
      <button class="focusable" on:click={exportProfile}>Export native button profile</button>
      {#if exported}
        <p>Copy this profile to a file for a compatible native client. It contains the reported controller address; share only with intended recipients. This does not install a mapping.</p>
        <textarea class="focusable" aria-label="Native button profile" readonly rows="6" value={exported} />
      {/if}
    {:else}<p>Session preview only: no reliable persistent interface identity.</p>{/if}
    {#if message}<p>{message}</p>{/if}
    {#if error}<p role="alert">{error}</p>{/if}
  {/if}
</section>
<style>
  .mapping { background: #37474f; padding: 16px; margin: 12px 0; }
  .buttons { display: flex; flex-wrap: wrap; }
  button, .buttons span { background: #263238; color: #eee; padding: 8px; margin: 4px; }
  button[aria-pressed="true"] { border-color: #77c8ff; }
  .pressed { background: #138753; color: white; }
  textarea { display: block; width: 90%; font-family: monospace; }
</style>
