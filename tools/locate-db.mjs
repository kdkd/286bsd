// FreeBSD 2.2.8 locate format, with little-endian 32-bit prefix changes.
export function locateDatabase(paths) {
  const ordered = [...new Set(paths)].map((path) => {
    if (!/^\/[ -~]{0,62}$/.test(path)) throw new Error('Invalid locate pathname: ' + path);
    return Buffer.from(path);
  }).sort(Buffer.compare);

  const records = [];
  const pairs = new Map();
  let last = Buffer.alloc(0);
  let lastPrefix = 0;
  for (const path of ordered) {
    let prefix = 0;
    while (prefix < path.length && path[prefix] === last[prefix]) prefix++;
    const shift = prefix - lastPrefix + 14;
    const tail = path.subarray(prefix);
    records.push({ shift, tail });
    last = path;
    lastPrefix = prefix;
    for (let i = 0; i + 1 < tail.length; i += 2) {
      const pair = tail.readUInt16BE(i);
      pairs.set(pair, (pairs.get(pair) ?? 0) + 1);
    }
  }

  const table = Buffer.alloc(256);
  const frequent = [...pairs].sort((a, b) => b[1] - a[1] || a[0] - b[0]).slice(0, 128);
  const codes = new Map();
  for (const [index, [pair]] of frequent.entries()) {
    table.writeUInt16BE(pair, 2 * index);
    codes.set(pair, 128 + index);
  }

  const data = [...table];
  for (const { shift, tail } of records) {
    if (shift >= 0 && shift <= 28) {
      data.push(shift);
    } else {
      const wide = Buffer.alloc(4);
      wide.writeInt32LE(shift);
      data.push(30, ...wide);
    }
    for (let i = 0; i < tail.length;) {
      const packed = i + 1 < tail.length ? codes.get(tail.readUInt16BE(i)) : undefined;
      if (packed === undefined) {
        data.push(tail[i]);
        i++;
      } else {
        data.push(packed);
        i += 2;
      }
    }
  }
  return Buffer.from(data);
}
