<script lang="ts">
  import {t,localMessage} from "./localization";
  import type { NativeInput } from "./management";
  import { errorMessage } from "./management";
  import { axisName, type InputSnapshot, type InputAxis } from "./input-state";
  import { axisRoles, assignNativeAxis, exportControllerProfile, hatConflict, mappedControlButtons, type AxisBinding } from "./controller-profile";
  import { calibrationKey, loadCalibrations } from "./calibration";
  import { loadProfiles } from "./profiles";
  import ControllerPreview from "./ControllerPreview.svelte";
  import { axisCapabilitySignature, axisProfileKey, loadAxisProfiles, saveAxisProfile } from "./axis-profiles";
  import { sameInput } from "./controller-identity";
  import { importNativeProfile,importSessionProfile,exportSessionProfile,SESSION_PROFILE_MAX,type ImportedProfile } from "./profile-import";
  import { suggestedMapping } from "./mapping-template";
  import {startGuidedMapping,observeGuidedMapping,advanceGuidedMapping,type GuidedMapping} from "./guided-mapping";
  import { actions, assignButton, buttonSignature, mappingKey, loadMappings, saveMapping, exportButtonProfile,
    type Action, type Binding } from "./button-mapping";
  export let input: NativeInput;
  export let state: InputSnapshot;
  export let alternatives: NativeInput[];
  export let address: string | undefined;
  export let close: () => void;
  export let losses=0;
  const signature = buttonSignature(state);
  const initialInput = {...input};
  const initialAxes = axisCapabilitySignature(state);
  const key = mappingKey(input, address, state, alternatives);
  const axisKey = axisProfileKey(input,address,state,alternatives);
  let selected: Action = "South";
  let bindings: Binding[] = [];
  let message = "";
  let error = "";
  let exported = "";
  let completeExport = "";
  let sessionExport = "";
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
  let wizard:GuidedMapping|undefined;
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
  $: persistent = !!key && key === mappingKey(input,address,state,alternatives);
  $: compatible = sameInput(initialInput,input) && !!signature && signature === buttonSignature(state);
  $: axisPreviewCompatible = compatible && initialAxes === axisCapabilitySignature(state);
  $: mapped = compatible ? mappedControlButtons(state, bindings, axisPreviewCompatible?axisBindings:[]) : [];
  $: template = compatible ? suggestedMapping(input,state) : undefined;
  $: if(wizard)wizard=observeGuidedMapping(wizard,input,state,losses);
  function startWizard(){
    if(!axisPreviewCompatible)return;
    try{wizard=startGuidedMapping(input,state,losses);error="";}catch(failure){error=errorMessage(failure);}
  }
  function advanceWizard(confirm:boolean){if(wizard)wizard=advanceGuidedMapping(wizard,input,state,losses,confirm);}
  function applyWizard(){
    if(!wizard)return;
    const checked=observeGuidedMapping(wizard,input,state,losses);wizard=checked;
    if(checked.phase!=="complete")return;
    if(hatConflict(checked.bindings,axisBindings)){error="D-pad button and HAT assignments conflict";return;}
    bindings=checked.bindings;wizard=undefined;exported="";completeExport="";message="Unsaved mapping preview";error="";
  }
  // Hide any previous anonymous export after edits or a changed capability schema.
  $: { bindings; axisBindings; axisPreviewCompatible; sessionExport=""; }
  function exportSession(){
    if(!axisPreviewCompatible)return;
    try {sessionExport=exportSessionProfile(input,state,bindings,axisBindings);error="";}
    catch(failure){sessionExport="";error=errorMessage(failure);}
  }
  function applyTemplate(){
    if(!templateConfirmed||!compatible)return;
    const suggestion=suggestedMapping(input,state);
    if(!suggestion)return;
    if(hatConflict(suggestion.buttons,axisPreviewCompatible&&!axisBindings.length?suggestion.axes:axisBindings)){error="D-pad button and HAT assignments conflict";return;}
    bindings=suggestion.buttons;
    // Keep existing calibration and axis choices; fill only an empty
    // axis preview, when its full capability signature is still valid.
    if(axisPreviewCompatible&&!axisBindings.length){
      axisBindings=suggestion.axes;axisMessage="Unsaved axis assignments";
    }
    templateConfirmed=false;exported="";completeExport="";
    message="Template loaded into unsaved preview. Verify each control.";error="";
  }
  function assign(code?: number) {
    if (!compatible) return;
    try {
      const next = assignButton(bindings, selected, code, state.buttons.map(button => button.code));
      if(hatConflict(next,axisBindings))throw Error("D-pad button and HAT assignments conflict");
      bindings=next;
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
    if (!persistent || !compatible) return;
    try {
      const next=remove?[]:bindings;
      const savedAxes=axisKey?loadAxisProfiles(window.localStorage).find(entry=>entry.key===axisKey)?.bindings||[]:[];
      if(hatConflict(next,axisBindings)||hatConflict(next,savedAxes))throw Error("D-pad button and HAT assignments conflict");
      saveMapping(window.localStorage, key, next);
      if (remove) bindings = [];
      exported = "";
      completeExport = "";
      message = remove ? "Saved button mapping removed" : "Button mapping saved"; error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function exportProfile() {
    if (!persistent || !compatible) return;
    try { exported = exportButtonProfile(key, bindings); error = ""; }
    catch (failure) { error = errorMessage(failure); }
  }
  function assignAxis(axis: InputAxis) {
    if (!axisPreviewCompatible) return;
    try {
      const id = persistent ? calibrationKey(input, address, axis.code) : undefined;
      const saved = axisRole < 4 && id ? loadCalibrations(window.localStorage).entries.find(entry => entry.key === id)?.settings : undefined;
      const next=assignNativeAxis(axisBindings, axisRole, axis, saved);
      if(hatConflict(bindings,next))throw Error("D-pad button and HAT assignments conflict");
      axisBindings=next;
      axisMessage = "Unsaved axis assignments";
      completeExport = ""; error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function exportComplete() {
    if (!persistent || !compatible || !axisCompatible || !axisPreviewCompatible) return;
    completeExport = "";
    try {
      const slot = loadProfiles(window.localStorage).entries.find(entry => entry.address === address)?.slot || 0;
      completeExport = exportControllerProfile(key, bindings, axisBindings, slot, state);
      error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function persistAxes(remove = false) {
    if (!persistent || !axisCompatible || !axisPreviewCompatible) return;
    try {
      const next=remove?[]:axisBindings;
      const savedButtons=loadMappings(window.localStorage).find(entry=>entry.key===key)?.bindings||[];
      if(hatConflict(bindings,next)||hatConflict(savedButtons,next))throw Error("D-pad button and HAT assignments conflict");
      saveAxisProfile(window.localStorage,axisKey,next);
      if (remove) axisBindings = [];
      completeExport = "";
      axisMessage = remove ? "Saved axis assignments removed" : "Axis assignments saved";
      error = "";
    } catch (failure) { error = errorMessage(failure); }
  }
  function validateImport() {
    pendingImport=undefined; importError=""; importMessage="";
    if(!axisPreviewCompatible)return;
    try { const next=readImport(); if(hatConflict(next.buttons,next.axes??axisBindings))throw Error("D-pad button and HAT assignments conflict"); pendingImport=next; }
    catch(failure){importError=errorMessage(failure);}
  }
  function readImport():ImportedProfile {
    if(importText.startsWith("WGP-SESSION-1\n"))return importSessionProfile(importText,input,state);
    if(!persistent||!axisCompatible||!key)throw Error("Profile does not match the selected controller");
    return importNativeProfile(importText,key,state);
  }
  function applyImport(){
    if(!pendingImport||!axisPreviewCompatible)return;
    // Validate the current snapshot again; never apply stale capabilities.
    try{
      const next=readImport();
      if(hatConflict(next.buttons,next.axes??axisBindings))throw Error("D-pad button and HAT assignments conflict");
      bindings=next.buttons;
      if(next.axes!==undefined){axisBindings=next.axes;axisMessage="Unsaved axis assignments";showAxes=true;}
      message="Unsaved mapping preview";exported="";completeExport="";
      pendingImport=undefined;
      importMessage=persistent?"Imported into preview. Save button and axis assignments explicitly to persist.":"Imported into session preview only.";
      importError="";
    }catch(failure){pendingImport=undefined;importError=errorMessage(failure);}
  }
</script>
<section class="mapping" aria-label={$t("Button mapping preview")}>
  <h2>{$t("Button mapping preview")}</h2>
  <p>{$t("Choose a logical action, then a physical Linux button. This preview does not remap native games or the operating system.")}</p>
  <button class="focusable" on:click={close}>{$t("Close mapping")}</button>
  {#if !compatible}<p role="alert">{$t("Button capabilities changed. Reopen mapping before editing.")}</p>
  {:else}
    <ControllerPreview {state} {bindings} axes={axisPreviewCompatible?axisBindings:[]} />
    {#if wizard}
      <section aria-label={$t("Guided button mapping")}>
        {#if wizard.phase==="invalid"}<p role="alert">{$t("Guided mapping invalidated by changed input or event loss. Start again.")}</p>
        {:else if wizard.phase==="complete"}
          <p>{$t("Guided mapping complete")}: {wizard.bindings.length} {$t("button assignments")}.</p>
          <button class="focusable" on:click={applyWizard}>{$t("Replace preview with guided mapping")}</button>
        {:else}
          <p>{$t("Action")} {wizard.index+1}/{actions.length}: {$t(actions[wizard.index])}</p>
          {#if wizard.problem==="multiple"}<p>{$t("Multiple or different buttons detected. Release all and try again.")}</p>
          {:else if wizard.problem==="used"}<p>{$t("Button already assigned; choose another control.")}</p>{/if}
          {#if wizard.phase==="release"}<p>{$t("Release all controller buttons.")}</p>
          {:else if wizard.phase==="press"}<p>{$t("Hold the requested button until detected.")}</p>
          {:else}<p>{$t("Detected button")}: {wizard.candidate}. {$t("Release it and confirm the assignment.")}</p>{/if}
          <button class="focusable" disabled={wizard.phase!=="candidate"} on:click={()=>advanceWizard(true)}>{$t("Confirm detected button")}</button>
          <button class="focusable" on:click={()=>advanceWizard(false)}>{$t("Skip this action")}</button>
        {/if}
        <button class="focusable" on:click={()=>wizard=undefined}>{$t("Cancel guided mapping")}</button>
      </section>
    {:else if axisPreviewCompatible}<button class="focusable" on:click={startWizard}>{$t("Start guided button mapping")}</button>{/if}
    {#if template}
      <p>{$t("Suggested layout")}: {template.label}. {$t("Verify physical controls before saving.")}</p>
      {#if templateConfirmed}
        <p>{$t("Replace the current button preview with {0} suggested assignments? Existing axis assignments are retained.").replace("{0}",String(template.buttons.length))}</p>
        <button class="focusable" on:click={applyTemplate}>{$t("Apply suggested preview")}</button>
        <button class="focusable" on:click={()=>templateConfirmed=false}>{$t("Cancel suggested preview")}</button>
      {:else}
        <button class="focusable" on:click={()=>templateConfirmed=true}>{$t("Preview suggested layout")}</button>
      {/if}
    {/if}
    <div class="buttons">
      {#each actions as action}
        <button class="focusable" aria-pressed={selected === action} on:click={() => selected = action}>
          {$t(action)}{bindings.find(binding => binding.action === action) ? " · " + bindings.find(binding => binding.action === action).code : ""}
        </button>
      {/each}
    </div>
    <p>{$t("Assign")} {$t(selected)}:</p>
    <div class="buttons">
      {#each state.buttons as button}
        <button class="focusable" class:pressed={button.pressed} on:click={() => assign(button.code)}>{$t("Map button")} {button.code}</button>
      {/each}
      <button class="focusable" on:click={capture}>{$t("Capture held button")}</button>
      <button class="focusable" on:click={() => assign()}>{$t("Release selected action")}</button>
    </div>
    <div class="buttons" aria-label={$t("Mapped actions")}>
      {#each mapped as item}
        <span class:pressed={item.pressed}>{$t(item.action)}: {item.pressed ? "ON" : "off"}</span>
      {/each}
    </div>
    {#if persistent}
      <button class="focusable" on:click={() => save()}>{$t("Save button mapping")}</button>
      <button class="focusable" on:click={() => save(true)}>{$t("Remove saved button mapping")}</button>
      <button class="focusable" on:click={exportProfile}>{$t("Export native button profile")}</button>
    {:else}<p>{$t("Session preview only: no reliable persistent interface identity.")}</p>{/if}
    {#if axisPreviewCompatible}
      <button class="focusable" on:click={exportSession}>{$t("Export session mapping")}</button>
      {#if sessionExport}
        <p>{$t("Contains model and capabilities, not a controller address or player reservation. Select the device explicitly and verify physical controls.")}</p>
        <textarea class="focusable" aria-label={$t("Session mapping")} readonly rows="10" value={sessionExport}/>
      {/if}
      <button class="focusable" aria-expanded={showImport} on:click={()=>{showImport=!showImport;pendingImport=undefined;}}>{$t("Import native profile")}</button>
      {#if showImport}
        <section aria-label={$t("Native profile import")}>
          <p>{$t("Paste a profile for this exact controller. Import replaces only the unsaved preview. Player reservations are not changed.")}</p>
          <textarea class="focusable" aria-label={$t("Profile text to import")} maxlength={SESSION_PROFILE_MAX} rows="8" bind:value={importText}
            on:input={()=>{pendingImport=undefined;importError="";importMessage="";}}/>
          <button class="focusable" on:click={validateImport}>{$t("Validate profile")}</button>
          {#if pendingImport}
            <p>{pendingImport.buttons.length} {$t("button assignments")}, {pendingImport.axes===undefined?$t("existing axes retained"):pendingImport.axes.length+" "+$t("axis assignments")}.</p>
            {#if pendingImport.player!==undefined}<p>{$t("Suggested player")}: {pendingImport.player||$t("unassigned")} ({$t("not applied")}).</p>{/if}
            <button class="focusable" on:click={applyImport}>{$t("Replace unsaved preview")}</button>
            <button class="focusable" on:click={()=>pendingImport=undefined}>{$t("Cancel import")}</button>
          {/if}
          {#if importMessage}<p>{$localMessage(importMessage)}</p>{/if}
          {#if importError}<p role="alert">{$localMessage(importError)}</p>{/if}
        </section>
      {/if}
    {/if}
      <button class="focusable" aria-expanded={showAxes} on:click={() => showAxes = !showAxes}>{$t("Configure native axis profile")}</button>
      {#if showAxes}
        <section aria-label={$t("Native axis assignments")}>
          <p>{$t("Choose explicit axis roles. Stick assignments use saved compatible calibration or default center; triggers use their full range. Save explicitly to retain assignments.")}</p>
          <p>{$t("D-pad axes require digital HAT controls. Release conflicting button assignments before saving.")}</p>
          {#if axisPreviewCompatible}
          <div class="buttons">
            {#each axisRoles as role, index}
              <button class="focusable" aria-pressed={axisRole === index} on:click={() => axisRole = index}>
                {$t(role)}{axisBindings.find(b => b.role === index) ? " · " + axisName(axisBindings.find(b => b.role === index).code) : ""}
              </button>
            {/each}
          </div>
          <div class="buttons">
            {#each state.axes as axis}
              <button class="focusable" on:click={() => assignAxis(axis)}>{$t("Assign axis")} {axisName(axis.code)}</button>
            {/each}
            <button class="focusable" on:click={() => { axisBindings = axisBindings.filter(b => b.role !== axisRole); completeExport = ""; axisMessage = "Unsaved axis assignments"; }}>{$t("Release selected axis")}</button>
          </div>
          {:else}<p>{$t("Axis capabilities changed; reopen before saving.")}</p>{/if}
          {#if persistent && axisCompatible && axisPreviewCompatible}
            <button class="focusable" on:click={exportComplete}>{$t("Export complete native profile")}</button>
            <button class="focusable" on:click={() => persistAxes()}>{$t("Save axis assignments")}</button>
            <button class="focusable" on:click={() => persistAxes(true)}>{$t("Remove saved axis assignments")}</button>
          {/if}
          {#if axisMessage}<p>{$localMessage(axisMessage)}</p>{/if}
          {#if persistent && axisCompatible && completeExport}
            <p>{$t("Contains the selected controller identity, current mappings, axis calibration and saved logical player reservation. Native games must explicitly apply it.")}</p>
            <textarea class="focusable" aria-label={$t("Complete native profile")} readonly rows="10" value={completeExport} />
          {/if}
        </section>
      {/if}
      {#if persistent && exported}
        <p>{$t("Copy this profile to a file for a compatible native client. It contains the reported controller address; share only with intended recipients. This does not install a mapping.")}</p>
        <textarea class="focusable" aria-label={$t("Native button profile")} readonly rows="6" value={exported} />
      {/if}
    {#if message}<p>{$localMessage(message)}</p>{/if}
    {#if error}<p role="alert">{$localMessage(error)}</p>{/if}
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
