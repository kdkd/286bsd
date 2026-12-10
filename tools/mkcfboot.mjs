import { readFileSync, writeFileSync } from 'node:fs';
import { bootLba, bootMagic, sectorBytes, volumeMagic, volumeSectors, legacySourceVolumeSectors,
  sourceVolumeSectors, splitVolumeSectors, wideVolumeSectors, maxVolumeSectors } from './cf-layout.mjs';

const [output, mbrPath, partitionPath] = process.argv.slice(2);
if (!output || !mbrPath || !partitionPath) {
  throw new Error('Usage: node tools/mkcfboot.mjs NEW-IMAGE MBR BSD-PARTITION');
}

const mbr = readFileSync(mbrPath);
const partition = readFileSync(partitionPath);
const partitionStart = 2048;
const partitionSectors = partition.length / sectorBytes;
const supportedSectors = [volumeSectors, legacySourceVolumeSectors, sourceVolumeSectors,
  splitVolumeSectors, wideVolumeSectors, maxVolumeSectors];
const bootStart = bootLba * sectorBytes;
if (mbr.length !== sectorBytes || mbr.readUInt16LE(510) !== 0xaa55) {
  throw new Error('Invalid CF boot sector');
}
if (!supportedSectors.includes(partitionSectors) ||
    !partition.subarray(0, volumeMagic.length).equals(volumeMagic) ||
    !partition.subarray(bootStart, bootStart + bootMagic.length).equals(bootMagic)) {
  throw new Error('Invalid bootable 286BSD partition');
}

// The boot sector owns this fresh disk. Leave the BSD entry inactive.
mbr.fill(0, 446, 510);
const entry = mbr.subarray(446, 462);
entry[4] = 0xda;
entry.writeUInt32LE(partitionStart, 8);
entry.writeUInt32LE(partitionSectors, 12);
// The loader gets the working CHS geometry from BIOS. Mark LBA entries.
Buffer.from([0xfe, 0xff, 0xff]).copy(entry, 1);
Buffer.from([0xfe, 0xff, 0xff]).copy(entry, 5);

const disk = Buffer.alloc((partitionStart + partitionSectors) * sectorBytes);
mbr.copy(disk);
partition.copy(disk, partitionStart * sectorBytes);
writeFileSync(output, disk, { flag: 'wx' });
