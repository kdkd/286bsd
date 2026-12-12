const SE = 240;
const SB = 250;
const WILL = 251;
const WONT = 252;
const DO = 253;
const DONT = 254;
const IAC = 255;
const ECHO = 1;
const SGA = 3;
const NAWS = 31;

function escapeData(bytes) {
  if (!bytes.includes(IAC)) return bytes;
  const escaped = [];
  for (const byte of bytes) {
    escaped.push(byte);
    if (byte === IAC) escaped.push(byte);
  }
  return Buffer.from(escaped);
}

export function telnet(send) {
  const local = new Set();
  const remote = new Set();
  let state = 'data';
  let verb;
  let columns = 80;
  let rows = 24;

  function option(action, number) {
    send(Buffer.from([IAC, action, number]));
  }

  function windowSize() {
    if (!local.has(NAWS)) return;
    const dimensions = Buffer.alloc(4);
    dimensions.writeUInt16BE(columns);
    dimensions.writeUInt16BE(rows, 2);
    send(Buffer.concat([Buffer.from([IAC, SB, NAWS]), escapeData(dimensions), Buffer.from([IAC, SE])]));
  }

  function negotiate(number) {
    if (verb === WILL) {
      if (number !== ECHO && number !== SGA) option(DONT, number);
      else if (!remote.has(number)) {
        remote.add(number);
        option(DO, number);
      }
    } else if (verb === WONT) {
      if (remote.delete(number)) option(DONT, number);
    } else if (verb === DO) {
      if (number !== SGA && number !== NAWS) option(WONT, number);
      else if (!local.has(number)) {
        local.add(number);
        option(WILL, number);
        if (number === NAWS) windowSize();
      }
    } else if (local.delete(number)) option(WONT, number);
  }

  return {
    input(bytes) { send(escapeData(bytes)); },
    resize(width, height) {
      if (width === columns && height === rows) return;
      columns = width;
      rows = height;
      windowSize();
    },
    receive(bytes) {
      const output = Buffer.allocUnsafe(bytes.length);
      let length = 0;
      for (const byte of bytes) {
        switch (state) {
          case 'data':
            if (byte === IAC) state = 'command';
            else output[length++] = byte;
            break;
          case 'command':
            if (byte === SB) state = 'subnegotiation';
            else if (byte >= WILL && byte <= DONT) {
              verb = byte;
              state = 'option';
            } else {
              if (byte === IAC) output[length++] = byte;
              state = 'data';
            }
            break;
          case 'option':
            negotiate(byte);
            state = 'data';
            break;
          case 'subnegotiation':
            if (byte === IAC) state = 'subcommand';
            break;
          case 'subcommand':
            state = byte === SE ? 'data' : 'subnegotiation';
            break;
        }
      }
      return output.subarray(0, length);
    },
  };
}
