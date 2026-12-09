import { readSync, writeSync } from 'node:fs';

export function readBytes(fd, position, length) {
  const bytes = Buffer.alloc(length);
  for (let offset = 0; offset < length;) {
    const count = readSync(fd, bytes, offset, length - offset, position + offset);
    if (!count) throw new Error('Unexpected end of file');
    offset += count;
  }
  return bytes;
}

export function writeBytes(fd, bytes, position) {
  for (let offset = 0; offset < bytes.length;) {
    const count = writeSync(fd, bytes, offset, bytes.length - offset, position + offset);
    if (!count) throw new Error('Could not finish writing the image');
    offset += count;
  }
}
