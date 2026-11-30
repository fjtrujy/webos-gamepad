<script lang="ts">
  import {onMount,onDestroy} from "svelte";
  import {closeModal} from "svelte-modals";
  import {FeedbackSimulation,type FeedbackFixture} from "./feedback-simulation";
  import {errorMessage} from "./management";
  const fixtures:FeedbackFixture[]=[
    {id:"fixture-a",name:"Fixture A · LEDs and rumble",playerLeds:true,rumble:true},
    {id:"fixture-b",name:"Fixture B · LEDs and rumble",playerLeds:true,rumble:true},
    {id:"fixture-c",name:"Fixture C · rumble only",playerLeds:false,rumble:true},
    {id:"fixture-d",name:"Fixture D · no feedback",playerLeds:false,rumble:false}
  ];
  const simulation=new FeedbackSimulation(fixtures);
  let states=simulation.snapshot();
  let selected=fixtures[0].id,low=50,high=50,duration=500,error="";
  let timer:ReturnType<typeof setInterval>;
  $: fixture=fixtures.find(f=>f.id===selected);
  $: state=states.find(s=>s.id===selected);
  function now(){return Math.floor(performance.now());}
  function refresh(){simulation.tick(now());states=simulation.snapshot();}
  function execute(operation:()=>void){
    if(document.hidden)return;
    try{operation();error="";}catch(failure){error=errorMessage(failure);}
    refresh();
  }
  function visibility(){if(document.hidden){simulation.reset();states=simulation.snapshot();}}
  onMount(()=>{timer=setInterval(refresh,100);document.addEventListener("visibilitychange",visibility);});
  onDestroy(()=>{clearInterval(timer);simulation.reset();document.removeEventListener("visibilitychange",visibility);});
  function back(e:KeyboardEvent){if(e.key==="Escape"||e.keyCode===461){e.preventDefault();closeModal();}}
</script>
<section class="demo focusableArea" aria-label="Feedback simulation lab">
  <h1>Feedback simulation lab</h1>
  <p>Synthetic capabilities, not real controller support. No hardware commands are sent. Player LEDs and vibration are independent of saved gamepad profiles.</p>
  <button class="focusable" on:click={()=>closeModal()}>Back to devices</button>
  <div class="slots">
    {#each fixtures as f,i}
      {@const s=states[i]}
      <section class="slot" aria-label={f.id}>
        <button class="focusable" aria-pressed={selected===f.id} on:click={()=>{selected=f.id;error="";}}>{f.name}</button>
        <p>{s.connected?"Connected":"Disconnected"}</p>
        {#if f.playerLeds}
          <div class="leds" aria-label={"Simulated player LED: "+(s.player||"off")}>
            {#each [1,2,3,4] as n}<span class:lit={s.player===n}>{n}</span>{/each}
          </div>
        {:else}<p>LED assignment unavailable</p>{/if}
        <p>{!f.rumble?"Rumble unavailable":s.until?"Rumble active: "+s.low+"% / "+s.high+"%":"Rumble off"}</p>
      </section>
    {/each}
  </div>
  <h2>{fixture.name}</h2>
  <button class="focusable" on:click={()=>execute(()=>simulation.setConnected(selected,!state.connected))}>{state.connected?"Simulate unplug":"Simulate reconnect"}</button>
  {#if state.connected && fixture.playerLeds}
    <p>Assign simulated player LED</p>
    {#each [0,1,2,3,4] as player}
      <button class="focusable" aria-pressed={state.player===player} on:click={()=>execute(()=>simulation.setPlayer(selected,player))}>{player?"LED "+player:"LED off"}</button>
    {/each}
  {/if}
  {#if state.connected && fixture.rumble}
    <p>Low motor intensity</p>
    {#each [0,25,50,100] as value}<button class="focusable" aria-pressed={low===value} on:click={()=>low=value}>Low {value}%</button>{/each}
    <p>High motor intensity</p>
    {#each [0,25,50,100] as value}<button class="focusable" aria-pressed={high===value} on:click={()=>high=value}>High {value}%</button>{/each}
    <p>Pulse duration</p>
    {#each [500,1000,2000] as ms}<button class="focusable" aria-pressed={duration===ms} on:click={()=>duration=ms}>{ms} ms</button>{/each}
    <button class="focusable" on:click={()=>execute(()=>simulation.pulse(selected,low,high,duration,now()))}>Start simulated rumble</button>
    <button class="focusable" on:click={()=>execute(()=>simulation.stop(selected))}>Stop simulated rumble</button>
  {/if}
  {#if error}<p role="alert">{error}</p>{/if}
</section>
<svelte:window on:keydown={back}/>
<style>
  .demo{position:absolute;z-index:99999;top:0;left:0;right:0;bottom:0;padding:3vh 4vw;overflow:auto;background:#263238;color:#eee;text-align:left;}
  .slots{display:flex;flex-wrap:wrap;}
  .slot{flex:1 1 43%;padding:12px;margin:6px;background:#37474f;}
  button{background:#37474f;color:#eee;margin:4px;}
  button[aria-pressed=true]{border-color:#77c8ff;}
  .leds{display:flex;}
  .leds span{display:inline-block;margin:4px;padding:8px 12px;background:#263238;border-radius:20px;}
  .leds .lit{background:#138753;color:#fff;}
</style>
