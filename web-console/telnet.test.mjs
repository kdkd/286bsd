import assert from 'node:assert/strict';
import { test } from 'node:test';
import { telnet } from './telnet.mjs';

test('announces xterm after a negotiated and fragmented terminal-type request', () => {
  const sent = [];
  const client = telnet(bytes => sent.push([...bytes]));
  const request = [255, 250, 24, 1, 255, 240];
  for (const byte of request) assert.equal(client.receive(Buffer.of(byte)).length, 0);
  assert.deepEqual(sent, []);

  client.receive(Buffer.of(255, 253));
  client.receive(Buffer.of(24));
  assert.deepEqual(sent.shift(), [255, 251, 24]);
  for (const byte of request) assert.equal(client.receive(Buffer.of(byte)).length, 0);
  assert.deepEqual(sent.shift(), [255, 250, 24, 0, 120, 116, 101, 114, 109, 255, 240]);

  const invalid = Buffer.from([255, 250, 24, 1, 255, 255, 255, 240, 65]);
  assert.deepEqual(client.receive(invalid), Buffer.of(65));
  assert.deepEqual(sent, []);
  client.receive(Buffer.of(255, 254, 24));
  client.receive(Buffer.from(request));
  assert.deepEqual(sent, [[255, 252, 24]]);
});
