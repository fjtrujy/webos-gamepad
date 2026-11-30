type Direction = "left" | "right" | "up" | "down";
export interface Rectangle { left:number; right:number; top:number; bottom:number; }

// Prefer candidates whose cross-axis ranges overlap. Then score the
// forward distance and lateral displacement, with stable DOM-order ties.
export function directionalIndex(origin: Rectangle, candidates: Rectangle[], direction: Direction): number {
  const horizontal = direction === "left" || direction === "right";
  const sign = direction === "left" || direction === "up" ? -1 : 1;
  const center = (r:Rectangle, x:boolean) => x ? (r.left+r.right)/2 : (r.top+r.bottom)/2;
  let best=-1, score=Infinity;
  candidates.forEach((r,i)=>{
    const forward=sign*(center(r,horizontal)-center(origin,horizontal));
    if(forward<=0.5)return;
    const side=Math.abs(center(r,!horizontal)-center(origin,!horizontal));
    const overlap=horizontal ? Math.min(r.bottom,origin.bottom)-Math.max(r.top,origin.top) :
      Math.min(r.right,origin.right)-Math.max(r.left,origin.left);
    const cost=forward+side*2+(overlap>0?0:10000);
    if(cost<score){score=cost;best=i;}
  });
  return best;
}

function present(element: HTMLElement): boolean {
  return document.documentElement.contains(element) && !element.hasAttribute("disabled") &&
    !element.closest("[hidden],[aria-hidden=true]") &&
    element.getClientRects().length > 0 && getComputedStyle(element).visibility !== "hidden";
}
function eligible(element:HTMLElement):boolean {
  return present(element) && element.getAttribute("aria-disabled") !== "true";
}
function editable(element:HTMLElement) {
  return element.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(element.tagName);
}

// Ignore rapidly changing labels, meter fills and SVG controller
// indicators. Focusable controls and ancestor visibility/class changes
// still trigger recovery, including removal of a focused subtree.
function containsControls(node:Node):boolean {
  return node instanceof HTMLElement && (node.classList.contains("focusable") ||
    node.classList.contains("focusableArea") || !!node.querySelector(".focusable,.focusableArea"));
}
function relevantMutation(record:MutationRecord):boolean {
  if(record.type==="childList")
    return Array.from(record.addedNodes).some(containsControls) || Array.from(record.removedNodes).some(containsControls);
  if(!(record.target instanceof HTMLElement))return false;
  if(record.attributeName==="class" && /(^|\s)focusable(?:Area)?(\s|$)/.test(record.oldValue||""))return true;
  return containsControls(record.target);
}

export class RemoteNavigation {
  private root:HTMLElement|undefined;
  private readonly observer:MutationObserver;
  private queued=false;
  private alive=true;
  private last:HTMLElement|undefined;
  constructor(private readonly resolveRoot:()=>HTMLElement|undefined) {
    this.observer=new MutationObserver(records=>{if(records.some(relevantMutation))this.schedule();});
    this.observer.observe(document.getElementById("app") || document.body,{
      subtree:true,childList:true,attributes:true,attributeOldValue:true,attributeFilter:["class","disabled","aria-disabled","hidden","aria-hidden"]
    });
    document.addEventListener("keydown",this.keydown,true);
    document.addEventListener("focusin",this.focusin);
    document.addEventListener("visibilitychange",this.schedule);
    this.schedule();
  }
  private items():HTMLElement[] {
    return this.root ? Array.from(this.root.querySelectorAll<HTMLElement>(".focusable")).filter(eligible) : [];
  }
  private focus(element:HTMLElement) {
    if(!this.root?.contains(element)||!eligible(element))return;
    if(element.tabIndex<0)element.tabIndex=0;
    element.focus();
  }
  refresh(preferred?:HTMLElement) {
    if(!this.alive||document.hidden)return;
    const root=this.resolveRoot();
    if(root!==this.root){this.root=root;this.last=undefined;}
    const items=this.items();
    for(const item of items)if(item.tabIndex<0)item.tabIndex=0;
    if(preferred&&items.includes(preferred)){this.focus(preferred);return;}
    const active=document.activeElement;
    // Keep an already focused aria-disabled control during async work.
    // Moving focus out of a device card would close its active menu.
    if(active instanceof HTMLElement && this.root?.contains(active) &&
       active.classList.contains("focusable") && present(active))return;
    if(this.last&&items.includes(this.last))this.focus(this.last);
    else if(items.length)this.focus(items[0]);
  }
  private schedule=()=>{
    if(this.queued||!this.alive)return;
    this.queued=true;
    Promise.resolve().then(()=>{this.queued=false;this.refresh();});
  };
  private focusin=(e:FocusEvent)=>{
    if(document.hidden)return;
    const target=e.target;
    if(target instanceof HTMLElement&&this.root?.contains(target)&&present(target))this.last=target;
    else this.schedule();
  };
  private keydown=(e:KeyboardEvent)=>{
    if(e.defaultPrevented||document.hidden||e.altKey||e.ctrlKey||e.metaKey)return;
    this.refresh();
    const current=document.activeElement;
    if(!(current instanceof HTMLElement)||!this.root?.contains(current))return;
    const items=this.items(), index=items.indexOf(current);
    if(e.key==="Tab"||e.keyCode===9){
      if(!items.length)return;
      e.preventDefault();
      this.focus(items[index<0?0:(index+(e.shiftKey?-1:1)+items.length)%items.length]);
      return;
    }
    // Text fields keep native caret movement, selection and Enter.
    // Tab remains the escape from an editable field to remote controls.
    if(editable(current))return;
    if((e.key==="Enter"||e.keyCode===13)&&current.classList.contains("focusable")&&current.getAttribute("role")==="group"){
      e.preventDefault();
      if(!e.repeat&&eligible(current))current.click();
      return;
    }
    if ((e.key==="Enter"||e.keyCode===13) && e.repeat) {
      e.preventDefault(); return;
    }
    const direction:Direction|undefined=({ArrowLeft:"left",ArrowRight:"right",ArrowUp:"up",ArrowDown:"down"} as Record<string,Direction>)[e.key] ||
      ({37:"left",38:"up",39:"right",40:"down"} as Record<number,Direction>)[e.keyCode];
    if(!direction||!current.classList.contains("focusable"))return;
    e.preventDefault();
    const others=items.filter(item=>item!==current);
    const next=directionalIndex(current.getBoundingClientRect(),others.map(item=>item.getBoundingClientRect()),direction);
    if(next>=0)this.focus(others[next]);
  };
  destroy(){
    this.alive=false;this.observer.disconnect();
    document.removeEventListener("keydown",this.keydown,true);
    document.removeEventListener("focusin",this.focusin);
    document.removeEventListener("visibilitychange",this.schedule);
  }
}
