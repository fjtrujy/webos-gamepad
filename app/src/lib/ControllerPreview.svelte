<script lang="ts">
  import {t,localMessage} from "./localization";
  import type { Action, Binding } from "./button-mapping";
  import { logicalAxisValue, mappedControlButtons, type AxisBinding } from "./controller-profile";
  import type { InputSnapshot } from "./input-state";
  export let state: InputSnapshot;
  export let bindings: Binding[];
  export let axes: AxisBinding[] = [];

  const controls: { action: Action; label: string; x: number; y: number; width: number; height: number }[] = [
    {action:"L1",label:"L1",x:92,y:52,width:104,height:27},
    {action:"R1",label:"R1",x:444,y:52,width:104,height:27},
    {action:"L2",label:"L2",x:92,y:17,width:104,height:27},
    {action:"R2",label:"R2",x:444,y:17,width:104,height:27},
    {action:"Up",label:"↑",x:137,y:104,width:39,height:39},
    {action:"Down",label:"↓",x:137,y:186,width:39,height:39},
    {action:"Left",label:"←",x:96,y:145,width:39,height:39},
    {action:"Right",label:"→",x:178,y:145,width:39,height:39},
    {action:"North",label:"N",x:463,y:104,width:39,height:39},
    {action:"South",label:"S",x:463,y:186,width:39,height:39},
    {action:"West",label:"W",x:422,y:145,width:39,height:39},
    {action:"East",label:"E",x:504,y:145,width:39,height:39},
    {action:"Select",label:"Select",x:248,y:112,width:64,height:28},
    {action:"Start",label:"Start",x:328,y:112,width:64,height:28},
    {action:"L3",label:"L3",x:236,y:285,width:48,height:28},
    {action:"R3",label:"R3",x:356,y:285,width:48,height:28}
  ];
  $: logicalButtons = mappedControlButtons(state, bindings, axes);
  $: values = Array.from({length:6}, (_, i) => logicalAxisValue(state, axes, i));
  $: visualButtons = controls.map(control => {
    const mapped = logicalButtons.find(button => button.action === control.action);
    return {...control, status: !mapped ? "unmapped" : mapped.pressed ? "pressed" : "released"};
  });
  $: sticks = [{x:260,y:225,a:values[0],b:values[1],label:"Left stick"},
    {x:380,y:225,a:values[2],b:values[3],label:"Right stick"}];
  $: triggers = [{x:92,value:values[4],label:"Left analog trigger"},
    {x:444,value:values[5],label:"Right analog trigger"}];
</script>
<figure class="logical">
  <figcaption>{$t("Logical controller preview — explicit mappings only")}</figcaption>
  <svg viewBox="0 0 640 340" role="img" aria-label={$t("Logical controller preview")}>
    <path d="M142 84 Q89 84 78 145 L45 268 Q31 321 75 325 Q102 325 124 297 L182 238 Q198 251 220 257 L420 257 Q442 251 458 238 L516 297 Q538 325 565 325 Q609 321 595 268 L562 145 Q551 84 498 84 Z" fill="#263238" stroke="#90a4ae" stroke-width="2"/>
    {#each visualButtons as button}
      <g data-testid={"logical-button-" + button.action} data-state={button.status}>
        <title>{$t(button.action)}: {$localMessage(button.status)}</title>
        <rect x={button.x} y={button.y} width={button.width} height={button.height} rx="8"
          class:pressed={button.status === "pressed"} class:unmapped={button.status === "unmapped"} class="control"/>
        <text x={button.x + button.width/2} y={button.y + button.height/2 + 5} class:muted={button.status === "unmapped"}>{button.label}</text>
      </g>
    {/each}
    {#each sticks as stick}
      <g data-testid={"logical-" + stick.label.replace(" ","-").toLowerCase()} data-state={stick.a === undefined || stick.b === undefined ? "partial" : "mapped"}>
        <title>{$localMessage(stick.label)}: X {stick.a === undefined ? $t("unmapped") : stick.a.toFixed(2)}, Y {stick.b === undefined ? $t("unmapped") : stick.b.toFixed(2)}</title>
        <circle cx={stick.x} cy={stick.y} r="42" fill="#1e282d" stroke="#90a4ae" stroke-width="2"/>
        <path d={"M"+(stick.x-35)+" "+stick.y+"h70 M"+stick.x+" "+(stick.y-35)+"v70"} stroke="#546e7a" fill="none"/>
        {#if stick.a !== undefined || stick.b !== undefined}
          <circle cx={stick.x + (stick.a || 0)*26} cy={stick.y + (stick.b || 0)*26} r="14" fill="#77c8ff"/>
        {:else}
          <text x={stick.x} y={stick.y+5} class="muted">—</text>
        {/if}
      </g>
    {/each}
    {#each triggers as trigger}
      <g data-testid={"logical-" + trigger.label.replace(/ /g,"-").toLowerCase()} data-state={trigger.value === undefined ? "unmapped" : "mapped"}>
        <title>{$localMessage(trigger.label)}: {trigger.value === undefined ? $t("unmapped") : Math.round(trigger.value*100) + "%"}</title>
        <rect x={trigger.x} y="4" width="104" height="6" rx="3" fill="#546e7a"/>
        {#if trigger.value !== undefined}<rect x={trigger.x} y="4" width={104*trigger.value} height="6" rx="3" fill="#77c8ff"/>{/if}
      </g>
    {/each}
  </svg>
  <p>{$t("Green: pressed · solid: mapped · dashed: unmapped. Stick markers show configured axes; missing axes are not measured.")}</p>
  <p>{logicalButtons.length} {$t("of 16 buttons mapped.")} {values.filter(value => value !== undefined).length} {$t("of 6 axes mapped.")}</p>
</figure>
<style>
  .logical { margin: 12px 0; padding: 12px; background: #1e282d; }
  figcaption { font-weight: bold; }
  svg { width: 100%; max-width: 720px; display: block; margin: auto; }
  text { fill: #f4f6f7; font-size: 15px; text-anchor: middle; }
  .control { fill: #455a64; stroke: #b0bec5; stroke-width: 2; }
  .pressed { fill: #138753; stroke: #b5f5ce; }
  .unmapped { fill: #263238; stroke: #78909c; stroke-dasharray: 4 3; }
  .muted { fill: #aab9bf; }
</style>
