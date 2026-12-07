import { readFileSync, writeFileSync } from 'node:fs';

const [path] = process.argv.slice(2);
if (!path) throw new Error('Usage: node tools/mkswap.mjs NEW-IMAGE');

const abi = readFileSync(new URL('../src/abi.inc', import.meta.url), 'utf8');
const swapMarkerSectors = Number(abi.match(/^%define SWAP_MARKER_SECTORS\s+(\d+)$/m)?.[1]);
const terminalCount = Number(abi.match(/^%define TTY_COUNT\s+(\d+)$/m)?.[1]);
if (!swapMarkerSectors || !terminalCount) throw new Error('Invalid swap marker geometry');

const image = Buffer.alloc(2 * 1024 * 1024);
const signature = Buffer.from('286BSD-SWAP-v1\0');
signature.copy(image);
image.writeUInt16LE(swapMarkerSectors, signature.length);
image.writeUInt16LE(terminalCount * 2, signature.length + 2);
writeFileSync(path, image, { flag: 'wx' });
