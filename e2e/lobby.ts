// The lobby on this computer, as Cloudflare would run it: one for each test, so that
// players of different tests never meet.
import { type ChildProcess, spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtemp, rm } from 'node:fs/promises';
import { createServer } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const config = join(__dirname, '../cloudflare/lobby/wrangler.jsonc');
const wrangler = join(__dirname, '../node_modules/wrangler/bin/wrangler.js');

export class Lobby {
  #worker?: ChildProcess;
  #storage = '';
  #said = '';
  port = 0;

  get address() {
    return `ws://127.0.0.1:${this.port}/lobby`;
  }

  async start() {
    if (this.port === 0) {
      const server = createServer().listen(0, '127.0.0.1');
      await once(server, 'listening');
      this.port = (server.address() as { port: number }).port;
      server.close();
      this.#storage = await mkdtemp(join(tmpdir(), 'carcade-lobby-'));
    }
    const args = ['dev', '-c', config, '--local', '--ip', '127.0.0.1', '--port', `${this.port}`, '--inspector-port', '0'];
    args.push('--persist-to', this.#storage, '--var', 'LOCAL:1');
    this.#worker = spawn(process.execPath, [wrangler, ...args], { env: { ...process.env, CI: '1' } });
    for (const stream of [this.#worker.stdout!, this.#worker.stderr!]) stream.on('data', (chunk) => (this.#said += chunk));
    for (let i = 0; i < 160; i++) {
      if (await fetch(`http://127.0.0.1:${this.port}/health`).then((r) => r.ok, () => false)) return;
      await new Promise((resolve) => setTimeout(resolve, 250));
    }
    throw new Error(`the lobby did not start:\n${this.#said}`);
  }

  async stop() {
    const worker = this.#worker;
    if (!worker || worker.exitCode !== null) return;
    worker.kill('SIGTERM');
    await once(worker, 'exit');
  }

  async close() {
    await this.stop();
    if (this.#storage) await rm(this.#storage, { recursive: true, force: true, maxRetries: 5 });
  }
}
