const terminal = new window.Terminal({
  cursorBlink: true,
  disableStdin: true,
  fontFamily: 'Menlo, Consolas, monospace',
  fontSize: 14,
  scrollback: 1500,
  theme: { background: '#100f0c', foreground: '#f0d8aa', cursor: '#ecb65c' },
});
const fit = new window.FitAddon.FitAddon();
const frame = document.querySelector('#terminal');
const connect = document.querySelector('#connect');
const status = document.querySelector('#status');
const encoder = new TextEncoder();
let session = null;

terminal.loadAddon(fit);
terminal.open(frame);
new ResizeObserver(() => fit.fit()).observe(frame);

function sendInput(current, body, size) {
  if (!current?.id) return;
  current.pending = current.pending.then(async () => {
    if (current !== session || current.controller.signal.aborted) return;
    const headers = { 'X-Terminal-Session': current.id };
    if (size) headers['X-Terminal-Size'] = size;
    const result = await fetch('/input', { method: 'POST', body, headers, signal: current.controller.signal });
    if (!result.ok) throw new Error('The console stopped accepting input');
  }).catch((error) => {
    if (!current.controller.signal.aborted) current.controller.abort(error);
  });
}

function sendSize() {
  sendInput(session, undefined, `${terminal.cols} ${terminal.rows}`);
}

terminal.onResize(sendSize);
terminal.onData((input) => {
  if (!session?.id) return;
  const bytes = encoder.encode(input.replace(/\r\n|\r|\n/g, '\r\n'));
  for (let offset = 0; offset < bytes.length; offset += 4096) {
    sendInput(session, bytes.subarray(offset, offset + 4096));
  }
});

connect.addEventListener('click', async () => {
  if (session) {
    session.controller.abort();
    return;
  }
  const current = { controller: new AbortController(), pending: Promise.resolve(), id: null };
  session = current;
  terminal.reset();
  status.textContent = 'Connecting';
  connect.textContent = 'Disconnect';
  let message = 'Disconnected';
  try {
    const result = await fetch('/terminal', { method: 'POST', signal: current.controller.signal });
    if (!result.ok) throw new Error(await result.text() || 'Connection failed');
    current.id = result.headers.get('X-Terminal-Session');
    status.textContent = 'Connected';
    terminal.options.disableStdin = false;
    sendSize();
    terminal.focus();
    for await (const bytes of result.body) terminal.write(bytes);
  } catch (error) {
    if (error.name !== 'AbortError') message = error.message;
  } finally {
    current.controller.abort();
    session = null;
    terminal.options.disableStdin = true;
    status.textContent = message;
    connect.textContent = 'Connect';
  }
});
