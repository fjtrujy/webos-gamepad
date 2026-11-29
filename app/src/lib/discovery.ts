// One process-local owner. Serialize start/stop so a closing wizard cannot
// cancel a later wizard's search. Never stop discovery we did not start.
export class DiscoveryCoordinator {
  private queue: Promise<void> = Promise.resolve();
  private owner: object | undefined;
  private cleanupNeeded = false;
  constructor(private readonly io: { startDiscovery(): Promise<void>; stopDiscovery(): Promise<void> }) {}

  private serialize(operation: () => Promise<void>): Promise<void> {
    const pending = this.queue.then(operation);
    this.queue = pending.catch(() => {});
    return pending;
  }

  acquire(owner: object): Promise<void> {
    return this.serialize(async () => {
      // Only a new explicit search can retry cleanup of our own failed stop.
      if (this.cleanupNeeded) {
        await this.io.stopDiscovery();
        this.owner = undefined;
        this.cleanupNeeded = false;
      }
      if (this.owner === owner) return;
      if (this.owner) throw new Error("Discovery is already owned by another search");
      await this.io.startDiscovery();
      this.owner = owner;
    });
  }

  release(owner: object): Promise<void> {
    return this.serialize(async () => {
      if (this.owner !== owner) return;
      try {
        await this.io.stopDiscovery();
        this.owner = undefined;
        this.cleanupNeeded = false;
      } catch (failure) {
        this.cleanupNeeded = true;
        throw failure;
      }
    });
  }
}
