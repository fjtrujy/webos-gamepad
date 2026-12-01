<script lang="ts">
  import {t,localMessage} from "./localization";
  import { onMount, onDestroy } from "svelte";
  import { closeModal } from "svelte-modals";
  import { manager } from "./backend";
  import { candidates, initialPositions, assignPosition, readPositions, capturePositions, sameInput, type TestPosition, type TestReading } from "./multiplayer-test";
  import { mappingKey, loadMappings } from "./button-mapping";
  import { axisProfileKey, loadAxisProfiles } from "./axis-profiles";
  import { profileAddress, type Profiles } from "./profiles";
  import { errorMessage, type NativeInput, type CaptureSelection } from "./management";
  import { axisName, axisPercent,stateChanged } from "./input-state";
  import {sameNativeInventory} from "./controller-identity";
  import ControllerPreview from "./ControllerPreview.svelte";
  import {initialCapturePoll,updateCapturePoll} from "./capture-poll";
  export let profiles: Profiles;
  let positions: TestPosition[] = [1,2,3,4].map(slot=>({slot}));
  let available = candidates([]);
  let inventory:NativeInput[]=[];
  let readings: TestReading[] = [];
  let selected = 1;
  let error = "";
  let alive = false, running = false, initialized = false;
  let generation = 0, first = 0;
  let simultaneous=false;
  let persistent=false,streamFailed=false;
  let session:{token:string;slots:number[]}|undefined;
  let poll=initialCapturePoll();
  let timer: ReturnType<typeof setTimeout>;
  let mappings: ReturnType<typeof loadMappings> = [];
  let axisMappings: ReturnType<typeof loadAxisProfiles> = [];
  function choose(input?: NativeInput) {
    if(persistent)return;
    const controller = input && available.find(c=>sameInput(c.native[0],input));
    if (input && !controller) return;
    try {
      positions = assignPosition(positions,selected,controller);
      readings = readings.filter(r=>r.slot!==selected);
      generation++; error = ""; clearTimeout(timer);
      void sweep();
    } catch (failure) { error = errorMessage(failure); }
  }
  function changeMode(){
    if(persistent)return;
    simultaneous=!simultaneous;generation++;readings=[];error="";clearTimeout(timer);void sweep();
  }
  function changePersistent(){
    persistent=!persistent;streamFailed=false;generation++;readings=[];poll=initialCapturePoll();error="";clearTimeout(timer);void sweep();
  }
  async function stopSession(){
    const old=session;session=undefined;
    if(old)try{await manager.stopCapture(old.token);}catch(_){/* broker lease expires without renewals */}
  }
  async function sweep() {
    if (running) return;
    running = true;
    const token = generation;
    const active = () => alive && token === generation && !document.hidden;
    try {
      if(!persistent||!active())await stopSession();
      if(!active())return;
      if(persistent){
        if(streamFailed)return;
        if(!session){
          const inputs=await manager.listNativeInputs();if(!active())return;
          inventory=inputs;available=candidates(inputs);
          const players:CaptureSelection[]=[];
          for(const p of positions)if(p.input)players.push({slot:p.slot,input:p.input});
          if(!players.length||players.some(p=>!available.some(c=>sameInput(c.native[0],p.input))))throw Error("Invalid capture selection");
          const id=await manager.startCapture(players);
          session={token:id,slots:players.map(p=>p.slot)};poll=initialCapturePoll();
          if(!active())return;
        }
        const rows=await manager.readCapture(session.token,session.slots);
        if(active()){poll=updateCapturePoll(poll,rows);if(readings!==poll.readings)readings=poll.readings;}
        return;
      }
      const inputs = await manager.listNativeInputs();
      if (!active()) return;
      if(!sameNativeInventory(inventory,inputs)){
        inventory=inputs;
        available=candidates(inputs);
      }
      if (!initialized) { positions = initialPositions(inputs,profiles); initialized = true; }
      const retained=readings.filter(r => positions.some(p => p.slot === r.slot && p.input &&
        available.some(c => sameInput(c.native[0],p.input))));
      if(retained.length!==readings.length)readings=retained;
      // Reuse the current inventory for this sweep; each native sample
      // independently verifies the exact live kernel selection.
      const publish=(r:TestReading)=>{
          const old=readings.find(item=>item.slot===r.slot);
          if(!simultaneous && old && old.error===r.error &&
            (old.state&&r.state?!stateChanged(old.state,r.state):!old.state&&!r.state))return;
          readings=[...readings.filter(item=>item.slot!==r.slot),r];
      };
      if(simultaneous)await capturePositions(positions,inputs,p=>manager.captureInputs(p),active,publish);
      else await readPositions(positions,first,{listNativeInputs:async()=>inputs,sampleInput:i=>manager.sampleInput(i)},active,publish);
      if (active()) first = (first+1)%4;
    } catch (failure) {
      if (active()) { readings=[]; error=errorMessage(failure); if(persistent){streamFailed=true;await stopSession();}else{available=[];inventory=[];} }
    } finally {
      if(!active()||!persistent)await stopSession();
      running=false;
      if (alive && !document.hidden && !(persistent&&streamFailed)) timer=setTimeout(sweep,token===generation?(persistent?poll.delay:simultaneous?100:350):0);
    }
  }
  function bindings(position: TestPosition, reading: TestReading) {
    const c=available.find(c=>position.input && sameInput(c.native[0],position.input));
    if (!c || !reading.state) return {buttons:[],axes:[]};
    const address=profileAddress(c);
    const key=mappingKey(c.native[0],address,reading.state,c.native);
    const axisKey=axisProfileKey(c.native[0],address,reading.state,c.native);
    return {buttons:mappings.find(m=>m.key===key)?.bindings||[],axes:axisMappings.find(m=>m.key===axisKey)?.bindings||[]};
  }
  function visibility() {
    generation++; clearTimeout(timer); readings=[]; available=[]; inventory=[];
    if(document.hidden){persistent=false;streamFailed=false;}
    void sweep();
  }
  onMount(()=>{
    alive=true;
    try { mappings=loadMappings(window.localStorage); axisMappings=loadAxisProfiles(window.localStorage); }
    catch(failure){error="Stored mappings unavailable: "+errorMessage(failure);}
    document.addEventListener("visibilitychange",visibility); void sweep();
  });
  onDestroy(()=>{alive=false;persistent=false;generation++;clearTimeout(timer);document.removeEventListener("visibilitychange",visibility);void sweep();});
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
</script>
<section class="multi focusableArea" aria-label={$t("Four-player input tester")}>
  <h1>{$t("Four-player input tester")}</h1>
  <p>{$t("Independent temporary test positions. Saved reservations are loaded when available; explicit changes here do not modify them.")}</p>
  <button class="focusable" on:click={()=>closeModal()}>{$t("Back to devices")}</button>
  <button class="focusable" disabled={persistent} aria-pressed={simultaneous} on:click={changeMode}>{$t(simultaneous?"Use sequential snapshots":"Use simultaneous event windows")}</button>
  <button class="focusable" disabled={!persistent&&!positions.some(p=>p.input)} aria-pressed={persistent} on:click={changePersistent}>{$t(persistent?"Stop persistent capture":"Start persistent capture")}</button>
  {#if persistent}<p>{$t("Persistent capture keeps readers open between requests. Counters accumulate until stopped; loss may make them incomplete.")}</p>
  {:else if simultaneous}<p>{$t("All assigned readers stay open for each 500 ms capture. Gaps between windows are not monitored; loss may make counts incomplete.")}</p>
  {:else}<p>{$t("Samples are sequential, not simultaneous event capture.")}</p>{/if}
  {#if error}<p role="alert">{error}</p>{/if}
  <div class="slots">
    {#each positions as position (position.slot)}
      {@const reading=readings.find(r=>r.slot===position.slot)}
      <section class="slot" aria-label={$t("Test player")+" "+position.slot}>
        <button class="focusable" aria-pressed={selected===position.slot} on:click={()=>selected=position.slot}>{$t("Select test player")} {position.slot}</button>
        <h2>{position.name||$t("Unassigned")}</h2>
        {#if reading?.state}
          {@const mapped=bindings(position,reading)}
          <p>{$t("Input readable")}</p>
          <ControllerPreview state={reading.state} bindings={mapped.buttons} axes={mapped.axes}/>
          <div class="raw">
            {#each reading.state.buttons as button}
              <span class:pressed={button.pressed}>{$t("Button")} {button.code}: {button.pressed?"ON":"off"}</span>
            {/each}
            {#each reading.state.axes as axis}
              <span>{axisName(axis.code)}: {axisPercent(axis)}%</span>
            {/each}
          </div>
        {:else if reading?.error}<p>{$localMessage(reading.error)}</p>
        {:else if position.input}<p>{$t("Awaiting fresh input")}</p>
        {:else}<p>{$t("No controller assigned")}</p>{/if}
        {#if reading?.capture}
          <p>{$t("Frames")}: {reading.capture.frames} · {$t("Button transitions")}: {reading.capture.buttonTransitions} · {$t("Dropped markers")}: {reading.capture.lost}</p>
          {#if reading.capture.lost||reading.capture.saturated}<p>{$t("Event loss detected; transition counts may be incomplete.")}</p>{/if}
        {/if}
      </section>
    {/each}
  </div>
  <h2>{$t("Assign test player")} {selected}</h2>
  <button class="focusable" disabled={persistent} on:click={()=>choose()}>{$t("Release test position")}</button>
  {#each available as controller (controller.id)}
    <button class="focusable" disabled={persistent} on:click={()=>choose(controller.native[0])}>{$t("Use")} {controller.name} · {controller.native[0].event}</button>
  {/each}
</section>
<svelte:window on:keydown={back}/>
<style>
  .multi{position:absolute;z-index:99999;top:0;left:0;right:0;bottom:0;padding:3vh 4vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  .slots{display:flex;flex-wrap:wrap;}
  .slot{box-sizing:border-box;flex:1 1 43%;min-width:0;background:#37474f;margin:6px;padding:12px;}
  h2{font-size:1.15em;}
  button{background:#37474f;color:#eee;margin:4px;}
  button[aria-pressed=true]{border-color:#77c8ff;}
  .raw{display:flex;flex-wrap:wrap;}
  .raw span{padding:4px 8px;margin:2px;background:#263238;}
  .raw .pressed{background:#138753;}
</style>
