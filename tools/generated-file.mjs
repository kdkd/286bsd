import { mkdtempSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';

export function writeGeneratedFile(path, contents) {
  const staging = mkdtempSync(join(dirname(path), '.generate-'));
  try {
    const temporary = join(staging, 'output');
    writeFileSync(temporary, contents);
    renameSync(temporary, path);
  } finally {
    rmSync(staging, { recursive: true });
  }
}
