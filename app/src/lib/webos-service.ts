import '@procot/webostv'
import { Observable, firstValueFrom, timeout } from 'rxjs';
import type { LunaTransport } from './management';

/**
 * Helper class to call a webos service throug LUNA
 */
export class WebOSService implements LunaTransport {
  constructor(
    public readonly serviceName: string
  ) {}

  public request<Data>(method: string, parameters?: Record<string, unknown>): Promise<Data> {
    return firstValueFrom(this.call<Data>(method, parameters, false).pipe(timeout({ first: 15000 })));
  }

  public subscription<Data>(method: string, parameters?: Record<string, unknown>): Observable<Data> {
    return this.call<Data>(method, parameters, true);
  }

  private call<Data>(method: string, parameters: Record<string, unknown> = {}, subscribe: boolean): Observable<Data> {
    return new Observable((subscriber) => {
      const original = webOS.service.request(`luna://${this.serviceName}`, {
        method,
        parameters,
        subscribe,
        resubscribe: false,
        onSuccess: (success) => {
          subscriber.next(success as unknown as Data)
          if (!subscribe) subscriber.complete()
        },
        onFailure: (error) => {
          subscriber.error(error)
        }
      })

      subscriber.add(() => {
        original?.cancel()
      })
    })
  }
}
