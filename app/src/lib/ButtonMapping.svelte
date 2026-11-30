<script lang="ts">
  import type { NativeInput } from "./management";
  import { errorMessage } from "./management";
  import { axisName, type InputSnapshot, type InputAxis } from "./input-state";
  import { axisRoles, assignNativeAxis, exportControllerProfile, type AxisBinding } from "./controller-profile";
  import { calibrationKey, loadCalibrations } from "./calibration";
  import { loadProfiles } from "./profiles";
  import ControllerPreview from "./ControllerPreview.svelte";
  import { axisProfileKey, loadAxisProfiles, saveAxisProfile } from "./axis-profiles";
  import { importNativeProfile,type ImportedProfile } from "./profile-import";
  import { suggestedMapping } from "./mapping-template";
  import { actions, assignButton, buttonSignature, mappingKey, loadMappings, saveMapping, mappedButtons, exportButtonProfile,
    type Action, type Binding } from "./button-mapping";
  export let input: NativeInput;
  export let state: InputSnapshot;
  export let alternatives: NativeInput[];
  export let address: string | undefined;
  export let close: () => void;
  const signature = buttonSignature(state);
  const key = mappingKey(input, address, state, alternatives);
  const axisKey = axisProfileKey(input,address,state,alternatives);
  let selected: Action = "South";
  let bindings: Binding[] = [];
  let message = "";
  let error = "";
  let exported = "";
  let completeExport = "";
  let axisBindings: AxisBinding[] = [];
  let axisRole = 0;
  let showAxes = false;
  let axisMessage = "";
  let showImport = false;
  let importText = "";
  let pendingImport:ImportedProfile|undefined;
  let importError = "";
  let importMessage = "";
  let templateConfirmed = false;
  try {
    if (key) {
      const saved = loadMappings(window.localStorage).find(entry => entry.key === key);
      if (saved) { bindings = saved.bindings; message = "Saved button mapping loaded"; }
    }
  } catch (failure) { error = errorMessage(failure); }
  try {
    if (axisKey) {
      const saved = loadAxisProfiles(window.localStorage).find(entry => entry.key === axisKey);
      if (saved) { axisBindings = saved.bindings; axisMessage = "Saved axis assignments loaded"; }
    }
  } catch (failure) { error = errorMessage(failure); }
  $: axisCompatible = !!axisKey && axisKey === axisProfileKey(input,address,state,alternatives);
  $: compatible = !!signature && signature === buttonSignature(state);
  $: mapped = compatible ? mappedButtons(state, bindings) : [];
  $: template = compatible ? suggestedMapping(input,state) : undefined;
  function applyTemplate(){
    if(!templateConfirmed||!compatible)return;
    const suggestion=suggestedMapping(input,state);
    if(!suggestion)return;
    bindings=suggestion.buttons;
    // Keep existing calibration and axis choices; fill only an empty
    // axis preview, when its full capability signature is still valid.
    if(axisCompatible&&!axisBindings.length){
      axisBindings=suggestion.axes;axisMessage="Unsaved axis assignments";
    }
    templateConfirmed=false;exported="";completeExport="";
    message="Template loaded into unsaved preview. Verify each control.";error="";
  }
  function assign(code?: number) {
    if (!compatible) return;
    try {
      bindings = assignButton(bindings, selected, code, state.buttons.map(button => button.code));
      exported = "";
      completeExport = "";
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
      completeExport = "";
      message = remove ? "Saved button mapping removed" : "Button mapping saved"; error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function exportProfile() {
    if (!key || !compatible) return;
    try { exported = exportButtonProfile(key, bindings); error = ""; }
    catch (failure) { error = errorMessage(failure); }
  }
  function assignAxis(axis: InputAxis) {
    if (!key || !compatible || !axisCompatible) return;
    try {
      const id = calibrationKey(input, address, axis.code);
      const saved = axisRole < 4 && id ? loadCalibrations(window.localStorage).entries.find(entry => entry.key === id)?.settings : undefined;
      axisBindings = assignNativeAxis(axisBindings, axisRole, axis, saved);
      axisMessage = "Unsaved axis assignments";
      completeExport = ""; error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function exportComplete() {
    if (!key || !compatible || !axisCompatible) return;
    completeExport = "";
    try {
      const slot = loadProfiles(window.localStorage).entries.find(entry => entry.address === address)?.slot || 0;
      completeExport = exportControllerProfile(key, bindings, axisBindings, slot, state);
      error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function persistAxes(remove = false) {
    if (!axisCompatible || !axisKey) return;
    try {
      saveAxisProfile(window.localStorage,axisKey,remove ? [] : axisBindings);
      if (remove) axisBindings = [];
      completeExport = "";
      axisMessage = remove ? "Saved axis assignments removed" : "Axis assignments saved";
      error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function validateImport() {
    pendingImport=undefined; importError=""; importMessage="";
    if(!key||!compatible||!axisCompatible)return;
    try { pendingImport=importNativeProfile(importText,key,state); }
    catch(failure){importError=errorMessage(failure);}
  }
  function applyImport(){
    if(!pendingImport||!key||!compatible||!axisCompatible)return;
    // Validate the current snapshot again; never apply stale capabilities.
    try{
      const next=importNativeProfile(importText,key,state);
      bindings=next.buttons;
      if(next.axes!==undefined){axisBindings=next.axes;axisMessage="Unsaved axis assignments";showAxes=true;}
      message="Unsaved mapping preview";exported="";completeExport="";
      pendingImport=undefined;
      importMessage="Imported into preview. Save button and axis assignments explicitly to persist.";
      importError="";
    }catch(failure){pendingImport=undefined;importError=errorMessage(failure);}
  }
</script>
<section class="mapping" aria-label="Button mapping preview">
  <h2>Button mapping preview</h2>
  <p>Choose a logical action, then a physical Linux button. This preview does not remap native games or the operating system.</p>
  <button class="focusable" on:click={close}>Close mapping</button>
  {#if !compatible}<p role="alert">Button capabilities changed. Reopen mapping before editing.</p>
  {:else}
    <ControllerPreview {state} {bindings} axes={axisBindings} />
    {#if template}
      <p>Suggested layout: {template.label}. Verify physical controls before saving.</p>
      {#if templateConfirmed}
        <p>Replace the current button preview with {template.buttons.length} suggested assignments? Existing axis assignments are retained.</p>
        <button class="focusable" on:click={applyTemplate}>Apply suggested preview</button>
        <button class="focusable" on:click={()=>templateConfirmed=false}>Cancel suggested preview</button>
      {:else}
        <button class="focusable" on:click={()=>templateConfirmed=true}>Preview suggested layout</button>
      {/if}
    {/if}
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
      <button class="focusable" aria-expanded={showImport} on:click={()=>{showImport=!showImport;pendingImport=undefined;}}>Import native profile</button>
      {#if showImport}
        <section aria-label="Native profile import">
          <p>Paste a profile for this exact controller. Import replaces only the unsaved preview. Player reservations are not changed.</p>
          <textarea class="focusable" aria-label="Profile text to import" maxlength="1024" rows="8" bind:value={importText}
            on:input={()=>{pendingImport=undefined;importError="";importMessage="";}}/>
          <button class="focusable" on:click={validateImport}>Validate profile</button>
          {#if pendingImport}
            <p>{pendingImport.buttons.length} button assignments, {pendingImport.axes===undefined?"existing axes retained":pendingImport.axes.length+" axis assignments"}.</p>
            {#if pendingImport.player!==undefined}<p>Suggested player: {pendingImport.player||"unassigned"} (not applied).</p>{/if}
            <button class="focusable" on:click={applyImport}>Replace unsaved preview</button>
            <button class="focusable" on:click={()=>pendingImport=undefined}>Cancel import</button>
          {/if}
          {#if importMessage}<p>{importMessage}</p>{/if}
          {#if importError}<p role="alert">{importError}</p>{/if}
        </section>
      {/if}
      <button class="focusable" aria-expanded={showAxes} on:click={() => showAxes = !showAxes}>Configure native axis profile</button>
      {#if showAxes}
        <section aria-label="Native axis assignments">
          <p>Choose explicit axis roles. Stick assignments use saved compatible calibration or default center; triggers use their full range. Save explicitly to retain assignments.</p>
          <div class="buttons">
            {#each axisRoles as role, index}
              <button class="focusable" aria-pressed={axisRole === index} on:click={() => axisRole = index}>
                {role}{axisBindings.find(b => b.role === index) ? " · " + axisName(axisBindings.find(b => b.role === index).code) : ""}
              </button>
            {/each}
          </div>
          <div class="buttons">
            {#each state.axes as axis}
              <button class="focusable" on:click={() => assignAxis(axis)}>Assign axis {axisName(axis.code)}</button>
            {/each}
            <button class="focusable" on:click={() => { axisBindings = axisBindings.filter(b => b.role !== axisRole); completeExport = ""; axisMessage = "Unsaved axis assignments"; }}>Release selected axis</button>
          </div>
          <button class="focusable" on:click={exportComplete}>Export complete native profile</button>
          {#if axisCompatible}
            <button class="focusable" on:click={() => persistAxes()}>Save axis assignments</button>
            <button class="focusable" on:click={() => persistAxes(true)}>Remove saved axis assignments</button>
          {:else}<p>Axis capabilities changed; reopen before saving.</p>{/if}
          {#if axisMessage}<p>{axisMessage}</p>{/if}
          {#if completeExport}
            <p>Contains the selected controller identity, current mappings, axis calibration and saved logical player reservation. Native games must explicitly apply it.</p>
            <textarea class="focusable" aria-label="Complete native profile" readonly rows="10" value={completeExport} />
          {/if}
        </section>
      {/if}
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
