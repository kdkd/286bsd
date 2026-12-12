import { randomBytes } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { createConnection } from 'node:net';
import { telnet } from './telnet.mjs';

function setting(name, fallback, minimum, maximum) {
  const value = Number(process.env[name] ?? fallback);
  if (!Number.isInteger(value) || value < minimum || value > maximum) {
    throw new Error(`${name} must be an integer from ${minimum} to ${maximum}`);
  }
  return value;
}

const webPort = setting('WEB_PORT', 7681, 1, 65535);
const origin = new URL(process.env.WEB_ORIGIN ?? `http://127.0.0.1:${webPort}`);
if (origin.href !== origin.origin + '/' || !['http:', 'https:'].includes(origin.protocol)) {
  throw new Error('WEB_ORIGIN must be an HTTP or HTTPS origin');
}
const target = {
  host: process.env.TELNET_HOST || '127.0.0.1',
  port: setting('TELNET_PORT', 2323, 1, 65535),
};
const limit = setting('WEB_SESSIONS', 3, 1, 7);
const idle = setting('WEB_IDLE_SECONDS', 300, 30, 3600) * 1000;
const bufferLimit = 32 * 1024;
const maxMessage = 4096;
const assets = new Map([
  ['/', ['public/index.html', 'text/html']],
  ['/style.css', ['public/style.css', 'text/css']],
  ['/client.mjs', ['public/client.mjs', 'text/javascript']],
  ['/xterm.css', ['node_modules/@xterm/xterm/css/xterm.css', 'text/css']],
  ['/xterm.js', ['node_modules/@xterm/xterm/lib/xterm.js', 'text/javascript']],
  ['/fit.js', ['node_modules/@xterm/addon-fit/lib/addon-fit.js', 'text/javascript']],
].map(([route, [file, type]]) => [route, { type, bytes: readFileSync(new URL(file, import.meta.url)) }]));

const sessions = new Map();

const server = createServer({ requestTimeout: 15000 }, (request, response) => {
  if (request.method === 'POST' && ['/terminal', '/input'].includes(request.url)) {
    if (request.headers.host !== origin.host || request.headers.origin !== origin.origin) {
      response.writeHead(403).end();
    } else if (request.url === '/terminal') startSession(response);
    else readInput(request, response);
    return;
  }
  const asset = assets.get(request.url);
  if (request.headers.host !== origin.host || !asset || !['GET', 'HEAD'].includes(request.method)) {
    response.writeHead(404).end();
    return;
  }
  response.writeHead(200, {
    'Content-Type': asset.type + '; charset=utf-8',
    'Content-Length': asset.bytes.length,
    'Content-Security-Policy': "default-src 'self'; style-src 'self' 'unsafe-inline'; " +
      "connect-src 'self'; frame-ancestors 'none'; base-uri 'none'",
    'X-Content-Type-Options': 'nosniff',
  });
  response.end(request.method === 'HEAD' ? undefined : asset.bytes);
});

function startSession(response) {
  if (sessions.size >= limit) {
    response.writeHead(503).end('All demo sessions are in use');
    return;
  }

  const id = randomBytes(16).toString('hex');
  const connection = createConnection(target);
  const protocol = telnet((bytes) => {
    if (connection.writableLength + bytes.length > bufferLimit) {
      response.destroy();
    } else connection.write(bytes);
  });
  const timer = setTimeout(() => response.end(), idle);
  sessions.set(id, { protocol, timer });
  response.on('close', () => {
    sessions.delete(id);
    clearTimeout(timer);
    connection.destroy();
  });
  connection.setTimeout(5000, () => {
    response.writeHead(504).end('286BSD did not answer');
    connection.destroy();
  });
  connection.once('connect', () => {
    connection.setTimeout(0);
    response.writeHead(200, {
      'Content-Type': 'application/octet-stream',
      'Cache-Control': 'no-store',
      'X-Terminal-Session': id,
    });
    response.flushHeaders();
  });
  connection.on('error', () => {
    if (!response.headersSent) response.writeHead(502).end('Cannot connect to 286BSD');
    else response.destroy();
  });
  connection.on('close', () => response.end());
  connection.on('data', (bytes) => {
    const output = protocol.receive(bytes);
    if (!output.length || response.writableEnded) return;
    if (response.writableLength > bufferLimit) response.destroy();
    else response.write(output);
  });
}

function readInput(request, response) {
  const id = request.headers['x-terminal-session'];
  const session = sessions.get(id);
  const declared = Number(request.headers['content-length'] ?? 0);
  if (!session) {
    response.writeHead(404).end();
    return;
  }
  if (!Number.isInteger(declared) || declared < 0 || declared > maxMessage) {
    response.writeHead(413, { Connection: 'close' }).end();
    return;
  }
  const size = /^(\d{1,3}) (\d{1,3})$/.exec(request.headers['x-terminal-size'] ?? '');
  const chunks = [];
  let length = 0;
  request.on('data', (chunk) => {
    if (response.writableEnded) return;
    length += chunk.length;
    if (length > maxMessage) response.writeHead(413, { Connection: 'close' }).end();
    else chunks.push(chunk);
  });
  request.on('end', () => {
    if (response.writableEnded) return;
    if (!sessions.has(id)) {
      response.writeHead(404).end();
      return;
    }
    if (size && Number(size[1]) > 0 && Number(size[2]) > 0) {
      session.protocol.resize(Number(size[1]), Number(size[2]));
    }
    if (length) {
      session.timer.refresh();
      session.protocol.input(Buffer.concat(chunks, length));
    }
    response.writeHead(204).end();
  });
}

server.listen(webPort, '127.0.0.1', () => {
  console.log(`286BSD console listening on 127.0.0.1:${webPort} for ${origin.origin}`);
});
