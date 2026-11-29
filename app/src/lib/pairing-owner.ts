// Pairing cancellation is addressed to the device, not to an LS2 request
// ID. Keep old wizard cleanup serialized across wizard instances.
export class PairingOwner {
  private queue: Promise<void> = Promise.resolve();
  private current?: { owner: object; address: string; started: boolean };
  constructor(private readonly io: { cancelPair(address: string): Promise<void> }) {}

  private enqueue(operation: () => Promise<void>): Promise<void> {
    const result = this.queue.then(operation);
    this.queue = result.catch(() => {});
    return result;
  }
  reserve(owner: object, address: string): Promise<void> {
    return this.enqueue(async () => {
      if (this.current) throw new Error("Another pairing session is active");
      this.current = { owner, address, started: false };
    });
  }
  start(owner: object): boolean {
    if (this.current?.owner !== owner || this.current.started) return false;
    this.current.started = true;
    return true;
  }
  finish(owner: object): void {
    if (this.current?.owner === owner) this.current = undefined;
  }
  cancel(owner: object): Promise<void> {
    return this.enqueue(async () => {
      const current = this.current;
      if (!current || current.owner !== owner) return;
      try {
        if (current.started) await this.io.cancelPair(current.address);
      } finally {
        // A failed cancellation is reported, but never sent later by an
        // old wizard. Actual adapter state must be re-observed on retry.
        if (this.current === current) this.current = undefined;
      }
    });
  }
}
