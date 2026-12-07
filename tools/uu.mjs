export function decodeUu(output, name = '286BSD.COM') {
  const lines = output.split(/\r?\n/);
  const start = lines.indexOf('begin 644 ' + name);
  const end = lines.indexOf('end', start + 1);
  if (start < 0 || end <= start) throw new Error('Incomplete uuencoded file ' + name);

  const parts = [];
  for (const line of lines.slice(start + 1, end)) {
    const length = (line.charCodeAt(0) - 32) & 63;
    if (length > 45 || line.length !== 1 + Math.ceil(length / 3) * 4) {
      throw new Error('Invalid uuencode row for ' + name);
    }
    const bytes = [];
    for (let index = 1; index < line.length; index += 4) {
      const [a, b, c, d] = Array.from(line.slice(index, index + 4), decodeCharacter);
      bytes.push((a << 2) | (b >> 4), (b << 4) | (c >> 2), (c << 6) | d);
    }
    parts.push(Buffer.from(bytes.slice(0, length)));
  }
  return Buffer.concat(parts);
}

function decodeCharacter(char) {
  const code = char.charCodeAt(0);
  if (code < 32 || code > 96) throw new Error('Invalid uuencode character');
  return (code - 32) & 63;
}
