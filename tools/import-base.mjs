import { execFileSync } from 'node:child_process';
import { writeFileSync } from 'node:fs';

const [repository, output] = process.argv.slice(2);
const tag = 'release/2.2.8';
const routines = ['true', 'false'].map((name) => {
  const path = `usr.bin/${name}/${name}.c`;
  const source = execFileSync('git', ['-C', repository, 'show', `${tag}:${path}`], {
    encoding: 'utf8',
  });
  const body = source.match(/\bmain\(\s*\)\s*\{\s*exit\(([01])\);\s*\}/);
  if (!body) throw new Error(`Unexpected main() in ${tag}:${path}`);
  const license = source.match(/\/\*([\s\S]*?)\*\//)[1];
  return [
    `; FreeBSD ${tag}:${path}`,
    ...license.trimEnd().split('\n').map((line) => `;${line}`),
    `cmd_${name}: mov ax, ${body[1]}`,
    '    ret',
    '',
  ].join('\n');
});
writeFileSync(output, routines.join('\n'));
