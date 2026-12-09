import assert from 'node:assert/strict';

function response(bytes, status, size, type) {
  const headerEnd = bytes.indexOf('\r\n\r\n');
  assert.ok(headerEnd >= 0, bytes.subarray(0, 160).toString());
  const header = bytes.subarray(0, headerEnd).toString('ascii');
  assert.ok(header.startsWith(`HTTP/1.0 ${status} `), header);
  assert.ok(header.includes(`\r\nContent-Length: ${size}\r\n`), header);
  assert.ok(header.endsWith('\r\nConnection: close'), header);
  if (type) assert.ok(header.includes(`\r\nContent-Type: ${type}\r\n`), header);
  return bytes.subarray(headerEnd + 4);
}

export async function checkHttpCf({ consoleCommand, httpExchange }, binary) {
  const prompt = 'at286% ';
  const page = '<title>286BSD</title>\r\n';
  const home = ['GET / HTTP/1.0\r\n\r\n'];
  await consoleCommand('netstat', 'tcp   *.80                *.*                  LISTEN');
  assert.equal(response(await httpExchange(32200, home), 404, 0).length, 0);
  await consoleCommand('mkdir /spool/www', prompt);
  await consoleCommand('write /spool/www/index.html <title>286BSD</title>', prompt);
  await consoleCommand('mv /spool/ftp/binary /spool/www/snapshot.bin', prompt);
  await consoleCommand('mkdir /spool/www/private', prompt);
  await consoleCommand('write /spool/www/private/data local', prompt);

  const split = ['GE', 'T / HTTP/1.0\r', '\nHost: example\r\n', '\r\n'];
  assert.equal(response(await httpExchange(32201, split, { halfClose: true }), 200, page.length, 'text/html').toString(), page);
  const head = await httpExchange(32202, ['HEAD /snapshot.bin HTTP/1.1\r\nHost: example\r\n\r\n']);
  assert.equal(response(head, 200, binary.length, 'application/octet-stream').length, 0);
  const download = await httpExchange(32203, ['GET /snapshot.bin HTTP/1.0\r\n\r\n'], {
    afterHeader: async () => {
      await consoleCommand('rm /spool/www/snapshot.bin', prompt);
      await consoleCommand('write /spool/www/snapshot.bin replacement', prompt);
    },
  });
  assert.deepEqual(response(download, 200, binary.length, 'application/octet-stream'), binary);

  for (const [port, request, status] of [
    [32204, 'GET /../hidden HTTP/1.0\r\n\r\n', 404],
    [32205, 'GET /private/data HTTP/1.0\r\n\r\n', 404],
    [32206, 'HEAD /absent HTTP/1.0\r\n\r\n', 404],
    [32207, 'POST /index.html HTTP/1.0\r\n\r\n', 501],
    [32208, 'GET / HTTP/1.0\n\n', 400],
    [32209, `GET /${'a'.repeat(96)} HTTP/1.0\r\n\r\n`, 400],
  ]) {
    assert.equal(response(await httpExchange(port, [request]), status, 0).length, 0);
  }
  assert.equal(response(await httpExchange(32210, home), 200, page.length, 'text/html').toString(), page);
  const replacement = await httpExchange(32211, ['GET /snapshot.bin HTTP/1.0\r\n\r\n']);
  assert.equal(response(replacement, 200, 13, 'application/octet-stream').toString(), 'replacement\r\n');
  await consoleCommand('rm /spool/www/index.html', prompt);
  await consoleCommand('rm /spool/www/snapshot.bin', prompt);
  await consoleCommand('rm /spool/www/private/data', prompt);
  await consoleCommand('rmdir /spool/www/private', prompt);
  await consoleCommand('rmdir /spool/www', prompt);
  assert.equal(response(await httpExchange(32212, home), 404, 0).length, 0);
  console.log('Passed: HTTP served the full CF file, handled HEAD and fragmented requests, and confined access to the public directory.');
}
