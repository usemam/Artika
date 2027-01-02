import { createServer, type Server } from 'node:http';
import type { AddressInfo } from 'node:net';

interface FakeRoom { fanOn: boolean; speed: number; lightOn: boolean }

/**
 * Behaves like the firmware: one waiting command that the next one replaces, sent a moment later by
 * the main loop, and power buttons that toggle.
 */
export class FakeBoard {
  readonly rooms: FakeRoom[] = [0, 1].map(() => ({ fanOn: false, speed: 0, lightOn: false }));
  /** Every button that really went out, such as "0 fan" or "1 speed 1". */
  readonly sent: string[] = [];
  refuse = false;
  /** Number of coming requests that get no answer. A lost POST still reaches the board if `lateRuns`. */
  lose = 0;
  lateRuns = false;
  private pending: (() => void) | undefined;
  private readonly server: Server;
  private readonly loop = setInterval(() => { this.pending?.(); this.pending = undefined; }, 20);

  constructor() {
    this.server = createServer(async (request, response) => {
      let text = '';
      for await (const chunk of request) text += chunk;
      const url = new URL(request.url!, 'http://board');
      const lost = this.lose > 0;
      if (lost) this.lose--;
      if (lost && !this.lateRuns) return;
      const answer = (code: number, body: object) => {
        if (lost) return;
        response.writeHead(code, { 'Content-Type': 'application/json' }).end(JSON.stringify(body));
      };
      if (url.pathname === '/api/status') {
        const room = this.rooms[Number(url.searchParams.get('device'))]!;
        answer(200, {
          fan: { power: room.fanOn ? 'on' : 'off', speed: room.speed },
          light: { power: room.lightOn ? 'on' : 'off' },
        });
        return;
      }
      if (this.refuse) return answer(503, { message: 'Command not learned yet.' });
      const { device, action, value } = JSON.parse(text);
      const room = this.rooms[device]!;
      const key = url.pathname === '/api/fan' ? 'fanOn' : 'lightOn';
      if (action === 'speed') {
        this.pending = () => { room.speed = value; room.fanOn = true; this.sent.push(`${device} speed ${value}`); };
      } else if (room[key] !== (action === 'on')) {
        this.pending = () => { room[key] = !room[key]; this.sent.push(`${device} ${key === 'fanOn' ? 'fan' : 'light'}`); };
      }
      answer(200, {});
    });
  }

  async start(port = 0): Promise<string> {
    await new Promise<void>((resolve) => this.server.listen(port, '127.0.0.1', resolve));
    return `http://127.0.0.1:${(this.server.address() as AddressInfo).port}`;
  }

  stop(): void {
    clearInterval(this.loop);
    this.server.close();
    this.server.closeAllConnections();
  }
}
