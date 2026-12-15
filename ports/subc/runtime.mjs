import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { shellBinary } from '../../tools/cf-layout.mjs';

const [shellImage] = process.argv.slice(2);
const { values, imports } = shellBinary(readFileSync(shellImage));
const argv = values.get('worker_argv');
const fields = {
  origin: values.get('native_exec_heap_origin') - 8,
  tag: values.get('native_exec_heap_tag'),
  argv,
  argc: values.get('worker_argc'),
  argvBytes: values.get('worker_args') - argv + 2,
  puts: imports.get('compiler_lib_puts') - imports.get('compiler_worker_image'),
};
assert.ok(fields.puts < values.get('worker_image_bytes'));

const template = readFileSync(new URL('runtime.asm', import.meta.url), 'ascii');
process.stdout.write(template.replace(/@(\w+)@/g, (_, name) => {
  const value = fields[name];
  assert.ok(Number.isInteger(value) && value > 0 && value <= 0xffff, `Invalid ABI value for ${name}`);
  return value;
}));
