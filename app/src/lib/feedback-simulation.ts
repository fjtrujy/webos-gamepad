// Fixture-only feedback state. No device file, Bluetooth call, or
// production transport is provided. Capability flags are synthetic.
export interface FeedbackFixture {
  id:string;
  name:string;
  playerLeds:boolean;
  rumble:boolean;
}
export interface FeedbackState {
  id:string;
  connected:boolean;
  player:number;
  low:number;
  high:number;
  until:number;
}
const integer=(n:number,min:number,max:number)=>Number.isInteger(n)&&n>=min&&n<=max;

export class FeedbackSimulation {
  private readonly states:FeedbackState[];
  private readonly fixtures:FeedbackFixture[];
  constructor(fixtures:FeedbackFixture[]) {
    if(fixtures.length>4 || new Set(fixtures.map(f=>f.id)).size!==fixtures.length ||
       fixtures.some(f=>!f.id || typeof f.playerLeds!=="boolean" || typeof f.rumble!=="boolean"))
      throw new Error("Invalid feedback fixtures");
    this.fixtures=fixtures.map(f=>({...f}));
    this.states=fixtures.map(f=>({id:f.id,connected:true,player:0,low:0,high:0,until:0}));
  }
  private selected(id:string) {
    const index=this.states.findIndex(s=>s.id===id);
    if(index<0)throw new Error("Unknown feedback fixture");
    return {state:this.states[index],fixture:this.fixtures[index]};
  }
  setPlayer(id:string,player:number) {
    const {state,fixture}=this.selected(id);
    if(!state.connected || !fixture.playerLeds || !integer(player,0,4))
      throw new Error("Player LEDs unavailable or invalid");
    if(player && this.states.some(s=>s.id!==id&&s.player===player))
      throw new Error("Simulated player LED already assigned");
    state.player=player;
  }
  pulse(id:string,low:number,high:number,duration:number,now:number) {
    const {state,fixture}=this.selected(id);
    if(!state.connected || !fixture.rumble || !integer(low,0,100) || !integer(high,0,100) ||
       (!low&&!high) || !integer(duration,100,2000) || !Number.isSafeInteger(now) || now<0 ||
       !Number.isSafeInteger(now+duration))throw new Error("Invalid or unavailable rumble");
    this.tick(now);
    if(state.until)throw new Error("Stop the current pulse first");
    state.low=low;state.high=high;state.until=now+duration;
  }
  stop(id:string) {
    const {state}=this.selected(id);
    state.low=state.high=state.until=0;
  }
  tick(now:number) {
    if(!Number.isSafeInteger(now)||now<0)throw new Error("Invalid simulation clock");
    for(const state of this.states)if(state.until&&now>=state.until)this.stop(state.id);
  }
  setConnected(id:string,connected:boolean) {
    const {state}=this.selected(id);
    state.connected=connected;
    state.player=0;
    this.stop(id);
  }
  reset() {
    for(const state of this.states){state.player=0;this.stop(state.id);}
  }
  snapshot():FeedbackState[] {return this.states.map(s=>({...s}));}
}
